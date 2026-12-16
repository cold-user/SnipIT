#include <windows.h>
#include <tlhelp32.h>
#include <winver.h>
#include <array>
#include <string>
#include <vector>
#include <cwchar>
#include "release.hpp"

namespace {
constexpr wchar_t uninstallKey[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\SnipIT";
constexpr wchar_t instanceMutex[]=L"Local\\SnipIT-5D532A89-FB94-49DB-AF1E-E1987C846C59";
constexpr wchar_t windowClass[]=L"SnipIT.Tray.v1";
constexpr wchar_t appName[]=L"SnipIT.exe";
// The executable is intentionally last: during a failed update the old app
// remains usable, and during a successful one old UI can't launch new files.
constexpr std::array<const wchar_t*,4> files={L"LICENSE", L"SnipIT-source.zip", L"Uninstall.exe", appName};
enum Result { good=0, invalid=2, busy=3, rolledBack=4, rollbackFailed=5, newer=6, restartFailed=7 };

struct Handle {
    HANDLE value=nullptr;
    ~Handle(){ if(valid()) CloseHandle(value); }
    bool valid() const { return value && value!=INVALID_HANDLE_VALUE; }
    Handle()=default;
    explicit Handle(HANDLE h):value(h){}
    Handle(const Handle&)=delete;
};
using std::wstring;
bool equal(const wstring& a,const wstring& b) {
    return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE)==CSTR_EQUAL;
}
bool under(const wstring& root,const wstring& child) {
    return child.size()>root.size()+1 && child[root.size()]==L'\\' &&
           CompareStringOrdinal(root.c_str(),int(root.size()),child.c_str(),int(root.size()),TRUE)==CSTR_EQUAL;
}
wstring fullPath(const wchar_t* path) {
    if(!path || wcslen(path)<3 || path[1]!=L':' || path[2]!=L'\\') return {};
    wchar_t result[32768];
    const auto n=GetFullPathNameW(path,ARRAYSIZE(result),result,nullptr);
    if(!n || n>=ARRAYSIZE(result)) return {};
    wstring out(result,n);
    while(out.size()>3 && out.back()==L'\\') out.pop_back();
    return out;
}
wstring canonical(const wstring& path,bool directory=false) {
    Handle h(CreateFileW(path.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                          nullptr,OPEN_EXISTING,directory?FILE_FLAG_BACKUP_SEMANTICS:0,nullptr));
    if(!h.valid()) return {};
    wchar_t resolved[32768];
    const auto n=GetFinalPathNameByHandleW(h.value,resolved,ARRAYSIZE(resolved),FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);
    return n && n<ARRAYSIZE(resolved)?wstring(resolved,n):L"";
}
wstring regString(const wchar_t* key) {
    wchar_t value[4096]{};
    DWORD size=sizeof(value);
    if(RegGetValueW(HKEY_CURRENT_USER,uninstallKey,key,RRF_RT_REG_SZ|RRF_SUBKEY_WOW6464KEY,
                    nullptr,value,&size)!=ERROR_SUCCESS) return {};
    return value;
}
struct Version {
    DWORD ms=0, ls=0;
    bool valid=false;
};
Version fileVersion(const wstring& path) {
    DWORD ignored=0;
    const auto size=GetFileVersionInfoSizeW(path.c_str(),&ignored);
    if(!size || size>1024*1024) return {};
    std::vector<BYTE> data(size);
    if(!GetFileVersionInfoW(path.c_str(),0,size,data.data())) return {};
    void* raw=nullptr;
    UINT length=0;
    if(!VerQueryValueW(data.data(),L"\\StringFileInfo\\040904B0\\ProductName",&raw,&length) ||
       !raw || length<6 || length>7 ||
       std::wmemcmp(static_cast<const wchar_t*>(raw),L"SnipIT",length)!=0) return {};
    if(!VerQueryValueW(data.data(),L"\\",&raw,&length) || length<sizeof(VS_FIXEDFILEINFO)) return {};
    const auto& fixed=*static_cast<VS_FIXEDFILEINFO*>(raw);
    if(fixed.dwSignature!=0xfeef04bd || fixed.dwFileType!=VFT_APP || HIWORD(fixed.dwFileVersionMS)!=1)
        return {};
    return {fixed.dwFileVersionMS,fixed.dwFileVersionLS,true};
}
bool matchingInstall(const wstring& root) {
    if(root.size()<4 || !equal(regString(L"DisplayName"),L"SnipIT")) return false;
    const auto registered=fullPath(regString(L"InstallLocation").c_str());
    const auto target=canonical(root,true);
    return !registered.empty() && !target.empty() && equal(canonical(registered,true),target) &&
           fileVersion(root+L"\\"+appName).valid;
}
bool sameOwner(HANDLE process) {
    Handle ours, theirs;
    if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&ours.value) ||
       !OpenProcessToken(process,TOKEN_QUERY,&theirs.value)) return false;
    alignas(TOKEN_USER) BYTE a[256],b[256];
    DWORD size=0;
    return GetTokenInformation(ours.value,TokenUser,a,sizeof(a),&size) &&
           GetTokenInformation(theirs.value,TokenUser,b,sizeof(b),&size) &&
           EqualSid(reinterpret_cast<TOKEN_USER*>(a)->User.Sid,reinterpret_cast<TOKEN_USER*>(b)->User.Sid);
}
bool exactProcess(HANDLE handle,DWORD pid,DWORD session,
                  const wstring& exe,const wstring& canonicalExe) {
    DWORD pSession=0;
    if(!ProcessIdToSessionId(pid,&pSession) || pSession!=session || !sameOwner(handle)) return false;
    wchar_t path[32768];
    DWORD size=ARRAYSIZE(path);
    if(!QueryFullProcessImageNameW(handle,0,path,&size)) return false;
    return equal(wstring(path,size),exe) ||
           (!canonicalExe.empty() && equal(canonical(wstring(path,size)),canonicalExe));
}
struct QuitRequest {
    DWORD pid;
    HWND main=nullptr, notice=nullptr;
};
BOOL CALLBACK findInstance(HWND hwnd,LPARAM argument) {
    auto& q=*reinterpret_cast<QuitRequest*>(argument);
    DWORD pid=0;
    GetWindowThreadProcessId(hwnd,&pid);
    if(pid!=q.pid) return TRUE;
    wchar_t type[128];
    if(!GetClassNameW(hwnd,type,ARRAYSIZE(type))) return TRUE;
    if(wcscmp(type,windowClass)==0) q.main=hwnd;
    else if(wcscmp(type,release::noticeClass)==0) q.notice=hwnd;
    return !(q.main && q.notice);
}
BOOL CALLBACK closeOwned(HWND hwnd,LPARAM argument) {
    auto& q=*reinterpret_cast<QuitRequest*>(argument);
    DWORD pid=0;
    GetWindowThreadProcessId(hwnd,&pid);
    if(pid==q.pid && hwnd!=q.main && GetWindow(hwnd,GW_OWNER)==q.main)
        PostMessageW(hwnd,WM_CLOSE,0,0);
    return TRUE;
}
bool stop(const wstring& exe,bool& previouslyRunning) {
    DWORD session=0;
    if(!ProcessIdToSessionId(GetCurrentProcessId(),&session)) return false;
    const auto normalized=canonical(exe);
    const auto deadline=GetTickCount64()+12000;
    do {
        Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0));
        if(!snapshot.valid()) return false;
        PROCESSENTRY32W p{};
        p.dwSize=sizeof(p);
        if(!Process32FirstW(snapshot.value,&p)) return false;
        bool found=false;
        do {
            if(_wcsicmp(p.szExeFile,appName)!=0) continue;
            Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,p.th32ProcessID));
            if(!process.valid() || WaitForSingleObject(process.value,0)!=WAIT_TIMEOUT ||
               !exactProcess(process.value,p.th32ProcessID,session,exe,normalized)) continue;
            found=true;
            QuitRequest q{p.th32ProcessID};
            EnumWindows(findInstance,reinterpret_cast<LPARAM>(&q));
            DWORD pid=0;
            if(q.notice && GetWindowThreadProcessId(q.notice,&pid) && pid==q.pid)
                PostMessageW(q.notice,WM_CLOSE,0,0);
            if(q.main && GetWindowThreadProcessId(q.main,&pid) && pid==q.pid) {
                previouslyRunning=true;
                // Older releases dismiss an active selection before honoring
                // WM_CLOSE. This cancels that selection; it doesn't commit a snip.
                PostMessageW(q.main,WM_CANCELMODE,0,0);
                EnumWindows(closeOwned,reinterpret_cast<LPARAM>(&q));
                PostMessageW(q.main,WM_CLOSE,0,0);
            }
            WaitForSingleObject(process.value,220);
        } while(Process32NextW(snapshot.value,&p));
        if(!found) return true;
    } while(GetTickCount64()<deadline);
    return false;
}
bool launch(const wstring& exe,const wstring& root,wstring& cmd) {
    STARTUPINFOW options{};
    options.cb=sizeof(options);
    PROCESS_INFORMATION process{};
    if(!CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,FALSE,0,nullptr,root.c_str(),&options,&process))
        return false;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}
