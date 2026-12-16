#include "output.hpp"
#include "hotkey.hpp"
#include "resources.h"
#include "visual.hpp"
#include "appearance.hpp"
#include "dim_strip.hpp"
#include "tray_menu.hpp"
#include "update_notice.hpp"
#include <shellscalingapi.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <algorithm>
#include <memory>
#include <new>

namespace {
constexpr wchar_t TITLE[]=L"SnipIT";
constexpr wchar_t CLASS_NAME[]=L"SnipIT.Tray.v1";
constexpr wchar_t SETTINGS[]=L"Software\\SnipIT";
constexpr wchar_t RUN[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr UINT TRAY=WM_APP+1, SNIP=WM_APP+2;
constexpr UINT_PTR MOTION_TIMER=71;
enum { CAPTURE=101, OPEN, FOLDER, STARTUP, EXIT_APP, RETRY_HOTKEY, CHANGE_HOTKEY };
using std::wstring;
using snip::Point;
static_assert(shortcut::alt==MOD_ALT && shortcut::ctrl==MOD_CONTROL &&
              shortcut::shift==MOD_SHIFT && shortcut::win==MOD_WIN);
std::uint32_t readHotkey() {
    DWORD packed=0, size=sizeof(packed);
    if(RegGetValueW(HKEY_CURRENT_USER,SETTINGS,L"Hotkey",RRF_RT_REG_DWORD,
                    nullptr,&packed,&size)!=ERROR_SUCCESS) return shortcut::defaultValue;
    return packed;
}

bool storeHotkey(std::uint32_t packed) {
    return RegSetKeyValueW(HKEY_CURRENT_USER,SETTINGS,L"Hotkey",REG_DWORD,
                          &packed,sizeof(packed))==ERROR_SUCCESS;
}
wstring readValue(const wchar_t* key,const wchar_t* name) {
    wchar_t buffer[2048]{};
    DWORD bytes=sizeof(buffer);
    if(RegGetValueW(HKEY_CURRENT_USER,key,name,RRF_RT_REG_SZ,nullptr,buffer,&bytes)!=ERROR_SUCCESS)
        return {};
    return buffer;
}
bool writeValue(const wchar_t* key,const wchar_t* name,const wstring& value) {
    return RegSetKeyValueW(HKEY_CURRENT_USER,key,name,REG_SZ,value.c_str(),
                           DWORD((value.size()+1)*sizeof(wchar_t)))==ERROR_SUCCESS;
}
wstring pictures() {
    PWSTR path=nullptr;
    wstring dir;
    if(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Pictures,0,nullptr,&path))) {
        dir=wstring(path)+L"\\SnipIT"; CoTaskMemFree(path);
    }
    return dir;
}

