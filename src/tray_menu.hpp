#pragma once
#include "surface.hpp"
#include "visual.hpp"
#include <shellscalingapi.h>
#include <cwctype>
#include <string>
#include <vector>

namespace tray {
enum class Glyph { none, capture, retry, open, folder, keys, power, exit };
struct Entry {
    UINT id;
    const wchar_t* label;
    const wchar_t* native;
    std::wstring hint;
    Glyph glyph=Glyph::none;
    wchar_t accelerator=0;
    bool checked=false;
    int y=0, height=0;
};

class GlassMenu {
    Surface panel;
    HFONT text=nullptr, smaller=nullptr, semibold=nullptr;
    HBRUSH background=nullptr;
    bool drawStyled=false;
    int dpi=96, width=0, height=0;
    std::vector<Entry>* entries=nullptr;
    int px(int dip) const { return std::max(1,MulDiv(dip,dpi,96)); }

    static int textWidth(HDC dc,HFONT font,const wchar_t* label) {
        SIZE size{};
        auto old=SelectObject(dc,font);
        GetTextExtentPoint32W(dc,label,int(wcslen(label)),&size);
        if(old && old!=HGDI_ERROR) SelectObject(dc,old);
        return size.cx;
    }
    HFONT font(int size,int weight,const wchar_t* face) const {
        return CreateFontW(-px(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,
                           DEFAULT_PITCH,face);
    }
    static void label(HDC dc,HFONT font,RECT area,const wchar_t* value,COLORREF color,
                      UINT align=DT_LEFT,UINT prefix=DT_NOPREFIX) {
        auto old=SelectObject(dc,font);
        SetTextColor(dc,color);
        DrawTextW(dc,value,-1,&area,align|DT_SINGLELINE|DT_VCENTER|prefix|DT_END_ELLIPSIS);
        if(old && old!=HGDI_ERROR) SelectObject(dc,old);
    }
    void icon(HDC dc,Glyph glyph,int x,int y,COLORREF color) const {
        if(auto pen=CreatePen(PS_SOLID,px(1),color)) {
            const auto prior=SelectObject(dc,pen);
            const auto brush=SelectObject(dc,GetStockObject(NULL_BRUSH));
            auto path=[&](std::initializer_list<POINT> path) {
                POINT next[12];
                unsigned n=0;
                for(auto p:path) next[n++]={x+MulDiv(p.x,dpi,96),y+MulDiv(p.y,dpi,96)};
                Polyline(dc,next,n);
            };
            auto box=[&](int a,int b,int c,int d) {
                RoundRect(dc,x+MulDiv(a,dpi,96),y+MulDiv(b,dpi,96),
                          x+MulDiv(c,dpi,96),y+MulDiv(d,dpi,96),px(3),px(3));
            };
            switch(glyph) {
            case Glyph::capture:
                path({{2,6},{2,2},{6,2}}); path({{11,2},{15,2},{15,6}});
                path({{2,11},{2,15},{6,15}}); path({{11,15},{15,15},{15,11}});
                path({{6,8},{11,8}}); path({{8,6},{8,11}}); break;
            case Glyph::retry:
                path({{14,6},{14,11},{11,14},{6,14},{3,11},{3,6},{6,3},{12,3}});
                path({{10,1},{13,3},{10,6}}); break;
            case Glyph::open: case Glyph::folder:
                path({{2,14},{2,4},{7,4},{9,6},{15,6},{15,14},{2,14}});
                if(glyph==Glyph::open) path({{2,14},{5,9},{16,9},{15,14}});
                else { path({{7,10},{12,10}}); path({{9,8},{9,13}}); }
                break;
            case Glyph::keys:
                box(1,4,16,14);
                path({{4,7},{6,7}}); path({{8,7},{10,7}}); path({{12,7},{14,7}});
                path({{4,10},{6,10}}); path({{8,10},{14,10}}); break;
            case Glyph::power:
                path({{11,4},{14,6},{15,10},{12,14},{7,15},{3,12},{2,8},{5,4}});
                path({{8,2},{8,8}}); break;
            case Glyph::exit:
                path({{8,3},{3,3},{3,14},{8,14}});
                path({{7,8},{15,8}}); path({{12,5},{15,8},{12,11}}); break;
            case Glyph::none: break;
            }
            SelectObject(dc,prior);
            SelectObject(dc,brush);
            DeleteObject(pen);
        }
    }
    bool compose(HDC display,POINT pos,bool glass) {
        if(!panel.create(display,width,height)) return false;
        Surface sample;
        const bool gotScene=glass && sample.create(display,width,height) &&
                            BitBlt(sample.dc,0,0,width,height,display,pos.x,pos.y,SRCCOPY|CAPTUREBLT) &&
                            GdiFlush();
        const auto src=gotScene?presentation::Backdrop{sample.pixels,width,height}:presentation::Backdrop{};
        const snip::Rect b{0,0,width,height};
        const auto radius=px(12), line=px(1), shade=px(4);
        for(int y=0;y<height;++y) for(int x=0;x<width;++x) {
            const auto p=presentation::panelPixel(x,y,b,{},{},radius,px(4),line,shade,src);
            // Owner-drawn menus retain their native backing window. Resolve
            // the small sampled glass panel to opaque pixels for its menu DC.
            const auto a=p>>24;
            const auto mix=[&](unsigned shift,unsigned floor) {
                return (p>>shift&255u)+floor*(255u-a)/255u;
            };
            panel.pixels[std::size_t(y)*width+x] =
                0xff000000u|mix(16,31)<<16|mix(8,38)<<8|mix(0,51);
        }
        return true;
    }
    const Entry* find(ULONG_PTR item) const {
        if(entries) for(const auto& row:*entries)
            if(item==reinterpret_cast<ULONG_PTR>(&row)) return &row;
        return nullptr;
    }
public:
    GlassMenu()=default;
    GlassMenu(const GlassMenu&)=delete;
    ~GlassMenu() {
        if(text) DeleteObject(text);
        if(smaller) DeleteObject(smaller);
        if(semibold) DeleteObject(semibold);
        if(background) DeleteObject(background);
    }
    bool prepare(HMENU menu,std::vector<Entry>& rows,POINT& pos,const wchar_t* face,bool glass) {
        const auto monitor=MonitorFromPoint(pos,MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{};
        mi.cbSize=sizeof(mi);
        if(!GetMonitorInfoW(monitor,&mi)) return false;
        DEVICE_SCALE_FACTOR scale{};
        if(SUCCEEDED(GetScaleFactorForMonitor(monitor,&scale)) && scale>0)
            dpi=MulDiv(96,int(scale),100);
        text=font(14,FW_NORMAL,face);
        smaller=font(12,FW_NORMAL,face);
        semibold=font(14,FW_SEMIBOLD,face);
        background=CreateSolidBrush(RGB(31,38,51));
        if(!text || !smaller || !semibold || !background) return false;
        const auto dc=GetDC(nullptr);
        if(!dc) return false;
        width=px(285);
        for(auto& row:rows) {
            row.y=height;
            row.height=px(row.id?(row.glyph==Glyph::capture?38:34):8);
            height+=row.height;
            if(row.id) {
                const int caption=textWidth(dc,row.glyph==Glyph::capture?semibold:text,row.label);
                const int hint=row.hint.empty()?0:textWidth(dc,smaller,row.hint.c_str())+px(27);
                width=std::max(width,px(76)+caption+hint);
            }
        }
        const int areaW=mi.rcWork.right-mi.rcWork.left, areaH=mi.rcWork.bottom-mi.rcWork.top;
        if(width+4*px(8)>areaW || height+4*px(8)>areaH) { ReleaseDC(nullptr,dc); return false; }
        // Leave room for native borders and a left-side or top taskbar.
        const int margin=px(8);
        POINT chosen{
            std::clamp(pos.x,mi.rcWork.left+margin,mi.rcWork.right-width-2*margin),
            std::clamp(pos.y,mi.rcWork.top+margin,mi.rcWork.bottom-height-2*margin)
        };
        const bool rendered=compose(dc,chosen,glass);
        ReleaseDC(nullptr,dc);
        if(!rendered) return false;
        MENUINFO info{};
        info.cbSize=sizeof(info); info.fMask=MIM_STYLE|MIM_BACKGROUND;
        info.dwStyle=MNS_NOCHECK; info.hbrBack=background;
        if(!SetMenuInfo(menu,&info)) return false;
        for(unsigned i=0;i<rows.size();++i) {
            auto& row=rows[i];
            MENUITEMINFOW item{};
            item.cbSize=sizeof(item); item.fMask=MIIM_FTYPE|MIIM_DATA;
            item.fType=MFT_OWNERDRAW|(row.id?MFT_STRING:MFT_SEPARATOR);
            item.dwItemData=reinterpret_cast<ULONG_PTR>(&row);
            std::wstring accessible=row.native;
            if(row.id) {
                if(!row.hint.empty() && !row.checked) accessible+=L"\t"+row.hint;
                item.fMask|=MIIM_STRING;
                item.dwTypeData=accessible.data();
                item.cch=static_cast<UINT>(accessible.size());
            }
            if(!SetMenuItemInfoW(menu,i,TRUE,&item)) return false;
        }
        pos=chosen;
        entries=&rows;
        drawStyled=true;
        return true;
    }
    bool measure(MEASUREITEMSTRUCT& m) const {
        if(!drawStyled || m.CtlType!=ODT_MENU) return false;
        const auto row=find(m.itemData);
        if(!row) return false;
        m.itemWidth=width; m.itemHeight=row->height;
        return true;
    }
    bool draw(const DRAWITEMSTRUCT& d) const {
        if(!drawStyled || d.CtlType!=ODT_MENU) return false;
        const auto item=find(d.itemData);
        if(!item) return false;
        const auto& row=*item;
        auto dc=d.hDC;
        RECT r=d.rcItem;
        const int rh=r.bottom-r.top, rw=r.right-r.left;
        if(rh<=0 || rw<=0) return true;
        const auto save=SaveDC(dc);
        if(!save) { FillRect(dc,&r,background); return true; }
        if(!StretchBlt(dc,r.left,r.top,rw,rh,panel.dc,0,row.y,width,row.height,SRCCOPY))
            FillRect(dc,&r,background);
        const auto fill=static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
        SelectObject(dc,fill);
        SelectObject(dc,GetStockObject(DC_PEN));
        if(!row.id) {
            SetDCBrushColor(dc,RGB(81,93,112));
            const RECT rule{r.left+px(16),r.top+rh/2,r.right-px(16),r.top+rh/2+px(1)};
            FillRect(dc,&rule,fill);
            RestoreDC(dc,save);
            return true;
        }
        const bool disabled=(d.itemState&(ODS_DISABLED|ODS_GRAYED))!=0;
        const bool selected=!disabled && (d.itemState&ODS_SELECTED);
        const bool snip=row.glyph==Glyph::capture;
        if(selected || snip) {
            SetDCBrushColor(dc,selected?RGB(56,76,108):RGB(36,49,67));
            SetDCPenColor(dc,selected?RGB(111,143,184):RGB(75,97,128));
            RoundRect(dc,r.left+px(6),r.top+px(3),r.right-px(6),r.bottom-px(3),px(15),px(15));
        }
        const auto fg=disabled?RGB(154,165,183):RGB(241,246,254);
        const auto accent=disabled?fg:RGB(189,211,242);
        icon(dc,row.glyph,r.left+px(15),r.top+(rh-px(16))/2,accent);
        SetBkMode(dc,TRANSPARENT);
        const int pillWidth=row.hint.empty()?0:textWidth(dc,smaller,row.hint.c_str())+px(14);
        const int pad=px(18);
        const RECT textArea{r.left+px(44),r.top,r.right-pad-pillWidth-px(5),r.bottom};
        label(dc,snip?semibold:text,textArea,row.native,fg,DT_LEFT,
              (d.itemState&ODS_NOACCEL)?DT_HIDEPREFIX:0);
        if(pillWidth) {
            const int h=px(21), y=r.top+(rh-h)/2;
            const RECT pill{r.right-pad-pillWidth,y,r.right-pad,y+h};
            SetDCBrushColor(dc,row.checked?RGB(39,70,72):RGB(45,58,77));
            SetDCPenColor(dc,row.checked?RGB(97,151,154):RGB(81,103,133));
            RoundRect(dc,pill.left,pill.top,pill.right,pill.bottom,px(9),px(9));
            label(dc,smaller,pill,row.hint.c_str(),RGB(221,235,255),DT_CENTER);
        }
        RestoreDC(dc,save);
        return true;
    }
    LRESULT mnemonic(wchar_t key) const {
        if(!entries) return MAKELRESULT(0,MNC_IGNORE);
        for(unsigned i=0;i<entries->size();++i) {
            const auto& row=(*entries)[i];
            if(row.id && row.accelerator && std::towupper(key)==row.accelerator)
                return MAKELRESULT(i,MNC_EXECUTE);
        }
        return MAKELRESULT(0,MNC_IGNORE);
    }
};
} // namespace tray

