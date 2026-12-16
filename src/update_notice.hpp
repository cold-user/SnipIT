#pragma once
#include <windows.h>
#include <shellapi.h>
#include "release.hpp"

namespace updateNotice {
constexpr UINT CALLBACK_MESSAGE=WM_APP+37;
constexpr UINT ICON_ID=1;
constexpr ULONGLONG HOST_LIMIT_MS=120000;

inline bool show(HWND window,UINT id,release::Version prior) {
    NOTIFYICONDATAW notice{};
    notice.cbSize=sizeof(notice);
    notice.hWnd=window;
    notice.uID=id;
    notice.uFlags=NIF_INFO;
    notice.dwInfoFlags=NIIF_INFO|NIIF_NOSOUND|NIIF_RESPECT_QUIET_TIME;
    const auto title=L"SnipIT updated to "+release::display(release::current);
    wcsncpy_s(notice.szInfoTitle,title.c_str(),_TRUNCATE);
    wcsncpy_s(notice.szInfo,release::whatsNew(prior),_TRUNCATE);
    // Windows controls its own notification display time, settings and quiet
    // mode. Never fall back to a modal message if the shell declines.
    return Shell_NotifyIconW(NIM_MODIFY,&notice)!=FALSE;
}

inline LRESULT CALLBACK hostProc(HWND wnd,UINT msg,WPARAM wp,LPARAM lp) {
    if(msg==CALLBACK_MESSAGE) {
        const auto code=LOWORD(lp);
        if(code==NIN_BALLOONHIDE || code==NIN_BALLOONTIMEOUT || code==NIN_BALLOONUSERCLICK) {
            PostQuitMessage(0);
            return 0;
        }
    }
    if(msg==WM_CLOSE || (msg==WM_ENDSESSION && wp)) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(wnd,msg,wp,lp);
}

inline void showOnly(HINSTANCE instance,release::Version prior) {
    WNDCLASSEXW wc{};
    wc.cbSize=sizeof(wc);
    wc.hInstance=instance;
    wc.lpfnWndProc=hostProc;
    wc.lpszClassName=release::noticeClass;
    if(!RegisterClassExW(&wc)) return;
    auto window=CreateWindowExW(WS_EX_TOOLWINDOW,release::noticeClass,L"SnipIT",
                                WS_POPUP,0,0,0,0,nullptr,nullptr,instance,nullptr);
    if(!window) return;
    NOTIFYICONDATAW tray{};
    tray.cbSize=sizeof(tray);
    tray.hWnd=window;
    tray.uID=ICON_ID;
    tray.uFlags=NIF_ICON|NIF_TIP|NIF_MESSAGE|NIF_SHOWTIP;
    tray.uCallbackMessage=CALLBACK_MESSAGE;
    tray.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));
    wcscpy_s(tray.szTip,L"SnipIT update");
    if(Shell_NotifyIconW(NIM_ADD,&tray)) {
        tray.uVersion=NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION,&tray);
        if(show(window,ICON_ID,prior)) {
            const auto deadline=GetTickCount64()+HOST_LIMIT_MS;
            bool waiting=true;
            while(waiting) {
                const auto now=GetTickCount64();
                if(now>=deadline || MsgWaitForMultipleObjectsEx(0,nullptr,DWORD(deadline-now),
                                                               QS_ALLINPUT,MWMO_INPUTAVAILABLE)!=WAIT_OBJECT_0)
                    break;
                MSG msg{};
                while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
                    if(msg.message==WM_QUIT) { waiting=false; break; }
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }
            }
        }
        // Only this temporary notification host exits. No capture window,
        // hotkey, startup registration, or persistent tray app was started.
        Shell_NotifyIconW(NIM_DELETE,&tray);
    }
    DestroyWindow(window);
}
} // namespace updateNotice

