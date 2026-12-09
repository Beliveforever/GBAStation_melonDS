#ifdef WOPLAY_MODULE
#include "native_game.h"
#endif
#include <algorithm>
#include <cstdarg>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <string>
#include <sys/stat.h>

#include <nlohmann/json.hpp>
#include <switch.h>

#include "nds_stub/NdsDekoRuntime.hpp"
#include "nds_stub/StubLog.hpp"

namespace beiklive::nds_stub {

namespace {

constexpr const char* kStubLogPaths[] = {
#ifdef GBAS_CORE11
    "sdmc:/GBAStation/log/NdsCore11.log",
    "/GBAStation/log/NdsCore11.log",
#else
    "sdmc:/GBAStation/log/NdsDekoStub.log",
    "/GBAStation/log/NdsDekoStub.log",
#endif
};

std::mutex g_stubLogMutex;
std::uint64_t g_stubLogSequence = 0;

FILE* openStubLog(const char* mode)
{
    mkdir("sdmc:/GBAStation", 0777);
    mkdir("sdmc:/GBAStation/log", 0777);
    mkdir("/GBAStation", 0777);
    mkdir("/GBAStation/log", 0777);
    for (const char* path : kStubLogPaths)
    {
        if (FILE* fp = std::fopen(path, mode))
            return fp;
    }
    return nullptr;
}

} // namespace

void initializeStubLog()
{
#ifdef WOPLAY_MODULE
    return;
#endif
    std::lock_guard<std::mutex> lock(g_stubLogMutex);
    g_stubLogSequence = 0;
    if (FILE* fp = openStubLog("wb"))
    {
        std::fputs("000000 GBAStationNDSStub: log session begin\n", fp);
        std::fflush(fp);
        std::fclose(fp);
    }
}

void appendStubLog(const char* format, ...)
{
    if (!format)
        return;

    char line[1024] = {};
    va_list args;
    va_start(args, format);
    std::vsnprintf(line, sizeof(line), format, args);
    va_end(args);
#ifdef WOPLAY_MODULE
    woplay_core_log(2,"melonds",line);return;
#endif

    std::lock_guard<std::mutex> lock(g_stubLogMutex);
    if (FILE* fp = openStubLog("ab"))
    {
        std::fprintf(fp, "%06llu %s\n",
                     static_cast<unsigned long long>(++g_stubLogSequence),
                     line);
        std::fflush(fp);
        std::fclose(fp);
    }
}

} // namespace beiklive::nds_stub

extern "C" void GBAStationNDSStubLogLine(const char* line)
{
    beiklive::nds_stub::appendStubLog("%s", line ? line : "(null)");
}

namespace {

bool endsWithNoCase(const std::string& value, const char* suffix)
{
    const size_t suffixLen = std::strlen(suffix);
    if (value.size() < suffixLen)
        return false;

    const size_t offset = value.size() - suffixLen;
    for (size_t i = 0; i < suffixLen; ++i)
    {
        const char a = value[offset + i];
        const char b = suffix[i];
        if (std::tolower(static_cast<unsigned char>(a)) !=
            std::tolower(static_cast<unsigned char>(b)))
            return false;
    }
    return true;
}

std::string normalizePathForCompare(std::string path)
{
    for (char& c : path)
    {
        if (c == '\\')
            c = '/';
    }

    if (path.rfind("sdmc:", 0) == 0)
        path.erase(0, 5);

    while (path.size() > 1 && path[0] == '/' && path[1] == '/')
        path.erase(0, 1);

    return path;
}

bool fileExists(const std::string& path)
{
    FILE* fp = std::fopen(path.c_str(), "rb");
    if (!fp)
        return false;
    std::fclose(fp);
    return true;
}

std::string jsonString(const nlohmann::json& item, const char* key)
{
    if (!item.contains(key) || !item.at(key).is_string())
        return {};
    return item.at(key).get<std::string>();
}

float jsonFloat(const nlohmann::json& item, const char* key, float fallback)
{
    if (!item.contains(key) || !item.at(key).is_number())
        return fallback;
    return item.at(key).get<float>();
}

int jsonInt(const nlohmann::json& item, const char* key, int fallback)
{
    if (!item.contains(key) || !item.at(key).is_number_integer())
        return fallback;
    return item.at(key).get<int>();
}

bool jsonBool(const nlohmann::json& item, const char* key, bool fallback)
{
    if (!item.contains(key) || !item.at(key).is_boolean())
        return fallback;
    return item.at(key).get<bool>();
}

std::optional<nlohmann::json> loadNdsGameDbRecord(const std::string& romPath)
{
    const std::string normalizedRom = normalizePathForCompare(romPath);
    constexpr const char* paths[] = {
        "sdmc:/GBAStation/data/GameData_NDS.json",
        "/GBAStation/data/GameData_NDS.json",
    };

    for (const char* dbPath : paths)
    {
        beiklive::nds_stub::appendStubLog("GBAStationNDSStub: Deko try GameDB path=%s", dbPath);
        if (!fileExists(dbPath))
            continue;

        try
        {
            std::ifstream file(dbPath);
            nlohmann::json data;
            file >> data;
            if (!data.is_array())
                continue;

            for (const auto& item : data)
            {
                const std::string itemPath = normalizePathForCompare(jsonString(item, "path"));
                if (itemPath == normalizedRom)
                {
                    beiklive::nds_stub::appendStubLog("GBAStationNDSStub: Deko GameDB match path=%s", itemPath.c_str());
                    return item;
                }
            }
        }
        catch (const std::exception& e)
        {
            beiklive::nds_stub::appendStubLog("GBAStationNDSStub: Deko GameDB exception %s", e.what());
        }
    }

    return std::nullopt;
}

std::string titleFromPath(const std::string& romPath)
{
    std::string title = std::filesystem::path(romPath).stem().string();
    return title.empty() ? "NDS Game" : title;
}

} // namespace