// Scope the paint HDC to this repaint.
struct Painting {
    HWND window;
    PAINTSTRUCT ps{};
    HDC dc;
    explicit Painting(HWND w):window(w),dc(BeginPaint(w,&ps)){}
    ~Painting(){ if(dc) EndPaint(window,&ps); }
    Painting(const Painting&)=delete;
};
// The Windows 11 typeface is optional. Probe once while starting in the
// tray, not on the hotkey path; older versions use the familiar Segoe UI.
int CALLBACK foundFamily(const LOGFONTW*,const TEXTMETRICW*,DWORD,LPARAM data) {
    *reinterpret_cast<bool*>(data)=true;
    return 0;
}
const wchar_t* chooseUIFont() {
    const auto dc=GetDC(nullptr);
    if(dc) {
        for(const auto name:{L"Segoe UI Variable Text",L"Segoe UI Variable"}) {
            LOGFONTW spec{};
            spec.lfCharSet=DEFAULT_CHARSET;
            wcscpy_s(spec.lfFaceName,name);
            bool found=false;
            EnumFontFamiliesExW(dc,&spec,foundFamily,reinterpret_cast<LPARAM>(&found),0);
            if(found) { ReleaseDC(nullptr,dc); return name; }
        }
        ReleaseDC(nullptr,dc);
    }
    return L"Segoe UI";
}
struct Session {
    int x=GetSystemMetrics(SM_XVIRTUALSCREEN), y=GetSystemMetrics(SM_YVIRTUALSCREEN);
    int w=GetSystemMetrics(SM_CXVIRTUALSCREEN), h=GetSystemMetrics(SM_CYVIRTUALSCREEN);
    Surface original, badgeSurface;
    presentation::DimStrip shade;
    Point anchor{}, cursor{};
    bool dragging=false, compactHint=false, contrast=false;
    int offsetY=0;
    ULONGLONG motionStart=0;
    snip::Rect selected;
    RECT badge{}, badgePaint{}, titleArea{}, subArea{}, keyArea{}, noteArea{}, glyph{}, tile{};
    HFONT titleFont=nullptr, noteFont=nullptr;
    int dpi=96, thin=1, bold=3, corner=9;
    ~Session() {
        if(titleFont) DeleteObject(titleFont);
        if(noteFont) DeleteObject(noteFont);
    }
    int px(int dip) const { return std::max(1,MulDiv(dip,dpi,96)); }
    static RECT native(snip::Rect r) { return {r.left,r.top,r.right,r.bottom}; }
    bool freeze() {
        // Avoid integer overflow and impractically large Win32 drawing surfaces.
        if(w<=0 || h<=0 || w>32767 || h>32767 || size_t(w)*h>134217728) return false;
        HDC screen=GetDC(nullptr);
        if(!screen) return false;
        bool ok=original.create(screen,w,h);
        if(ok) {
            // Freeze the untouched desktop before showing the overlay and
            // synchronize GDI before either renderer reads these pixels.
            ok=PatBlt(original.dc,0,0,w,h,BLACKNESS) &&
               BitBlt(original.dc,0,0,w,h,screen,x,y,SRCCOPY|CAPTUREBLT) && GdiFlush();
        }
        ReleaseDC(nullptr,screen);
        if(ok) shade.prepare(w); // guarded black-exterior fallback on failure
        return ok;
    }
    HFONT makeFont(int size,int weight,const wchar_t* face) const {
        return CreateFontW(-px(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,
                           DEFAULT_PITCH,face);
    }
    static int textWidth(HDC dc,HFONT font,const wchar_t* text,int fallback) {
        SIZE size{};
        if(!dc) return fallback;
        HGDIOBJ previous=font?SelectObject(dc,font):nullptr;
        const bool ok=GetTextExtentPoint32W(dc,text,int(wcslen(text)),&size)!=FALSE;
        if(previous && previous!=HGDI_ERROR) SelectObject(dc,previous);
        return ok?int(size.cx):fallback;
    }
    void positionBadge(HWND win,const wchar_t* face,appearance::Preferences look) {
        contrast=look.contrast;
        POINT p{}; GetCursorPos(&p);
        MONITORINFO mon{}; mon.cbSize=sizeof(mon);
        RECT r{x,y,x+w,y+h};
        auto monitor=MonitorFromPoint(p,MONITOR_DEFAULTTOPRIMARY);
        if(GetMonitorInfoW(monitor,&mon)) r=mon.rcWork;
        DEVICE_SCALE_FACTOR scale{};
        dpi=SUCCEEDED(GetScaleFactorForMonitor(monitor,&scale))
                  ?MulDiv(96,int(scale),100):GetDpiForWindow(win);
        if(dpi<=0) dpi=96;
        thin=px(1); bold=px(3); corner=px(10);
        titleFont=makeFont(16,FW_SEMIBOLD,face);
        noteFont=makeFont(13,FW_NORMAL,face);
        const auto dc=GetDC(win);
        const int titleWidth=textWidth(dc,titleFont,L"Select an area",px(103))+px(3);
        const int subWidth=textWidth(dc,noteFont,L"Drag to capture",px(96))+px(3);
        const int text=std::max(titleWidth,subWidth);
        const int keyWidth=textWidth(dc,noteFont,L"Esc",px(22))+2*px(8);
        const int noteWidth=textWidth(dc,noteFont,L"Cancel",px(42))+px(2);

        const int leftPad=px(12), rightPad=px(15), gap=px(11), tileSize=px(34), height=px(56);
        const int full=leftPad+tileSize+gap+text+px(20)+keyWidth+px(8)+noteWidth+rightPad;
        const int avail=std::max(1,int(r.right-r.left)-2*px(8));
        compactHint=full>avail;
        const int width=std::min(avail,compactHint?2*rightPad+text:full);
        const int left=r.left-x+(r.right-r.left-width)/2;
        const int top=r.top-y+std::max(0,std::min(px(18),int(r.bottom-r.top)-height));
        badge={left,top,left+width,top+height};
        const int iconTop=top+(height-tileSize)/2;
        const int textX=compactHint?left:left+leftPad+tileSize+gap;
        const int textRight=compactHint?badge.right:textX+text;
        titleArea={textX,top+px(9),textRight,top+px(31)};
        subArea={textX,top+px(29),textRight,top+px(47)};
        if(!compactHint) {
            tile={left+leftPad,iconTop,left+leftPad+tileSize,iconTop+tileSize};
            const int icon=px(14);
            const int glyphX=tile.left+(tileSize-icon)/2, glyphY=tile.top+(tileSize-icon)/2;
            glyph={glyphX,glyphY,glyphX+icon,glyphY+icon};
            const int chipHeight=px(25), chipY=top+(height-chipHeight)/2;
            const int keyX=textRight+px(20);
            keyArea={keyX,chipY,keyX+keyWidth,chipY+chipHeight};
            noteArea={keyArea.right+px(8),top,badge.right-rightPad,top+height};
        }
        // Cache only the small premultiplied panel, never a second desktop.
        const int shadowDepth=px(7);
        badgePaint={badge.left-shadowDepth,badge.top-shadowDepth,badge.right+shadowDepth,
                    badge.bottom+2*shadowDepth};
        const int bw=badgePaint.right-badgePaint.left, bh=badgePaint.bottom-badgePaint.top;
        if(!contrast && dc && badgeSurface.create(dc,bw,bh)) {
            const auto toRect=[](RECT pr) {
                return snip::Rect{int(pr.left),int(pr.top),int(pr.right),int(pr.bottom)};
            };
            const auto body=toRect(badge), icon=toRect(tile), key=toRect(keyArea);
            const int radius=px(19), smallRadius=px(10);
            const auto frame=look.glass
                ?presentation::Backdrop{original.pixels,w,h}:presentation::Backdrop{};
            for(int j=0;j<bh;++j) for(int i=0;i<bw;++i)
                badgeSurface.pixels[size_t(j)*bw+i]=presentation::panelPixel(
                    badgePaint.left+i,badgePaint.top+j,body,icon,key,radius,smallRadius,thin,shadowDepth,frame);
        }
        if(dc) ReleaseDC(win,dc);
    }
    static void label(HDC dc,HFONT f,RECT r,const wchar_t* s,COLORREF color,UINT align=DT_LEFT) {
        const auto prior=f?SelectObject(dc,f):nullptr;
        SetTextColor(dc,color);
        DrawTextW(dc,s,-1,&r,align|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);
        if(prior && prior!=HGDI_ERROR) SelectObject(dc,prior);
    }
    RECT moved(RECT r) const { OffsetRect(&r,0,offsetY); return r; }
    void startMotion(HWND win) {
        if(SetTimer(win,MOTION_TIMER,16,nullptr)) {
            motionStart=GetTickCount64();
            offsetY=-px(9);
        }
    }
    void tickMotion(HWND win) {
        const auto ms=GetTickCount64()-motionStart;
        const auto old=moved(badgePaint);
        offsetY=-int(std::lround(px(9)*presentation::springOffset(
            unsigned(std::min<ULONGLONG>(ms,presentation::motionMs)))));
        if(ms>=presentation::motionMs) KillTimer(win,MOTION_TIMER);
        const auto next=moved(badgePaint);
        if(next.top!=old.top) {
            RECT damage;
            if(UnionRect(&damage,&old,&next)) InvalidateRect(win,&damage,FALSE);
        }
    }
    void drawBadge(HDC dc,RECT dirty) const {
        const auto area=moved(badgePaint);
        const auto body=moved(badge), tileBox=moved(tile), keyBox=moved(keyArea), icon=moved(glyph);
        RECT part{};
        if(!IntersectRect(&part,&area,&dirty)) return;
        if(int state=SaveDC(dc)) {
            const auto brush=static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
            if(!badgeSurface.old || badgeSurface.old==HGDI_ERROR ||
               !AlphaBlend(dc,part.left,part.top,part.right-part.left,part.bottom-part.top,
                           badgeSurface.dc,part.left-area.left,part.top-area.top,
                           part.right-part.left,part.bottom-part.top,{AC_SRC_OVER,0,255,AC_SRC_ALPHA})) {
                SelectObject(dc,brush);
                SelectObject(dc,GetStockObject(DC_PEN));
                SetDCBrushColor(dc,contrast?GetSysColor(COLOR_WINDOW):RGB(28,32,40));
                SetDCPenColor(dc,contrast?GetSysColor(COLOR_WINDOWFRAME):RGB(67,74,87));
                RoundRect(dc,body.left,body.top,body.right,body.bottom,px(38),px(38));
                if(!compactHint) {
                    SetDCBrushColor(dc,contrast?GetSysColor(COLOR_BTNFACE):RGB(43,50,62));
                    RoundRect(dc,tileBox.left,tileBox.top,tileBox.right,tileBox.bottom,px(16),px(16));
                    RoundRect(dc,keyBox.left,keyBox.top,keyBox.right,keyBox.bottom,px(16),px(16));
                }
            }
            SetBkMode(dc,TRANSPARENT);
            const UINT alignment=compactHint?DT_CENTER:DT_LEFT;
            const auto ink=contrast?GetSysColor(COLOR_WINDOWTEXT):RGB(248,250,255);
            const auto softInk=contrast?ink:RGB(199,211,228);
            label(dc,titleFont,moved(titleArea),L"Select an area",ink,alignment);
            label(dc,noteFont,moved(subArea),L"Drag to capture",softInk,alignment);
            if(!compactHint) {
                const auto keyInk=contrast?GetSysColor(COLOR_BTNTEXT):RGB(245,248,255);
                label(dc,noteFont,keyBox,L"Esc",keyInk,DT_CENTER);
                label(dc,noteFont,moved(noteArea),L"Cancel",softInk);
                SetDCBrushColor(dc,keyInk);
                const int m=px(5);
                const RECT marks[]={
                    {icon.left,icon.top,icon.left+m,icon.top+thin},
                    {icon.left,icon.top,icon.left+thin,icon.top+m},
                    {icon.right-m,icon.top,icon.right,icon.top+thin},
                    {icon.right-thin,icon.top,icon.right,icon.top+m},
                    {icon.left,icon.bottom-thin,icon.left+m,icon.bottom},
                    {icon.left,icon.bottom-m,icon.left+thin,icon.bottom},
                    {icon.right-m,icon.bottom-thin,icon.right,icon.bottom},
                    {icon.right-thin,icon.bottom-m,icon.right,icon.bottom}
                };
                for(const auto& mark:marks) FillRect(dc,&mark,brush);
            }
            RestoreDC(dc,state);
        }
    }
    void startDrag(POINT pt) {
        dragging=true;
        anchor=cursor={int(pt.x),int(pt.y)};
    }
    bool updateDrag(POINT pt) {
        if(pt.x==cursor.x && pt.y==cursor.y) return false;
        cursor={int(pt.x),int(pt.y)};
        selected=snip::selection(anchor,cursor,w,h);
        return true;
    }
    void render(HWND win) {
        struct { RGNDATAHEADER header{}; RECT rects[16]{}; } update;
        unsigned count=0;
        if(dragging) {
            // A rectangle drag invalidates just its changed bands. Obtain
            // those bands, not the bounding box, before BeginPaint clears it.
            if(auto region=CreateRectRgn(0,0,0,0)) {
                if(GetUpdateRgn(win,region,FALSE)==COMPLEXREGION &&
                   GetRegionData(region,sizeof(update),reinterpret_cast<RGNDATA*>(&update))!=0)
                    count=std::min<unsigned>(update.header.nCount,16);
                DeleteObject(region);
            }
        }
        Painting paint(win);
        const auto dc=paint.dc;
        const auto r=paint.ps.rcPaint;
        const snip::Rect dirty{int(r.left),int(r.top),int(r.right),int(r.bottom)};
        if(!dc || dirty.empty()) return;
        const auto renderPart=[&](snip::Rect part) {
            auto inside=snip::intersect(part,selected);
            if(!inside.empty())
                BitBlt(dc,inside.left,inside.top,inside.width(),inside.height(),
                       original.dc,inside.left,inside.top,SRCCOPY);
            for(const auto& band:snip::dimBands(part,selected))
                shade.paint(dc,original.pixels,w,band,presentation::brightness(dragging));
        };
        if(!count) renderPart(dirty);
        else for(unsigned i=0;i<count;++i) {
            const auto part=update.rects[i];
            renderPart(snip::intersect(dirty,{int(part.left),int(part.top),
                                              int(part.right),int(part.bottom)}));
        }
        if(!dragging) drawBadge(dc,r);
        else if(!selected.empty()) {
            const auto white=static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH));
            for(const auto& edge:snip::outline(selected,thin,bold,corner)) {
                const auto clipped=snip::intersect(dirty,edge);
                if(!clipped.empty()) {
                    auto part=native(clipped);
                    FillRect(dc,&part,white);
                }
            }
        }
    }
};

