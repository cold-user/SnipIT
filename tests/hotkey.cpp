#include "../src/hotkey.hpp"
#include <cassert>
#include <iostream>
#include <vector>

int main() {
    using namespace shortcut;
    constexpr auto defaultKey=fromRegistry();
    static_assert(defaultKey.code=='Z' && defaultKey.mods==(ctrl|shift));
    assert(defaultKey.label()==L"Ctrl+Shift+Z");
    auto configured=fromRegistry(0x7307); // Ctrl+Alt+Shift+F4
    assert(configured.label()==L"Ctrl+Alt+Shift+F4");
    assert(configured.matches(0x73,ctrl|alt|shift));
    assert(configured.matches(0x73,ctrl|alt|shift|0x4000)); // MOD_NOREPEAT
    assert(!configured.matches('Z',ctrl|shift));
    assert(!configured.matches(0x73,ctrl|alt|shift|win));
    assert(!configured.matches(0x73,ctrl|shift));
    assert(!configured.matches(0x74,ctrl|alt|shift));
    for(auto invalid:{0u,0x5a00u,0x5a01u,0x5a02u,0x5a04u,0x5a08u,0x5a86u,
                      0x7b06u,0x1b06u,0x015a06u,0xffffffffu})
        assert(fromRegistry(invalid).label()==L"Ctrl+Shift+Z");
    for(unsigned m:{3u,5u,6u,7u}) {
        for(unsigned k='A';k<='Z';++k)
            assert(fromRegistry((k<<8)|m).matches(k,m));
        for(unsigned k='0';k<='9';++k)
            assert(fromRegistry((k<<8)|m).matches(k,m));
        for(unsigned k=0x70;k<=0x7a;++k)
            assert(fromRegistry((k<<8)|m).matches(k,m));
    }
    assert(fromRegistry(0x3905).label()==L"Alt+Shift+9");
    assert(fromRegistry(0x7a03).label()==L"Ctrl+Alt+F11");
    Binding current{defaultKey,1};
    std::uint32_t persisted=defaultValue;
    std::vector<unsigned> events;
    bool conflict=false, diskFailure=false;
    auto acquire=[&](unsigned slot,Key key) {
        assert(key.valid());
        events.push_back(slot);
        return !conflict;
    };
    auto store=[&](std::uint32_t v) {
        events.push_back(3);
        if(diskFailure) return false;
        persisted=v;
        return true;
    };
    auto release=[&](unsigned slot){ events.push_back(10+slot); };
    assert(replace(current,defaultKey,acquire,store,release)==Change::ok);
    assert(events.empty());
    assert(replace(current,Key{0x7b,6},acquire,store,release)==Change::invalid);
    assert(events.empty());
    conflict=true;
    assert(replace(current,configured,acquire,store,release)==Change::unavailable);
    assert((events==std::vector<unsigned>{2}));
    assert(current.id==1 && current.key.packed()==defaultValue && persisted==defaultValue);
    conflict=false;
    diskFailure=true;
    events.clear();
    assert(replace(current,configured,acquire,store,release)==Change::settingsFailure);
    assert((events==std::vector<unsigned>{2,3,12}));
    assert(current.id==1 && current.key.packed()==defaultValue && persisted==defaultValue);
    diskFailure=false;
    events.clear();
    assert(replace(current,configured,acquire,store,release)==Change::ok);
    assert((events==std::vector<unsigned>{2,3,11}));
    assert(current.id==2 && current.key.packed()==configured.packed() && persisted==configured.packed());
    events.clear();
    assert(replace(current,defaultKey,acquire,store,release)==Change::ok);
    assert((events==std::vector<unsigned>{1,3,12}));
    Binding inactive;
    events.clear();
    assert(replace(inactive,defaultKey,acquire,store,release)==Change::ok);
    assert((events==std::vector<unsigned>{1,3}));
    std::cout << "Hotkey tests passed.\n";
}

