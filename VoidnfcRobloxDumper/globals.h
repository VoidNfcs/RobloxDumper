#include <Windows.h>
#include <iostream>
#include <d3d9.h>
#include <dwmapi.h>
#include <shared_mutex>
#include <TlHelp32.h>
#include <string>
#include <vector>
#include <sstream>
#include <fstream>
#include <filesystem>
#include <regex>
#define M_PI 3.14159265358979323846f
#include <cmath>
#include <cstring>
#include <cstdint>
#include <cctype>
#include <algorithm>
#include <unordered_map>

using namespace std;
namespace fs = filesystem;


#include "lib/logger.h"
#include "lib/mem.hpp"
#include "lib/json.hpp"
#include "classes/vectors.h"
#include "lib/rtti.hpp"
#include "lib/patternScanning.hpp"
#include "lib/dissasemble.h"

using json = nlohmann::ordered_json;

#include "classes/offset.h"
namespace Globals {
	inline Voidnfc::OffsetList offsets = Voidnfc::OffsetList("Offsets");
	inline Voidnfc::OffsetList fflagOffsets = Voidnfc::OffsetList("FFlagOffsets");

	inline uintptr_t baseAddress = 0;
	inline uintptr_t dataModel = 0;
	inline uintptr_t fakeDataModel = 0;
	inline uintptr_t realDataModelOffset = 0x1f8;
	inline uintptr_t taskScheduler = 0;
	inline uintptr_t visualEngine = 0;
	inline bool fatalError = false;

	inline string dumperVersion = "2.2.5";
	inline string clientVersion = "";
	inline string robloxPath = "";

	inline bool isFullDump = false;

	inline int windowWidth = 1920;
	inline int windowHeight = 1080;
	inline Vector2 windowResolution = Vector2(1920.f, 1080.f);

	inline double maxFps = 60.0;

	enum class MaxFpsStatus {
		Detected,
		NonPositive,
		Unavailable
	};

	inline MaxFpsStatus UpdateMaxFps(double& configuredCap) {
		configuredCap = 0.0;
		char localAppData[MAX_PATH];
		if (!GetEnvironmentVariableA("LOCALAPPDATA", localAppData, MAX_PATH)) {
			return MaxFpsStatus::Unavailable;
		}

		std::filesystem::path settingsPath = std::filesystem::path(localAppData) / "Roblox" / "GlobalBasicSettings_13.xml";
		if (!std::filesystem::exists(settingsPath)) {
			return MaxFpsStatus::Unavailable;
		}

		std::ifstream file(settingsPath);
		if (!file.is_open()) {
			return MaxFpsStatus::Unavailable;
		}

		std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

		auto acceptCap = [&](const std::string& raw) -> bool {
			try {
				size_t parsed = 0;
				const double cap = std::stod(raw, &parsed);
				if (parsed == 0 || parsed != raw.size() || std::isnan(cap) || std::isinf(cap)) {
					return false;
				}
				configuredCap = cap;
				if (cap > 0.0) {
					maxFps = cap;
				}
				return true;
			}
			catch (...) {
				return false;
			}
		};

		std::regex capRegex(R"(<int[^>]*name=["']FramerateCap["'][^>]*>\s*([+-]?\d+(?:\.\d+)?)\s*</int>)");
		std::smatch match;
		if (std::regex_search(content, match, capRegex) && match.size() > 1) {
			if (acceptCap(match[1].str())) {
				return configuredCap > 0.0 ? MaxFpsStatus::Detected : MaxFpsStatus::NonPositive;
			}
		}

		std::string marker = "name=\"FramerateCap\">";
		size_t pos = content.find(marker);
		if (pos != std::string::npos) {
			pos += marker.length();
			size_t endPos = content.find("</int>", pos);
			if (endPos != std::string::npos) {
				std::string raw = content.substr(pos, endPos - pos);
				const size_t first = raw.find_first_not_of(" \t\r\n");
				const size_t last = raw.find_last_not_of(" \t\r\n");
				if (first != std::string::npos && last != std::string::npos) {
					raw = raw.substr(first, last - first + 1);
				}
				if (acceptCap(raw)) {
					return configuredCap > 0.0 ? MaxFpsStatus::Detected : MaxFpsStatus::NonPositive;
				}
			}
		}

		return MaxFpsStatus::Unavailable;
	}

	inline HWND FindRobloxWindow(DWORD processId = 0) {
		HWND hwnd = FindWindowA(nullptr, "Roblox");
		if (hwnd) return hwnd;
		if (!processId) return nullptr;

		struct WindowSearch {
			DWORD pid;
			HWND best;
		} search{ processId, nullptr };

		EnumWindows([](HWND h, LPARAM param) -> BOOL {
			auto* ctx = reinterpret_cast<WindowSearch*>(param);
			DWORD pid = 0;
			GetWindowThreadProcessId(h, &pid);
			if (pid != ctx->pid || !IsWindowVisible(h)) return TRUE;
			RECT rect{};
			if (!GetClientRect(h, &rect)) return TRUE;
			if (rect.right - rect.left <= 0 || rect.bottom - rect.top <= 0) return TRUE;
			ctx->best = h;
			return FALSE;
		}, reinterpret_cast<LPARAM>(&search));
		return search.best;
	}

	inline bool UpdateResolution() {
		DWORD pid = Mem::TargetProcessId ? Mem::TargetProcessId : 0;
		HWND hwnd = FindRobloxWindow(pid);
		if (hwnd) {
			RECT rect{};
			if (GetClientRect(hwnd, &rect)) {
				int width = rect.right - rect.left;
				int height = rect.bottom - rect.top;
				if (width > 0 && height > 0) {
					windowWidth = width;
					windowHeight = height;
					windowResolution = Vector2(static_cast<float>(width), static_cast<float>(height));
					return true;
				}
			}
		}
		return false;
	}
}

namespace DumperConfig {
	inline uintptr_t placeId = 0;
	inline uintptr_t gameId = 0;
	inline uintptr_t creatorId = 0;
	inline string localeId = "GB";
	
	inline bool load(const std::string& configPath = "config.json") {
		std::string resolvedPath = configPath;
		if (!std::filesystem::exists(resolvedPath) && std::filesystem::exists("../" + configPath)) {
			resolvedPath = "../" + configPath;
		}

		if (!std::filesystem::exists(resolvedPath)) {
			Logger::Log(Logger::Level::Error, "config.json not found!");
			return false;
		}

		Logger::Log(Logger::Level::Info, "config.json found");

		try {
			std::ifstream inFile(resolvedPath);
			if (!inFile.is_open()) {
				Logger::Log(Logger::Level::Error, "Failed to open config file: " + resolvedPath);
				return false;
			}

			json config = json::parse(inFile);

			if (config.contains("placeId")) placeId = config["placeId"].get<uintptr_t>();
			if (config.contains("gameId")) gameId = config["gameId"].get<uintptr_t>();
			if (config.contains("creatorId")) creatorId = config["creatorId"].get<uintptr_t>();
			if (config.contains("localeId")) localeId = config["localeId"].get<string>();
			
			return true;
		} catch (const std::exception& e) {
			Logger::Log(Logger::Level::Error, std::string("Error parsing ") + resolvedPath + ": " + e.what());
			return false;
		}
	}
}

#include "classes/helper.h"
#include "classes/roblox.h"
#include "dump/dump.h"