class App {
    HWND win=nullptr;
    const wchar_t* uiFont=L"Segoe UI";
    appearance::Preferences look;
    UINT taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
    NOTIFYICONDATAW icon{};
    std::unique_ptr<Session> session;
    wstring directory;
    shortcut::Binding binding;
    std::wstring keyLabel;
    bool busy=false, trayVersion4=false;
    tray::GlassMenu* activeMenu=nullptr;
    void addIcon() {
        icon.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP|NIF_SHOWTIP;
        Shell_NotifyIconW(NIM_ADD,&icon);
        icon.uVersion=NOTIFYICON_VERSION_4;
        trayVersion4=Shell_NotifyIconW(NIM_SETVERSION,&icon)!=FALSE;
    }
    void alert(const wchar_t* msg) {
        icon.uFlags=NIF_INFO;
        icon.dwInfoFlags=NIIF_WARNING;
        wcscpy_s(icon.szInfoTitle,TITLE);
        wcsncpy_s(icon.szInfo,msg,_TRUNCATE);
        if(!Shell_NotifyIconW(NIM_MODIFY,&icon)) MessageBoxW(nullptr,msg,TITLE,MB_OK|MB_ICONWARNING);
    }
    void updateTrayTip() {
        swprintf_s(icon.szTip,L"SnipIT  |  %ls%ls",keyLabel.c_str(),
                   binding.id?L"":L" (unavailable)");
    }
    bool acquireShortcut(unsigned id,shortcut::Key key) {
        return RegisterHotKey(win,id,key.mods|MOD_NOREPEAT,key.code)!=FALSE;
    }
    void registerShortcut() {
        if(!binding.id && acquireShortcut(1,binding.key)) binding.id=1;
        updateTrayTip();
    }
    void refreshTrayTip() {
        updateTrayTip();
        icon.uFlags=NIF_TIP|NIF_SHOWTIP;
        Shell_NotifyIconW(NIM_MODIFY,&icon);
    }
    static void selectComboValue(HWND combo,unsigned value) {
        auto count=SendMessageW(combo,CB_GETCOUNT,0,0);
        for(LRESULT i=0;i<count;++i) {
            if(SendMessageW(combo,CB_GETITEMDATA,i,0)==LRESULT(value)) {
                SendMessageW(combo,CB_SETCURSEL,i,0);
                return;
            }
        }
    }
    static void addComboValue(HWND combo,const wstring& label,unsigned value) {
        auto row=SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
        if(row>=0) SendMessageW(combo,CB_SETITEMDATA,row,value);
    }
    static unsigned readComboValue(HWND combo) {
        auto selected=SendMessageW(combo,CB_GETCURSEL,0,0);
        return selected<0?0u:unsigned(SendMessageW(combo,CB_GETITEMDATA,selected,0));
    }
    static INT_PTR CALLBACK shortcutProc(HWND dialog,UINT msg,WPARAM wp,LPARAM lp) noexcept {
        if(msg==WM_INITDIALOG) SetWindowLongPtrW(dialog,DWLP_USER,lp);
        auto app=reinterpret_cast<App*>(GetWindowLongPtrW(dialog,DWLP_USER));
        if(!app || (msg!=WM_INITDIALOG && msg!=WM_COMMAND && msg!=WM_CLOSE)) return FALSE;
        auto mods=GetDlgItem(dialog,IDC_MODIFIERS), keys=GetDlgItem(dialog,IDC_KEY);
        try {
            if(msg==WM_INITDIALOG) {
                for(unsigned mod:{6,3,5,7})
                    addComboValue(mods,shortcut::Key{'Z',mod}.modifierLabel(),mod);
                auto addKey=[&](unsigned code){
                    addComboValue(keys,shortcut::Key{code,6}.keyLabel(),code);
                };
                for(unsigned code='A';code<='Z';++code) addKey(code);
                for(unsigned code='0';code<='9';++code) addKey(code);
                for(unsigned code=0x70;code<=0x7a;++code) addKey(code);
                selectComboValue(mods,app->binding.key.mods);
                selectComboValue(keys,app->binding.key.code);
                return TRUE;
            }
            if(msg==WM_CLOSE || LOWORD(wp)==IDCANCEL) {
                EndDialog(dialog,IDCANCEL);
                return TRUE;
            }
            if(LOWORD(wp)==IDC_DEFAULT_SHORTCUT) {
                auto defaults=shortcut::fromRegistry();
                selectComboValue(mods,defaults.mods);
                selectComboValue(keys,defaults.code);
                return TRUE;
            }
            if(LOWORD(wp)==IDOK) {
                auto key=shortcut::Key{readComboValue(keys),readComboValue(mods)};
                auto newLabel=key.valid()?key.label():L"";
                auto result=shortcut::replace(app->binding,key,
                    [app](unsigned slot,shortcut::Key k){return app->acquireShortcut(slot,k);},
                    storeHotkey,[app](unsigned slot){UnregisterHotKey(app->win,slot);});
                if(result==shortcut::Change::ok) {
                    app->keyLabel=std::move(newLabel);
                    app->refreshTrayTip();
                    EndDialog(dialog,IDOK);
                } else {
                    const wchar_t* message=result==shortcut::Change::unavailable
                        ?L"Windows or another app is using that shortcut. Choose another."
                        :result==shortcut::Change::settingsFailure
                        ?L"Could not save your shortcut. The original shortcut was kept."
                        :L"Choose both modifiers and a key.";
                    MessageBoxW(dialog,message,TITLE,MB_OK|MB_ICONEXCLAMATION);
                }
                return TRUE;
            }
        } catch(...) {
            EndDialog(dialog,IDCANCEL);
            return TRUE;
        }
        return FALSE;
    }
    void changeHotkey() {
        busy=true;
        const auto result=DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_SHORTCUT),
                                          win,shortcutProc,reinterpret_cast<LPARAM>(this));
        busy=false;
        if(result==-1) alert(L"Could not open the shortcut settings.");
    }
    void showHotkeyConflict() {
        const auto text=keyLabel+L" is unavailable. Use the tray icon to capture. Close the conflicting app, then choose Retry shortcut or Change shortcut in the tray menu.";
        alert(text.c_str());
    }
    void begin() {
        if(session || busy) return;
        auto s=std::make_unique<Session>();
        if(!s->freeze()) { alert(L"Could not capture this display. Try again on the normal Windows desktop."); return; }
        session=std::move(s);
        auto& current=*session;
        if(!SetWindowPos(win,HWND_TOPMOST,current.x,current.y,current.w,current.h,SWP_NOACTIVATE)) {
            finish();
            alert(L"Could not position the capture overlay.");
            return;
        }
        auto view=look;
        view.glass=view.glass && !view.contrast && appearance::userTransparency(true);
        current.positionBadge(win,uiFont,view);
        if(view.motion) current.startMotion(win);
        ShowWindow(win,SW_SHOW);
        SetForegroundWindow(win);
        SetFocus(win);
        InvalidateRect(win,nullptr,FALSE);
        UpdateWindow(win);
    }
    void finish(bool commit=false) {
        if(!session) return;
        auto s=std::move(session);
        KillTimer(win,MOTION_TIMER);
        if(GetCapture()==win) ReleaseCapture();
        ShowWindow(win,SW_HIDE);
        if(!commit) return;
        GdiFlush();
        auto image=snip::crop(s->original.pixels,s->w,s->h,s->selected);
        s.reset();
        if(!image.pixels) return;
        output::Bytes png;
        auto saveStatus=output::SaveResult::write;
        try { png=output::encode(image); }
        catch(const std::bad_alloc&) {}
        output::ClipboardPayload payload(image,png);
        // Usually publish before touching disk. If the clipboard is locked,
        // save before retrying instead of making both outputs wait.
        auto clip=payload.put(win);
        try { saveStatus=output::save(directory,png); }
        catch(const std::bad_alloc&) {}
        for(int retry=0;clip==output::ClipboardResult::busy && retry<14;++retry) {
            if(retry) Sleep(20);
            clip=payload.put(win);
        }
        const bool copied=clip==output::ClipboardResult::copied;
        if(saveStatus!=output::SaveResult::ok) {
            const wchar_t* reason=saveStatus==output::SaveResult::folder
                ?L"Choose a writable captures folder from the tray."
                :saveStatus==output::SaveResult::png
                ?L"Could not create a PNG."
                :L"Check free space and access to the captures folder.";
            const auto text=wstring(copied?L"Copied, but not saved. ":L"Could not save or copy. ")+reason;
            alert(text.c_str());
        } else if(!copied) {
            alert(clip==output::ClipboardResult::busy
                ?L"Saved, but the clipboard is busy. Open the captures folder from the tray."
                :L"Saved, but the clipboard copy failed. Open the captures folder from the tray.");
        }
    }
    void changeFolder() {
        busy=true;
        output::Com<IFileDialog> dlg;
        if(SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,
                                      IID_PPV_ARGS(&dlg.p)))) {
            FILEOPENDIALOGOPTIONS flags=0;
            dlg->GetOptions(&flags);
            dlg->SetOptions(flags|FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST);
            dlg->SetTitle(L"Save SnipIT images in");
            dlg->SetOkButtonLabel(L"Select folder");
            output::Com<IShellItem> initial;
            if(SUCCEEDED(SHCreateItemFromParsingName(directory.c_str(),nullptr,IID_PPV_ARGS(&initial.p))))
                dlg->SetFolder(initial.p);
            output::Com<IShellItem> choice;
            PWSTR path=nullptr;
            if(SUCCEEDED(dlg->Show(win)) && SUCCEEDED(dlg->GetResult(&choice.p)) &&
               SUCCEEDED(choice->GetDisplayName(SIGDN_FILESYSPATH,&path))) {
                std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> guard(path,CoTaskMemFree);
                wstring chosen(path);
                if(chosen.size()>200)
                    alert(L"Choose a shorter folder path (at most 200 characters).");
                else if(!output::writableFolder(chosen))
                    alert(L"Can't write to that folder. The original folder was kept.");
                else if(!writeValue(SETTINGS,L"Folder",chosen))
                    alert(L"Could not save your folder setting. The original folder was kept.");
                else directory=std::move(chosen);
            }
        } else alert(L"Could not open the Windows folder picker.");
        busy=false;
    }
    POINT trayPoint(WPARAM coordinate) const {
        POINT p{GET_X_LPARAM(coordinate),GET_Y_LPARAM(coordinate)};
        if(p.x!=-1 || p.y!=-1) return p;
        NOTIFYICONIDENTIFIER id{};
        id.cbSize=sizeof(id); id.hWnd=win; id.uID=icon.uID;
        RECT r{};
        if(SUCCEEDED(Shell_NotifyIconGetRect(&id,&r)))
            return {(r.left+r.right)/2,(r.top+r.bottom)/2};
        GetCursorPos(&p);
        return p;
    }
    void menu(POINT p) {
        if(session||busy) return;
        const bool startup=!readValue(RUN,TITLE).empty();
        using tray::Glyph;
        std::vector<tray::Entry> rows;
        rows.reserve(10);
        rows.push_back({CAPTURE,L"New snip",L"&New snip",binding.id?keyLabel:L"",Glyph::capture,L'N'});
        if(!binding.id)
            rows.push_back({RETRY_HOTKEY,L"Retry shortcut",L"&Retry shortcut",keyLabel,Glyph::retry,L'R'});
        rows.push_back({0,L"",L"",L""});
        rows.push_back({OPEN,L"Open captures folder",L"&Open captures folder",L"",Glyph::open,L'O'});
        rows.push_back({FOLDER,L"Change folder...",L"Change &folder...",L"",Glyph::folder,L'F'});
        rows.push_back({CHANGE_HOTKEY,L"Change shortcut...",L"Change s&hortcut...",L"",Glyph::keys,L'H'});
        rows.push_back({STARTUP,L"Start at sign-in",L"&Start at sign-in",startup?L"On":L"",Glyph::power,L'S',startup});
        rows.push_back({0,L"",L"",L""});
        rows.push_back({EXIT_APP,L"Exit SnipIT",L"E&xit SnipIT",L"",Glyph::exit,L'X'});
        const auto makeMenu=[&]() {
            auto m=CreatePopupMenu();
            if(!m) return m;
            for(const auto& row:rows) {
                std::wstring caption=row.native;
                if(!row.hint.empty() && row.id!=STARTUP) caption+=L"\t"+row.hint;
                const auto ok=row.id?AppendMenuW(m,MF_STRING|(row.checked?MF_CHECKED:0),
                                                row.id,caption.c_str())
                                    :AppendMenuW(m,MF_SEPARATOR,0,nullptr);
                if(!ok) { DestroyMenu(m); return HMENU(nullptr); }
            }
            SetMenuDefaultItem(m,CAPTURE,FALSE);
            return m;
        };
        auto m=makeMenu();
        if(!m) return;
        tray::GlassMenu glassMenu;
        // High contrast keeps the unchanged system rendering; opacity-off
        // uses the same styled rows with an opaque backdrop.
        if(!look.contrast) {
            if(glassMenu.prepare(m,rows,p,uiFont,look.glass && appearance::userTransparency(true)))
                activeMenu=&glassMenu;
            else {
                DestroyMenu(m);
                m=makeMenu();
                if(!m) return;
            }
        }
        SetForegroundWindow(win);
        busy=true;
        const auto cmd=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON|TPM_WORKAREA,p.x,p.y,0,win,nullptr);
        busy=false;
        activeMenu=nullptr;
        DestroyMenu(m); PostMessageW(win,WM_NULL,0,0);
        if(!cmd) Shell_NotifyIconW(NIM_SETFOCUS,&icon);
        switch(cmd) {
        case CAPTURE: PostMessageW(win,SNIP,0,0); break;
        case RETRY_HOTKEY:
            registerShortcut();
            refreshTrayTip();
            if(!binding.id) showHotkeyConflict();
            break;
        case OPEN:
            if(!output::ensureFolder(directory) ||
              reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",directory.c_str(),nullptr,nullptr,SW_SHOW))<=32)
                alert(L"Could not open the folder. Choose another from the tray menu.");
            break;
        case FOLDER: changeFolder(); break;
        case CHANGE_HOTKEY: changeHotkey(); break;
        case STARTUP: {
            wchar_t path[32768];
            auto n=GetModuleFileNameW(nullptr,path,32768);
            bool ok=startup?RegDeleteKeyValueW(HKEY_CURRENT_USER,RUN,TITLE)==ERROR_SUCCESS:
              n && n<32768 && writeValue(RUN,TITLE,L"\""+wstring(path)+L"\" --startup");
            if(!ok) alert(L"Could not change the sign-in setting.");
            break;
        }
        case EXIT_APP: DestroyWindow(win); break;
        }
    }