bool fileExists(const wstring& name) {
    const auto attr=GetFileAttributesW(name.c_str());
    return attr!=INVALID_FILE_ATTRIBUTES && !(attr&FILE_ATTRIBUTE_DIRECTORY);
}
int applyUpdate(const wstring& root,const wstring& stage) {
    const auto rootName=canonical(root,true), stageName=canonical(stage,true);
    if(stageName.empty() || !under(rootName,stageName) ||
       !equal(stageName.substr(0,stageName.find_last_of(L'\\')),rootName)) return invalid;
    const auto targetExe=root+L"\\"+appName;
    auto old=fileVersion(targetExe);
    auto next=fileVersion(stage+L"\\"+appName);
    if(!old.valid || !next.valid) return invalid;
    if(old.ms>next.ms || (old.ms==next.ms && old.ls>next.ls)) return newer;
    struct File { wstring live,next,backup; bool existed=false; };
    std::array<File,files.size()> staged;
    for(std::size_t i=0;i<files.size();++i) {
        const auto name=files[i];
        auto& f=staged[i];
        f={root+L"\\"+name,stage+L"\\"+name,stage+L"\\previous-"+name,false};
        if(!fileExists(f.next)) return invalid;
        f.existed=fileExists(f.live);
        if(f.existed && !CopyFileW(f.live.c_str(),f.backup.c_str(),TRUE)) return invalid;
    }
    const release::Version prior{HIWORD(old.ms),LOWORD(old.ms),HIWORD(old.ls),LOWORD(old.ls)};
    const release::Version incoming{HIWORD(next.ms),LOWORD(next.ms),HIWORD(next.ls),LOWORD(next.ls)};
    const auto quoted=L"\""+targetExe+L"\" ";
    const auto priorVersion=release::display(prior);
    auto cmd=quoted+L"--startup";
    auto announced=quoted+std::wstring(release::announce)+priorVersion;
    auto notificationOnly=quoted+std::wstring(release::notifyOnly)+priorVersion;
    const auto version=release::display(incoming);
    bool wasRunning=false;
    // Keep the normal single-instance mutex alive while replacing the files.
    // This blocks a new launch in the same login session without elevation.
    Handle gate(CreateMutexW(nullptr,FALSE,instanceMutex));
    if(!gate.valid()) return busy;
    if(!stop(targetExe,wasRunning)) return busy;
    const auto publish=upgrade::publish(staged.size(),
        [&](std::size_t i) {
            const auto& f=staged[i];
            return MoveFileExW(f.next.c_str(),f.live.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
        },
        [&]{
            HKEY k=nullptr;
            if(RegOpenKeyExW(HKEY_CURRENT_USER,uninstallKey,0,KEY_SET_VALUE|KEY_WOW64_64KEY,&k)!=ERROR_SUCCESS)
                return false;
            const auto result=RegSetValueExW(k,L"DisplayVersion",0,REG_SZ,
                reinterpret_cast<const BYTE*>(version.c_str()),DWORD((version.size()+1)*sizeof(wchar_t)));
            RegCloseKey(k);
            return result==ERROR_SUCCESS;
        },
        [&](std::size_t i) {
            const auto& f=staged[i];
            if(!f.existed) return DeleteFileW(f.live.c_str())!=FALSE;
            // Keep the original backup if the rollback itself is blocked.
            return MoveFileExW(f.backup.c_str(),f.live.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
        });
    CloseHandle(gate.value); gate.value=nullptr;
    if(publish==upgrade::Publish::rollbackFailed) return rollbackFailed;
    bool started=true;
    switch(release::afterUpgrade(publish,wasRunning,prior,incoming)) {
    case release::LaunchMode::restart: started=launch(targetExe,root,cmd); break;
    case release::LaunchMode::restartAndNotify: started=launch(targetExe,root,announced); break;
    case release::LaunchMode::notify:
        // Notification delivery is best effort; never invalidate the update
        // or launch the full app just because the shell may not display it.
        launch(targetExe,root,notificationOnly);
        break;
    case release::LaunchMode::none: break;
    }
    if(publish==upgrade::Publish::rolledBack) return rolledBack;
    return started?good:restartFailed;
}
} // namespace

int wmain(int argc,wchar_t** argv) {
    try {
        if(argc!=3 && argc!=4) return invalid;
        auto root=fullPath(argv[2]);
        if(!matchingInstall(root)) return invalid;
        if(argc==3 && wcscmp(argv[1],L"check")==0) return good;
        if(argc==4 && wcscmp(argv[1],L"apply")==0) {
            auto stage=fullPath(argv[3]);
            if(!stage.empty()) return applyUpdate(root,stage);
        }
    } catch(...) {}
    return invalid;
}

