#include "globals.h"

static MODULEENTRY32 getModule(const char* moduleName, DWORD processId) {
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, processId);
    MODULEENTRY32 moduleEntry{};
    if (snapshot != INVALID_HANDLE_VALUE) {
        moduleEntry.dwSize = sizeof(moduleEntry);
        if (Module32First(snapshot, &moduleEntry)) {
            do {
                if (!_stricmp(moduleEntry.szModule, moduleName)) {
                    CloseHandle(snapshot);
                    return moduleEntry;
                }
            } while (Module32Next(snapshot, &moduleEntry));
        }
        CloseHandle(snapshot);
    }
    return {};
}

static string getModulePathByName(DWORD processId, const string& moduleName) {
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, processId);
    if (snapshot == INVALID_HANDLE_VALUE) return "";

    MODULEENTRY32 moduleEntry{};
    moduleEntry.dwSize = sizeof(MODULEENTRY32);

    if (Module32First(snapshot, &moduleEntry)) {
        do {
            if (_stricmp(moduleEntry.szModule, moduleName.c_str()) == 0) {
                string path(moduleEntry.szExePath);
                CloseHandle(snapshot);
                return path;
            }
        } while (Module32Next(snapshot, &moduleEntry));
    }

    CloseHandle(snapshot);
    return "";
}

static DWORD findRobloxProcessId() {
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return 0;

    PROCESSENTRY32 entry{};
    entry.dwSize = sizeof(PROCESSENTRY32);
    DWORD best = 0;
    DWORD bestTime = 0;

    if (Process32First(snapshot, &entry)) {
        do {
            if (_stricmp(entry.szExeFile, "RobloxPlayerBeta.exe") != 0) continue;
            const DWORD pid = entry.th32ProcessID;
            if (!pid || pid == GetCurrentProcessId()) continue;
            const HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (proc) {
                FILETIME create{}, exitTime{}, kernel{}, user{};
                DWORD created = 0;
                if (GetProcessTimes(proc, &create, &exitTime, &kernel, &user)) {
                    if (created > bestTime) {
                        bestTime = created;
                        best = pid;
                    }
                }
                CloseHandle(proc);
            }
            if (!best) best = pid;
        } while (Process32Next(snapshot, &entry));
    }

    CloseHandle(snapshot);
    return best;
}

static bool init() {
    Logger::Log(Logger::Level::Info, "Initializing...");

    DWORD processId = 0;
    const HWND hwnd = FindWindowA(nullptr, "Roblox");
    if (hwnd) {
        GetWindowThreadProcessId(hwnd, &processId);
    }
    if (!processId) {
        processId = findRobloxProcessId();
    }
    if (!processId) {
        Logger::Log(Logger::Level::Error, "RobloxPlayerBeta.exe is not running. Open Roblox and join the test place first.");
        return false;
    }

    Logger::Log(Logger::Level::Info, "Roblox process id: " + to_string(processId));

    const auto module = getModule("RobloxPlayerBeta.exe", processId);
    Globals::baseAddress = reinterpret_cast<uintptr_t>(module.modBaseAddr);
    if (!Globals::baseAddress) {
        Logger::Log(Logger::Level::Error, "Could not find RobloxPlayerBeta.exe module in process " + to_string(processId) + ".");
        return false;
    }

    Globals::robloxPath = getModulePathByName(processId, "RobloxPlayerBeta.exe");
    if (const size_t pos = Globals::robloxPath.find("version-"); pos == string::npos) {
        Globals::clientVersion = "unknown";
        Logger::Log(Logger::Level::Warning, "Could not parse client version from path: " + Globals::robloxPath);
    }
    else {
        const size_t end = Globals::robloxPath.find_first_of("\\/", pos);
        Globals::clientVersion = Globals::robloxPath.substr(pos, end == string::npos ? string::npos : end - pos);
    }

    Logger::Log(Logger::Level::Info, "Client version: " + Globals::clientVersion);
    Logger::Log(Logger::Level::Info, "Module base: 0x" + [&]() {
        stringstream ss;
        ss << hex << Globals::baseAddress;
        return ss.str();
    }());

    if (!Mem::Initialize(processId)) {
        Logger::Log(Logger::Level::Error, "Failed to open Roblox process " + to_string(processId) + " for memory access.");
        Globals::baseAddress = 0;
        return false;
    }

    if (Globals::UpdateResolution()) {
        Logger::Log(Logger::Level::Info, "Detected Roblox window resolution: " + to_string(Globals::windowWidth) + "x" + to_string(Globals::windowHeight));
    } else {
        Logger::Log(Logger::Level::Warning, "Could not detect Roblox window resolution, using default: " + to_string(Globals::windowWidth) + "x" + to_string(Globals::windowHeight));
    }

    double framerateCap = 0.0;
    const Globals::MaxFpsStatus maxFpsStatus = Globals::UpdateMaxFps(framerateCap);
    if (maxFpsStatus == Globals::MaxFpsStatus::Detected) {
        Logger::Log(Logger::Level::Info, "Detected Roblox max FPS: " + to_string(static_cast<int>(Globals::maxFps)));
    } else if (maxFpsStatus == Globals::MaxFpsStatus::NonPositive) {
        stringstream capStream;
        capStream << framerateCap;
        Logger::Log(Logger::Level::Info, "Roblox FramerateCap is " + capStream.str() + " (uncapped/disabled); keeping fallback FPS target: " + to_string(static_cast<int>(Globals::maxFps)));
    } else {
        Logger::Log(Logger::Level::Warning, "Could not detect Roblox FramerateCap, using default: " + to_string(static_cast<int>(Globals::maxFps)));
    }

    Logger::Log(Logger::Level::Success, "Init success!");
    return true;
}

