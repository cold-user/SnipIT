#pragma once
#include "crop.hpp"
#include <windows.h>
#include <wincodec.h>
#include <shlobj.h>
#include <string>
#include <limits>
#include <cstring>
#include <vector>

namespace output {
using snip::Bitmap;
using Bytes=std::vector<BYTE>;
template<class T> struct Com {
    T* p=nullptr;
    ~Com(){ if (p) p->Release(); }
    T* operator->() const { return p; }
    Com()=default;
    Com(const Com&)=delete;
    Com& operator=(const Com&)=delete;
};

inline Bytes encode(const Bitmap& image) {
    Com<IWICImagingFactory> factory;
    Com<IWICBitmapEncoder> encoder;
    Com<IWICBitmapFrameEncode> frame;
    Com<IStream> stream;
    WICPixelFormatGUID fmt=GUID_WICPixelFormat32bppBGRA;
    if (!image.pixels || image.pixelCount()>UINT_MAX/4 ||
        FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&factory.p))) ||
        FAILED(CreateStreamOnHGlobal(nullptr,TRUE,&stream.p)) ||
        FAILED(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder.p)) ||
        FAILED(encoder->Initialize(stream.p,WICBitmapEncoderNoCache)) ||
        FAILED(encoder->CreateNewFrame(&frame.p,nullptr)) ||
        FAILED(frame->Initialize(nullptr)) ||
        FAILED(frame->SetSize(image.width,image.height)) ||
        FAILED(frame->SetPixelFormat(&fmt)) || fmt!=GUID_WICPixelFormat32bppBGRA ||
        FAILED(frame->WritePixels(image.height,image.width*4,UINT(image.pixelCount()*4),
               reinterpret_cast<BYTE*>(const_cast<std::uint32_t*>(image.pixels.get())))) ||
        FAILED(frame->Commit()) || FAILED(encoder->Commit())) return {};
    STATSTG stat{};
    if (FAILED(stream->Stat(&stat,STATFLAG_NONAME)) || stat.cbSize.HighPart ||
        FAILED(stream->Seek({},STREAM_SEEK_SET,nullptr))) return {};
    Bytes data(stat.cbSize.LowPart);
    ULONG read=0;
    if (FAILED(stream->Read(data.data(),ULONG(data.size()),&read)) || read!=data.size()) return {};
    return data;
}

inline bool isDirectory(const std::wstring& path) {
    const auto attr=GetFileAttributesW(path.c_str());
    return attr!=INVALID_FILE_ATTRIBUTES && (attr&FILE_ATTRIBUTE_DIRECTORY);
}
inline bool ensureFolder(const std::wstring& path) {
    if(path.empty()) return false;
    if(isDirectory(path)) return true;
    const int rc=SHCreateDirectoryExW(nullptr,path.c_str(),nullptr);
    return (rc==ERROR_SUCCESS || rc==ERROR_ALREADY_EXISTS || rc==ERROR_FILE_EXISTS) &&
           isDirectory(path);
}
inline bool nameConflict(DWORD e) { return e==ERROR_FILE_EXISTS || e==ERROR_ALREADY_EXISTS; }

// SnipIT opens files only on its UI thread. CREATE_NEW still guards against
// collisions across processes and previously interrupted saves.
inline HANDLE createWorkFile(const std::wstring& directory,std::wstring& name,
                             DWORD access,DWORD flags,DWORD* error=nullptr) {
    static unsigned serial=0;
    const auto base=directory+L"\\.SnipIT-"+std::to_wstring(GetCurrentProcessId())+L"-";
    for(unsigned tries=0;tries<100;++tries) {
        name=base+std::to_wstring(++serial)+L".tmp";
        auto f=CreateFileW(name.c_str(),access,0,nullptr,CREATE_NEW,flags,nullptr);
        if(f!=INVALID_HANDLE_VALUE) return f;
        const auto err=GetLastError();
        if(!nameConflict(err)) {
            if(error) *error=err;
            return INVALID_HANDLE_VALUE;
        }
    }
    if(error) *error=ERROR_FILE_EXISTS;
    return INVALID_HANDLE_VALUE;
}
inline bool writableFolder(const std::wstring& directory) {
    if(!isDirectory(directory)) return false;
    std::wstring name;
    auto h=createWorkFile(directory,name,GENERIC_WRITE|DELETE,
                          FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE);
    if(h==INVALID_HANDLE_VALUE) return false;
    return CloseHandle(h)!=FALSE;
}

