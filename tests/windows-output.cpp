#include "../src/output.hpp"
#include <cassert>
#include <cwchar>
#include <iostream>

int main() {
    assert(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)));
    wchar_t temp[MAX_PATH]{}, directory[MAX_PATH]{};
    const auto len=GetTempPathW(MAX_PATH,temp);
    assert(len && len<MAX_PATH);
    assert(GetTempFileNameW(temp,L"SNI",0,directory));
    assert(DeleteFileW(directory) && CreateDirectoryW(directory,nullptr));
    snip::Bitmap sample{2,2,std::unique_ptr<std::uint32_t[]>(new std::uint32_t[4]{
        0xff112233,0u,0xff445566,0xff778899})};
    const auto png=output::encode(sample);
    const BYTE magic[]={137,'P','N','G',13,10,26,10};
    assert(png.size()>sizeof(magic) && memcmp(png.data(),magic,sizeof(magic))==0);
    assert(output::writableFolder(directory));
    assert(output::save(directory,{})==output::SaveResult::png);
    assert(output::save(directory,png)==output::SaveResult::ok);
    assert(output::save(directory,png)==output::SaveResult::ok);
    const auto base=std::wstring(directory)+L"\\";
    WIN32_FIND_DATAW entry;
    auto find=FindFirstFileW((base+L"*").c_str(),&entry);
    assert(find!=INVALID_HANDLE_VALUE);
    std::vector<std::wstring> found;
    do {
        if(wcscmp(entry.cFileName,L".")==0 || wcscmp(entry.cFileName,L"..")==0) continue;
        auto name=std::wstring(entry.cFileName);
        assert(!(entry.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY));
        assert(name.size()>4 && name.substr(name.size()-4)==L".png");
        auto path=base+name;
        auto h=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL,nullptr);
        assert(h!=INVALID_HANDLE_VALUE);
        output::Bytes copy(png.size()+1);
        DWORD read=0;
        assert(ReadFile(h,copy.data(),DWORD(copy.size()),&read,nullptr));
        assert(CloseHandle(h) && read==png.size());
        copy.resize(read);
        assert(copy==png);
        found.push_back(std::move(path));
    } while(FindNextFileW(find,&entry));
    assert(FindClose(find));
    assert(found.size()==2);
    assert(!output::writableFolder(found.front()));
    assert(output::save(found.front(),png)==output::SaveResult::folder);
    for(const auto& path:found) assert(DeleteFileW(path.c_str()));
    assert(RemoveDirectoryW(directory));
    CoUninitialize();
    std::cout << "Windows PNG and file output passed.\n";
}