static void runStage(const char* name, void (*stage)()) {
    Logger::Log(Logger::Level::Info, string("---- Stage: ") + name + " ----");
    try {
        stage();
    }
    catch (const std::exception& e) {
        Logger::Log(Logger::Level::Error, string("Stage ") + name + " threw exception: " + e.what());
    }
    catch (...) {
        Logger::Log(Logger::Level::Error, string("Stage ") + name + " threw unknown exception.");
    }
}

static void dumpAllOffsets() {
    runStage("StaticDump", Dump::StaticDump);

    if (!Mem::IsValid(Globals::dataModel) || Globals::dataModel == 0) {
        Logger::Log(Logger::Level::Error, "Core pointer discovery failed (DataModel unavailable); skipping dependent dump stages.");
    }
    else {
        runStage("General", Dump::General);
        runStage("DataModel", Dump::DataModel);
        runStage("Workspace", Dump::Workspace);
        runStage("Players", Dump::Players);
        runStage("Camera", Dump::Camera);
        runStage("Parts", Dump::Parts);
        runStage("Mouse", Dump::Mouse);
        runStage("UI", Dump::UI);
        runStage("Lighting", Dump::Lighting);
        runStage("Interactables", Dump::Interactables);
        runStage("Animation", Dump::Animation);
        runStage("Scripts", Dump::Scripts);
        runStage("MeshContentProvider", Dump::MeshContentProvider);
    }

    runStage("FFlags", Dump::FFlags);
}

int main(const int argc, char* argv[])
{
    SetProcessDPIAware();
    const auto startTime = chrono::high_resolution_clock::now();
    SetConsoleTitleA(("voidnfc Roblox Dumper (" + Globals::dumperVersion + ")").c_str());

    if (!DumperConfig::load()) {
        Logger::Log(Logger::Level::Error, "Failed to load config.json. Aborting.");
        return -1;
    }

    if (!init()) {
        Logger::Log(Logger::Level::Error, "Initialization failed. Aborting.");
        return 1;
    }

    dumpAllOffsets();

    Logger::Log(Logger::Level::Info, "Writing offsets to files...");

    try {
        const string basePath = Globals::clientVersion + "/";
        fs::create_directories(Globals::clientVersion);

        Globals::offsets.dumpToFile(basePath + "Offsets.txt", Voidnfc::FileType::TXT);
        Globals::offsets.dumpToFile(basePath + "Offsets.hpp", Voidnfc::FileType::HPP);
        Globals::offsets.dumpToFile(basePath + "Offsets.cs", Voidnfc::FileType::CS);
        Globals::offsets.dumpToFile(basePath + "Offsets.json", Voidnfc::FileType::JSON, false);
        Globals::offsets.dumpToFile(basePath + "OffsetsHex.json", Voidnfc::FileType::JSON);

        Globals::offsets.dumpToFile(basePath + "Types.json", Voidnfc::FileType::TYPESJSON);
        Globals::offsets.dumpToFile(basePath + "Struct.hpp", Voidnfc::FileType::STRUCTHPP);

        Globals::fflagOffsets.dumpToFile(basePath + "FFlags.txt", Voidnfc::FileType::TXT);
        Globals::fflagOffsets.dumpToFile(basePath + "FFlags.hpp", Voidnfc::FileType::HPP);
        Globals::fflagOffsets.dumpToFile(basePath + "FFlags.cs", Voidnfc::FileType::CS);
        Globals::fflagOffsets.dumpToFile(basePath + "FFlags.json", Voidnfc::FileType::JSON, false);
        Globals::fflagOffsets.dumpToFile(basePath + "FFlagsHex.json", Voidnfc::FileType::JSON);
    }
    catch (const std::exception& e) {
        Logger::Log(Logger::Level::Error, string("Failed while writing output files: ") + e.what());
        return 2;
    }
    catch (...) {
        Logger::Log(Logger::Level::Error, "Failed while writing output files: unknown exception.");
        return 2;
    }

    const auto endTime = chrono::high_resolution_clock::now();
    const chrono::duration<double> duration = endTime - startTime;
    const string message = "Dumped " + to_string(Globals::offsets.offsets.size()) + " offsets and " + to_string(Globals::fflagOffsets.offsets.size()) + " FFlags in " + to_string(duration.count()) + "s";
    Logger::Log(Logger::Level::Success, message);
    return 0;
}
