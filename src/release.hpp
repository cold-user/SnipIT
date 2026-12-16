#pragma once
#include "upgrade_tx.hpp"
#include <cstdint>
#include <string>
#include <string_view>

namespace release {
struct Version {
    std::uint16_t major=0,minor=0,patch=0,build=0;
    constexpr std::uint64_t ordinal() const {
        return (std::uint64_t(major)<<48)|(std::uint64_t(minor)<<32)|
               (std::uint64_t(patch)<<16)|build;
    }
};
constexpr Version current{1,9,1,0};
constexpr Version inPlaceUpdates{1,9,0,0};
constexpr wchar_t noticeClass[]=L"SnipIT.UpdateNotice.v1";
constexpr std::wstring_view announce=L"--updated-from=";
constexpr std::wstring_view notifyOnly=L"--notify-updated-from=";

inline std::wstring display(Version ver) {
    auto number=std::to_wstring(ver.major)+L"."+std::to_wstring(ver.minor)+L"."+std::to_wstring(ver.patch);
    if(ver.build) number+=L"."+std::to_wstring(ver.build);
    return number;
}
constexpr bool parse(std::wstring_view s,Version& ver) {
    unsigned parts[4]{};
    unsigned index=0, digits=0;
    for(const auto ch:s) {
        if(ch==L'.') {
            if(!digits || index>=3) return false;
            ++index;
            digits=0;
        } else {
            if(ch<L'0' || ch>L'9' || digits>=5) return false;
            parts[index]=parts[index]*10+unsigned(ch-L'0');
            if(parts[index]>65535) return false;
            ++digits;
        }
    }
    if(!digits || index<2 || !parts[0]) return false;
    ver={std::uint16_t(parts[0]),std::uint16_t(parts[1]),std::uint16_t(parts[2]),std::uint16_t(parts[3])};
    return true;
}

enum class LaunchMode { none, restart, restartAndNotify, notify };
constexpr LaunchMode afterUpgrade(upgrade::Publish state,bool wasRunning,Version old,Version next) {
    if(state==upgrade::Publish::rollbackFailed) return LaunchMode::none;
    const bool notify=state==upgrade::Publish::ok && old.ordinal()<next.ordinal();
    return wasRunning?(notify?LaunchMode::restartAndNotify:LaunchMode::restart):
                      (notify?LaunchMode::notify:LaunchMode::none);
}
struct Request {
    Version prior;
    bool notificationOnly=false, valid=false;
};
constexpr Request noticeRequest(std::wstring_view arguments) {
    Request request;
    if(arguments.substr(0,announce.size())==announce) arguments.remove_prefix(announce.size());
    else if(arguments.substr(0,notifyOnly.size())==notifyOnly) {
        request.notificationOnly=true;
        arguments.remove_prefix(notifyOnly.size());
    } else return {};
    if(!parse(arguments,request.prior) || request.prior.ordinal()>=current.ordinal()) return {};
    request.valid=true;
    return request;
}
// Keep this release's short user-facing notes here. Include the one-click
// upgrader only for people jumping from an earlier release.
inline const wchar_t* whatsNew(Version prior) {
    if(prior.ordinal()<inPlaceUpdates.ordinal())
        return L"Setup can now update SnipIT without making you quit first. Updates also show what's new.";
    return L"What's new: SnipIT now shows a short notification after a successful update.";
}
} // namespace release

