#pragma once
#include "configuration.h"
#include <string>
namespace REMOTE_CONFIG {
    std::string process(const std::string&);
    std::string confirm();
    inline bool linkStaged() { return false; }
    inline void applyStagedLink(LoraModule&) {}
    inline void restoreRunningLink(const LoraModule&) {}
    inline bool beforeCommit() { return true; }
    void commitFailed();
}
