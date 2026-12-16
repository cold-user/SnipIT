#pragma once
#include <cstdint>
#include <string>

namespace shortcut {
// Win32 MOD_*/VK_* values. Share packed DWORD layout with installer.nsi:
// (virtual-key << 8) | modifiers, no upper-word flags.
constexpr unsigned alt=1, ctrl=2, shift=4, win=8;
constexpr std::uint32_t defaultValue=0x5a06;
struct Key {
    unsigned code, mods;
    constexpr bool valid() const {
        const bool modifier=mods==(ctrl|shift) || mods==(ctrl|alt) ||
                            mods==(alt|shift) || mods==(ctrl|alt|shift);
        return modifier && ((code>='A' && code<='Z') || (code>='0' && code<='9') ||
                            (code>=0x70 && code<=0x7a)); // F1–F11; Windows reserves F12.
    }
    constexpr bool matches(unsigned messageCode, unsigned messageMods) const {
        return code==messageCode && mods==(messageMods&(alt|ctrl|shift|win));
    }
    constexpr std::uint32_t packed() const { return (code<<8)|mods; }
    std::wstring modifierLabel() const {
        std::wstring text;
        if(mods&ctrl) text+=L"Ctrl+";
        if(mods&alt) text+=L"Alt+";
        if(mods&shift) text+=L"Shift+";
        if(!text.empty()) text.pop_back();
        return text;
    }
    std::wstring keyLabel() const {
        if(code>=0x70 && code<=0x7a) return L"F"+std::to_wstring(code-0x70+1);
        return std::wstring(1,wchar_t(code));
    }
    std::wstring label() const { return modifierLabel()+L"+"+keyLabel(); }
};
constexpr Key fromRegistry(std::uint32_t value=defaultValue) {
    // Don't silently strip unsupported high bits or modifiers.
    const Key key{value>>8,value&0xff};
    return key.valid()?key:Key{defaultValue>>8,defaultValue&0xff};
}
struct Binding {
    Key key=fromRegistry();
    unsigned id=0;
};
enum class Change { ok, invalid, unavailable, settingsFailure };
template<class Acquire,class Store,class Release>
Change replace(Binding& current,Key desired,Acquire acquire,Store store,Release release) {
    if(!desired.valid()) return Change::invalid;
    if(current.id && current.key.packed()==desired.packed()) return Change::ok;
    // Register the new shortcut first, in a different slot. A conflict or
    // failed preference write must not unregister a working shortcut.
    const auto candidate=current.id==1?2u:1u;
    if(!acquire(candidate,desired)) return Change::unavailable;
    if(!store(desired.packed())) {
        release(candidate);
        return Change::settingsFailure;
    }
    if(current.id) release(current.id);
    current={desired,candidate};
    return Change::ok;
}
} // namespace shortcut

