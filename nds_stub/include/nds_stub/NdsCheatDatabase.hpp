#pragma once

#include <string>
#include <vector>

#include "nds_stub/NdsMenuLayer.hpp"

namespace beiklive::nds_stub {

struct NdsCheatLoadResult {
    std::vector<NdsCheatItem> items;
    std::string sourcePath;
    std::string gameName;
    int skippedInvalidCodes = 0;
    bool databaseFound = false;
    bool gameMatched = false;
    bool checksumMatched = false;
    int versionCount = 0;
};

#ifdef WOPLAY_MODULE
void LoadLocalCheats(std::vector<NdsCheatItem>& items);
bool SaveLocalCheats(const std::vector<NdsCheatItem>& items);
bool AddLocalCheat(std::vector<NdsCheatItem>& items,const std::string& name,const std::string& code);
#endif
NdsCheatLoadResult LoadUsrCheatDatForRom(const std::string& romPath);

} // namespace beiklive::nds_stub