public:
    LRESULT dispatch(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
        if(msg==taskbarCreated && taskbarCreated) { addIcon(); return 0; }
        POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        switch(msg) {
        case WM_CREATE: {
            win=hwnd;
            uiFont=chooseUIFont();
            look=appearance::read();
            directory=readValue(SETTINGS,L"Folder");
            if(directory.empty()) directory=pictures();
            icon.cbSize=sizeof(icon); icon.hWnd=win; icon.uID=1; icon.uCallbackMessage=TRAY;
            icon.hIcon=LoadIconW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(101));
            binding.key=shortcut::fromRegistry(readHotkey());
            keyLabel=binding.key.label();
            registerShortcut();
            addIcon();
            if(!binding.id) showHotkeyConflict();
            return 0;
        }
        case WM_HOTKEY:
            if(binding.id && wp==binding.id && binding.key.matches(HIWORD(lp),LOWORD(lp))) begin();
            return 0;
        case SNIP: begin(); return 0;
        case TRAY:
            if(trayVersion4) {
                if(HIWORD(lp)!=icon.uID) return 0;
                const auto notice=LOWORD(lp);
                if(notice==WM_CONTEXTMENU) menu(trayPoint(wp));
                if(notice==WM_LBUTTONUP || notice==NIN_KEYSELECT || notice==NIN_SELECT)
                    PostMessageW(win,SNIP,0,0);
            } else if(wp==icon.uID) {
                if(lp==WM_RBUTTONUP) { POINT p{}; GetCursorPos(&p); menu(p); }
                if(lp==WM_LBUTTONUP) PostMessageW(win,SNIP,0,0);
            }
            return 0;
        case WM_MEASUREITEM:
            if(activeMenu && lp && activeMenu->measure(*reinterpret_cast<MEASUREITEMSTRUCT*>(lp))) return TRUE;
            break;
        case WM_DRAWITEM:
            if(activeMenu && lp && activeMenu->draw(*reinterpret_cast<const DRAWITEMSTRUCT*>(lp))) return TRUE;
            break;
        case WM_MENUCHAR:
            if(activeMenu) return activeMenu->mnemonic(wchar_t(LOWORD(wp)));
            break;
        case WM_ERASEBKGND: return 1;
        case WM_SETTINGCHANGE: case WM_SYSCOLORCHANGE:
            look=appearance::read();
            if(session) finish();
            break;
        case WM_TIMER:
            if(wp==MOTION_TIMER) {
                if(session && !session->dragging) session->tickMotion(win);
                else KillTimer(win,MOTION_TIMER);
                return 0;
            }
            break;
        case WM_PAINT:
            if(session) { session->render(win); return 0; }
            break;
        case WM_KEYDOWN:
            if(wp==VK_ESCAPE) finish();
            return 0;
        case WM_LBUTTONDOWN:
            if(session && !session->dragging) {
                KillTimer(win,MOTION_TIMER);
                session->startDrag(pt);
                SetCapture(win);
                if(GetCapture()!=win) { finish(); return 0; }
                // Entering drag changes dimming across the full desktop.
                // Subsequent pointer movement only repaints changed bounds.
                InvalidateRect(win,nullptr,FALSE);
            }
            return 0;
        case WM_MOUSEMOVE:
            if(session && session->dragging) {
                const auto old=session->selected;
                if(session->updateDrag(pt)) {
                    for(const auto& part:snip::selectionDamage(old,session->selected,session->bold)) {
                        if(part.empty()) continue;
                        const auto dirty=Session::native(part);
                        InvalidateRect(win,&dirty,FALSE);
                    }
                }
            }
            return 0;
        case WM_LBUTTONUP:
            if(session && session->dragging) { session->updateDrag(pt); finish(true); }
            return 0;
        case WM_CAPTURECHANGED: if(session && session->dragging) finish(); break;
        case WM_CANCELMODE: case WM_RBUTTONDOWN: case WM_DISPLAYCHANGE: finish(); break;
        case WM_ACTIVATEAPP: if(!wp) finish(); break;
        case WM_CLOSE: if(session) { finish(); return 0; } break;
        case WM_DESTROY:
            if(binding.id) UnregisterHotKey(win,binding.id);
            Shell_NotifyIconW(NIM_DELETE,&icon);
            PostQuitMessage(0); return 0;
        }
        return DefWindowProcW(hwnd,msg,wp,lp);
    }
    void recover() {
        finish(); busy=false;
        alert(L"Not enough resources to complete this capture.");
    }
};

