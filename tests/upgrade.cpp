#include "../src/release.hpp"
#include <array>
#include <cassert>
#include <iostream>
#include <vector>

using upgrade::Publish;
int main() {
    // Fault-inject every atomic replacement, and the final version-record
    // write. All prior replacements must roll back in reverse order.
    constexpr std::size_t count=4;
    for(std::size_t fail=0;fail<=count+1;++fail) {
        std::array<int,count> files{1,1,1,1};
        int version=1;
        std::vector<std::size_t> rollbackOrder;
        const auto result=upgrade::publish(count,
            [&](std::size_t i) {
                if(i==fail) return false;
                files[i]=2;
                return true;
            },
            [&]{
                if(fail==count) return false;
                version=2;
                return true;
            },
            [&](std::size_t i){ files[i]=1; rollbackOrder.push_back(i); return true; });
        if(fail<=count) {
            assert(result==Publish::rolledBack && version==1);
            for(auto f:files) assert(f==1);
            assert(rollbackOrder.size()==fail);
            for(std::size_t i=0;i<rollbackOrder.size();++i)
                assert(rollbackOrder[i]==fail-1-i);
        } else {
            assert(result==Publish::ok && version==2 && rollbackOrder.empty());
            for(auto f:files) assert(f==2);
        }
    }
    // A restore blocked by the OS must not stop restoring other files and
    // must signal the caller to retain the remaining backup files.
    std::vector<std::size_t> ordered;
    assert(upgrade::publish(count,[](std::size_t){return true;},[]{return false;},
        [&](std::size_t i){ordered.push_back(i);return i!=2;})==Publish::rollbackFailed);
    assert((ordered==std::vector<std::size_t>{3,2,1,0}));
    using release::LaunchMode;
    using release::Version;
    constexpr Version old{1,9,0,0};
    constexpr Version current{1,9,1,0};
    static_assert(release::current.ordinal()==current.ordinal());
    static_assert(release::afterUpgrade(Publish::ok,true,old,current)==LaunchMode::restartAndNotify);
    static_assert(release::afterUpgrade(Publish::ok,false,old,current)==LaunchMode::notify);
    static_assert(release::afterUpgrade(Publish::ok,true,current,current)==LaunchMode::restart);
    static_assert(release::afterUpgrade(Publish::ok,false,current,current)==LaunchMode::none);
    static_assert(release::afterUpgrade(Publish::rolledBack,true,old,current)==LaunchMode::restart);
    static_assert(release::afterUpgrade(Publish::rolledBack,false,old,current)==LaunchMode::none);
    static_assert(release::afterUpgrade(Publish::rollbackFailed,true,old,current)==LaunchMode::none);
    static_assert(release::afterUpgrade(Publish::rollbackFailed,false,old,current)==LaunchMode::none);
    constexpr auto quiet=release::noticeRequest(L"--notify-updated-from=1.8.0");
    static_assert(quiet.valid && quiet.notificationOnly);
    constexpr auto normal=release::noticeRequest(L"--updated-from=1.9.0");
    static_assert(normal.valid && !normal.notificationOnly);
    static_assert(!release::noticeRequest(L"").valid);
    static_assert(!release::noticeRequest(L"--startup").valid);
    static_assert(!release::noticeRequest(L"--updated-from=1.9.1").valid);
    static_assert(!release::noticeRequest(L"--updated-from=1.9.2").valid);
    static_assert(!release::noticeRequest(L"--updated-from=1.900000.0").valid);
    static_assert(!release::noticeRequest(L"--updated-from=1.9.0 --startup").valid);
    assert(release::display(quiet.prior)==L"1.8.0");
    assert(std::wstring_view(release::whatsNew(quiet.prior)).find(L"without making you quit")!=std::wstring_view::npos);
    assert(std::wstring_view(release::whatsNew(normal.prior)).find(L"without making you quit")==std::wstring_view::npos);
    std::cout << "Upgrade commit, rollback and notification routing tests passed.\n";
}
