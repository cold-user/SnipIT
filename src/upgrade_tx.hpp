#pragma once
#include <cstddef>

namespace upgrade {
enum class Publish { ok, rolledBack, rollbackFailed };

// The old files have already been backed up. Each successful install is an
// atomic single-file replacement. On an error restore the committed subset
// in reverse order, including when updating the version record fails.
template<class Install,class Record,class Undo>
Publish publish(std::size_t count,Install install,Record record,Undo undo) {
    std::size_t done=0;
    for(;done<count;++done)
        if(!install(done)) break;
    if(done==count && record()) return Publish::ok;
    bool restored=true;
    while(done!=0) if(!undo(--done)) restored=false;
    return restored?Publish::rolledBack:Publish::rollbackFailed;
}
} // namespace upgrade