LRESULT CALLBACK WindowProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    static App app;
    try { return app.dispatch(hwnd,msg,wp,lp); }
    catch(...) { app.recover(); return 0; }
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR args,int) {
    const std::wstring_view command(args);
    const auto request=release::noticeRequest(command);
    const bool noticeCommand=command.substr(0,release::announce.size())==release::announce ||
                             command.substr(0,release::notifyOnly.size())==release::notifyOnly;
    if(noticeCommand && !request.valid) return 1;
    SetThreadUILanguage(MAKELANGID(LANG_ENGLISH,SUBLANG_ENGLISH_US));
    if(request.notificationOnly) {
        try { updateNotice::showOnly(instance,request.prior); } catch(...) {}
        return 0;
    }
    auto mutex=CreateMutexW(nullptr,FALSE,L"Local\\SnipIT-5D532A89-FB94-49DB-AF1E-E1987C846C59");
    if(!mutex) return 1;
    if(GetLastError()==ERROR_ALREADY_EXISTS) {
        CloseHandle(mutex);
        if(request.valid) {
            // Someone already started the new instance during the upgrade.
            // Use an independently owned transient notification icon.
            try { updateNotice::showOnly(instance,request.prior); } catch(...) {}
        } else if(!args[0])
            if(HWND existing=FindWindowW(CLASS_NAME,nullptr)) PostMessageW(existing,SNIP,0,0);
        return 0;
    }
    if(FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED))) {
        CloseHandle(mutex); return 1;
    }
    const bool winrt=SUCCEEDED(RoInitialize(RO_INIT_SINGLETHREADED));
    WNDCLASSEXW wc{}; wc.cbSize=sizeof(wc);
    wc.hInstance=instance; wc.lpfnWndProc=WindowProc; wc.lpszClassName=CLASS_NAME;
    wc.hCursor=LoadCursorW(nullptr,IDC_CROSS);
    wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));
    const auto window=RegisterClassExW(&wc)
        ?CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST,CLASS_NAME,TITLE,WS_POPUP,
                         0,0,0,0,nullptr,nullptr,instance,nullptr):nullptr;
    if(!window) {
        MessageBoxW(nullptr,L"Could not start SnipIT.",TITLE,MB_ICONERROR);
        if(winrt) RoUninitialize();
        CoUninitialize(); CloseHandle(mutex); return 1;
    }
    if(request.valid) {
        try { updateNotice::show(window,updateNotice::ICON_ID,request.prior); } catch(...) {}
    }
    MSG msg;
    while(GetMessageW(&msg,nullptr,0,0)>0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    if(winrt) RoUninitialize();
    CoUninitialize(); CloseHandle(mutex); return 0;
}