#ifdef WOPLAY_MODULE
#include "native_game.h"
#endif
int main(int argc, char* argv[])
{
#ifdef WOPLAY_MODULE
    if (!wo_open_game("melonds")) return 1;
#endif
    beiklive::nds_stub::initializeStubLog();
    beiklive::nds_stub::appendStubLog("GBAStationNDSStub: main entered");
#ifdef GBAS_CORE11
    const auto appletType=appletGetAppletType();
    if(appletType!=AppletType_Application && appletType!=AppletType_SystemApplication) {
        beiklive::nds_stub::appendStubLog("Core11 requires full application memory, applet type=%d", int(appletType));
        consoleInit(nullptr);
        printf("GBAStation NDS 1.1 needs application mode.\nHold R while launching a game to open hbmenu.\nPress + to exit.\n");
        padConfigureInput(1,HidNpadStyleSet_NpadStandard);
        PadState pad; padInitializeDefault(&pad);
        while(appletMainLoop()) {
            padUpdate(&pad);
            if(padGetButtonsDown(&pad)&HidNpadButton_Plus) break;
            consoleUpdate(nullptr);
        }
        consoleExit(nullptr);
        return 1;
    }
#endif
    beiklive::nds_stub::appendStubLog("GBAStationNDSStub: svcSetThreadCoreMask begin");
#ifdef GBAS_CORE11
    // The donor native 3D worker owns core 1. Keep emulation on core 0.
    const Result affinityResult=svcSetThreadCoreMask(CUR_THREAD_HANDLE, 0, 1ULL << 0);
    beiklive::nds_stub::appendStubLog("Core11: emulation core=0 affinity result=0x%X",affinityResult);
#else
    svcSetThreadCoreMask(CUR_THREAD_HANDLE, 1, 1ULL << 1);
#endif
    beiklive::nds_stub::appendStubLog("GBAStationNDSStub: svcSetThreadCoreMask ok");
    beiklive::nds_stub::appendStubLog("GBAStationNDSStub: Deko-only start argc=%d", argc);
    for (int i = 0; i < argc; ++i)
        beiklive::nds_stub::appendStubLog("GBAStationNDSStub: argv[%d]=%s", i, argv[i] ? argv[i] : "(null)");

#ifdef WOPLAY_MODULE
    beiklive::nds_stub::DekoRunOptions native;
    native.romPath = wo_rom();
    native.title = wo_title();
    native.savePath = wo_save_dir();
    native.returnNroPath = wo_return_program();
    native.screenLayout = wo_option("ndsScreenLayout","priority_top");
    native.screenOrientation = wo_option("ndsScreenOrientation","0");
    native.screenGap = std::atoi(wo_option("ndsScreenGap","0"));
    native.integerScale = std::atoi(wo_option("ndsIntegerScale","1")) != 0;
    native.customLayout.topOpacity = std::atoi(wo_option("ndsTopOpacity","100"));
    native.customLayout.bottomOpacity = std::atoi(wo_option("ndsBottomOpacity","100"));
    native.customLayout.topScale = std::atof(wo_option("ndsTopScale","1"));
    native.customLayout.topAspect = std::atof(wo_option("ndsTopAspect","1"));
    native.customLayout.topOffsetX = std::atof(wo_option("ndsTopOffsetX","0"));
    native.customLayout.topOffsetY = std::atof(wo_option("ndsTopOffsetY","0"));
    native.customLayout.bottomScale = std::atof(wo_option("ndsBottomScale","1"));
    native.customLayout.bottomAspect = std::atof(wo_option("ndsBottomAspect","1"));
    native.customLayout.bottomOffsetX = std::atof(wo_option("ndsBottomOffsetX","0"));
    native.customLayout.bottomOffsetY = std::atof(wo_option("ndsBottomOffsetY","0"));
    native.overlayEnabled = std::string(wo_option("overlayEnabled","false")) == "true";
    native.shaderEnabled = std::atoi(wo_option("display.shader.enabled","0")) != 0;
    native.ndsShaderType = wo_option("display.shader.ndsType","RetroArch_dot");
    native.overlayPath = wo_option("overlayPath","");
    const int result = beiklive::nds_stub::RunDekoRuntime(native);
    wo_finish(result ? "melonDS could not start the game. Check the ROM and BIOS settings." : nullptr);
    return result;
#endif
    const char* romPath = "";
    const char* returnNro = "";
    bool exitToHome = false;

    for (int i = 1; i < argc; ++i)
    {
        if (!argv[i])
            continue;

        if (std::strcmp(argv[i], "--return") == 0 && i + 1 < argc)
        {
            returnNro = argv[i + 1];
            ++i;
            continue;
        }

        if (std::strcmp(argv[i], "--exit-to-home") == 0)
        {
            exitToHome = true;
            continue;
        }

        if (!romPath[0] && !endsWithNoCase(argv[i], ".nro"))
        {
            romPath = argv[i];
            continue;
        }
    }

#ifdef GBAS_CORE11
    // When launched from hbmenu, the case under investigation uses the paths
    // observed in the runtime log. GBAStation can still pass any ROM normally.
    const bool blackShortcut=!romPath[0];
#endif
    beiklive::nds_stub::DekoRunOptions options;
    options.romPath = romPath ? romPath : "";
#ifdef GBAS_CORE11
    if(options.romPath.empty()) {
        options.romPath="sdmc:/roms/nds/black.nds";
        exitToHome=true;
    }
#endif
    options.returnNroPath = returnNro && returnNro[0] ? returnNro : "sdmc:/switch/GBAStation.nro";
    options.returnToNroOnExit = !exitToHome;
    options.title = titleFromPath(options.romPath);
    beiklive::nds_stub::appendStubLog(
        "GBAStationNDSStub: exit target=%s returnNro=%s",
        options.returnToNroOnExit ? "nro" : "home",
        options.returnNroPath.c_str());

    if (!options.romPath.empty())
    {
        std::optional<nlohmann::json> record = loadNdsGameDbRecord(options.romPath);
        if (record.has_value())
        {
            options.title = jsonString(*record, "title");
            options.savePath = jsonString(*record, "savePath");
            options.screenLayout = jsonString(*record, "ndsScreenLayout");
            options.screenOrientation = jsonString(*record, "ndsScreenOrientation");
            options.integerScale = jsonBool(*record, "ndsIntegerScale", true);
            options.screenGap = std::clamp(jsonInt(*record, "ndsScreenGap", 0), -256, 256);
            options.overlayEnabled = jsonBool(*record, "overlayEnabled", false);
            options.overlayPath = jsonString(*record, "overlayPath");
            options.shaderEnabled = jsonBool(*record, "shaderEnabled", false);
            options.ndsShaderType = jsonString(*record, "NdsShaderType");
            if (options.ndsShaderType.empty())
                options.ndsShaderType = jsonString(*record, "shaderParaPath");
            options.customLayout.topScale = jsonFloat(*record, "ndsTopScale", 1.0f);
            options.customLayout.topOffsetX = jsonFloat(*record, "ndsTopOffsetX", 0.0f);
            options.customLayout.topOffsetY = jsonFloat(*record, "ndsTopOffsetY", 0.0f);
            options.customLayout.bottomScale = jsonFloat(*record, "ndsBottomScale", 1.0f);
            options.customLayout.bottomOffsetX = jsonFloat(*record, "ndsBottomOffsetX", 0.0f);
            options.customLayout.bottomOffsetY = jsonFloat(*record, "ndsBottomOffsetY", 0.0f);
            if (options.title.empty())
                options.title = titleFromPath(options.romPath);
            if (options.screenLayout.empty())
                options.screenLayout = "priority_top";
            if (options.screenOrientation.empty())
                options.screenOrientation = "0";
            if (options.ndsShaderType.empty())
                options.ndsShaderType = "RetroArch_dot";
            beiklive::nds_stub::appendStubLog("GBAStationNDSStub: Deko gameDb.found=1 title=%s savePath=%s layout=%s orientation=%s integer=%d gap=%d overlay=%d overlayPath=%s shader=%d shaderType=%s customTop=%.2f/%.1f/%.1f customBottom=%.2f/%.1f/%.1f",
                                             options.title.c_str(),
                                             options.savePath.c_str(),
                                             options.screenLayout.c_str(),
                                             options.screenOrientation.c_str(),
                                             options.integerScale ? 1 : 0,
                                             options.screenGap,
                                             options.overlayEnabled ? 1 : 0,
                                             options.overlayPath.c_str(),
                                             options.shaderEnabled ? 1 : 0,
                                             options.ndsShaderType.c_str(),
                                             options.customLayout.topScale,
                                             options.customLayout.topOffsetX,
                                             options.customLayout.topOffsetY,
                                             options.customLayout.bottomScale,
                                             options.customLayout.bottomOffsetX,
                                             options.customLayout.bottomOffsetY);
        }
        else
        {
            beiklive::nds_stub::appendStubLog("GBAStationNDSStub: Deko gameDb.found=0");
        }
    }

#ifdef GBAS_CORE11
    if(blackShortcut && options.savePath.empty()) options.savePath="sdmc:/GBAStation/saves/NDS/black";
#endif
    return beiklive::nds_stub::RunDekoRuntime(options);
}