enum class SaveResult { ok, png, folder, write };
inline SaveResult save(const std::wstring& directory,const Bytes& png) {
    if(png.empty()) return SaveResult::png;
    if(!ensureFolder(directory)) return SaveResult::folder;
    SYSTEMTIME t; GetLocalTime(&t);
    wchar_t stamp[80];
    swprintf_s(stamp,L"SnipIT %04d-%02d-%02d %02d-%02d-%02d.%03d",
               t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds);
    const auto base=directory+L"\\"+stamp;
    struct StagedFile {
        std::wstring name;
        bool created=false;
        ~StagedFile() { if(created) DeleteFileW(name.c_str()); }
    } stage;
    DWORD error=0;
    auto f=createWorkFile(directory,stage.name,GENERIC_WRITE,FILE_ATTRIBUTE_NORMAL,&error);
    if(f==INVALID_HANDLE_VALUE)
        return error==ERROR_ACCESS_DENIED?SaveResult::folder:SaveResult::write;
    stage.created=true;
    DWORD wrote=0;
    const bool complete=WriteFile(f,png.data(),DWORD(png.size()),&wrote,nullptr) &&
                        wrote==png.size();
    if(!CloseHandle(f) || !complete) return SaveResult::write;
    // Publish only a complete image, by renaming on the same filesystem.
    // MoveFileEx without REPLACE_EXISTING will never overwrite a capture.
    for(int n=0;n<100;++n) {
        const auto name=base+(n?L" ("+std::to_wstring(n)+L")":L"")+L".png";
        if(MoveFileExW(stage.name.c_str(),name.c_str(),0)) {
            stage.created=false;
            return SaveResult::ok;
        }
        if(!nameConflict(GetLastError())) return SaveResult::write;
    }
    return SaveResult::write;
}

// Clipboard owns successfully published movable handles. Supply PNG for alpha,
// a white-backed CF_DIB for consumers that don't understand transparency.
// Allocate both formats before opening or clearing the clipboard.
struct ClipboardBlock {
    HGLOBAL value=nullptr;
    explicit ClipboardBlock(size_t size) {
        if(size) value=GlobalAlloc(GMEM_MOVEABLE,size);
    }
    template<class Fill> void fill(Fill&& fn) {
        if(!value) return;
        if(auto p=GlobalLock(value)) {
            fn(p);
            GlobalUnlock(value);
        } else {
            GlobalFree(value); value=nullptr;
        }
    }
    ClipboardBlock(const ClipboardBlock&)=delete;
    ~ClipboardBlock() { if(value) GlobalFree(value); }
    bool publish(UINT format) {
        if(!value || !format || !SetClipboardData(format,value)) return false;
        value=nullptr;
        return true;
    }
};
enum class ClipboardResult { busy, failed, copied };
class ClipboardPayload {
    const UINT pngFormat=RegisterClipboardFormatW(L"PNG");
    ClipboardBlock pngData, bmpData;
public:
    ClipboardPayload(const Bitmap& image,const Bytes& png):
        pngData(pngFormat?png.size():0),
        bmpData(sizeof(BITMAPINFOHEADER)+image.pixelCount()*sizeof(std::uint32_t)) {
        BITMAPINFOHEADER header{};
        header.biSize=sizeof(header); header.biWidth=image.width;
        header.biHeight=image.height; header.biPlanes=1;
        header.biBitCount=32; header.biCompression=BI_RGB;
        pngData.fill([&](void* p){ memcpy(p,png.data(),png.size()); });
        // Write the fallback bitmap straight into clipboard-owned memory,
        // avoiding an extra full-size buffer and copy.
        bmpData.fill([&](void* p){
            memcpy(p,&header,sizeof(header));
            auto dest=static_cast<std::uint32_t*>(p)+sizeof(header)/sizeof(std::uint32_t);
            for(int y=image.height-1;y>=0;--y) {
                auto row=image.pixels.get()+size_t(y)*image.width;
                snip::clipboardBgrCopy(dest,row,image.width);
                dest+=image.width;
            }
        });
    }
    ClipboardResult put(HWND owner) {
        if(!pngData.value && !bmpData.value) return ClipboardResult::failed;
        if(!OpenClipboard(owner)) return ClipboardResult::busy;
        bool ok=false;
        if(EmptyClipboard()) {
            ok=pngData.publish(pngFormat);
            ok=bmpData.publish(CF_DIB) || ok;
        }
        CloseClipboard();
        return ok?ClipboardResult::copied:ClipboardResult::failed;
    }
};
} // namespace output

