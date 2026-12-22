#include "../globals.h"

#include <Windows.h>
#include <TlHelp32.h>
#include <DbgHelp.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#pragma comment(lib, "Dbghelp.lib")

struct RttiCompleteObjectLocator {
    DWORD signature;
    DWORD offset;
    DWORD cdOffset;
    DWORD typeDescriptor;
    DWORD classDescriptor;
    DWORD baseOffset;
};

struct TypeDescriptor {
    void* vtable;
    uint64_t spare;
    char name[255];
};

struct ModuleInfo {
    uintptr_t baseAddress;
    uintptr_t endAddress;
};

static std::vector<ModuleInfo> storedModules;

static bool isAllZeros(const std::string& str) {
    return ranges::all_of(str,[](const char c) { return c == '\0'; });
}

static std::string demangleSymbol(const std::string& mangledName) {
    try {
        if (mangledName.empty() || mangledName.size() > 100) {
            return mangledName;
        }

        std::string name = mangledName;

        if (name.rfind(".?AV", 0) == 0) {
            name = "?" + name.substr(4);
        }

        char buffer[1024]{};

        const DWORD length = UnDecorateSymbolName(
            name.c_str(),
            buffer,
            static_cast<DWORD>(sizeof(buffer)),
            UNDNAME_COMPLETE
        );

        if (!length || length >= sizeof(buffer)) {
            return name;
        }

        std::string result(buffer, length);

        if (result.rfind(" ??", 0) == 0) {
            result.erase(0, 4);
        }

        return result.empty() ? name : result;
    }
    catch (...) {
        return mangledName;
    }
}

static std::vector<ModuleInfo> getModules(DWORD processId) {
    std::vector<ModuleInfo> modules;

    HANDLE snapshot = CreateToolhelp32Snapshot(
        TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32,
        processId
    );

    if (snapshot == INVALID_HANDLE_VALUE) {
        return modules;
    }

    MODULEENTRY32 moduleEntry{};
    moduleEntry.dwSize = sizeof(moduleEntry);

    if (Module32First(snapshot, &moduleEntry)) {
        do {
            const uintptr_t baseAddress =
                reinterpret_cast<uintptr_t>(moduleEntry.modBaseAddr);

            const uintptr_t moduleSize =
                static_cast<uintptr_t>(moduleEntry.modBaseSize);

            if (!baseAddress ||
                !moduleSize ||
                baseAddress > UINTPTR_MAX - moduleSize) {
                continue;
            }

            modules.push_back({
                baseAddress,
                baseAddress + moduleSize
            });
        } while (Module32Next(snapshot, &moduleEntry));
    }

    CloseHandle(snapshot);
    return modules;
}

static uintptr_t getModuleContaining(
    DWORD processId,
    uintptr_t address
) {
    if (!address) {
        return 0;
    }

    if (storedModules.empty()) {
        storedModules = getModules(processId);
    }

    for (const auto& module : storedModules) {
        if (address >= module.baseAddress &&
            address < module.endAddress) {
            return module.baseAddress;
        }
    }

    return 0;
}

static bool inMainImage(uintptr_t address) {
    if (!Globals::baseAddress || !address) {
        return false;
    }

    static uintptr_t cachedBase = 0;
    static uintptr_t cachedEnd = 0;
    if (cachedBase != Globals::baseAddress || cachedEnd <= cachedBase) {
        cachedBase = Globals::baseAddress;
        uintptr_t size = 0x10000000;
        IMAGE_DOS_HEADER dosHeader = Mem::Read<IMAGE_DOS_HEADER>(cachedBase);
        if (dosHeader.e_magic == IMAGE_DOS_SIGNATURE && dosHeader.e_lfanew > 0 && dosHeader.e_lfanew < 0x10000) {
            IMAGE_NT_HEADERS64 ntHeaders = Mem::Read<IMAGE_NT_HEADERS64>(cachedBase + static_cast<uintptr_t>(dosHeader.e_lfanew));
            if (ntHeaders.Signature == IMAGE_NT_SIGNATURE &&
                ntHeaders.OptionalHeader.SizeOfImage > 0x100000 &&
                ntHeaders.OptionalHeader.SizeOfImage < 0x40000000) {
                size = ntHeaders.OptionalHeader.SizeOfImage;
            }
        }
        cachedEnd = cachedBase + size;
    }

    return address >= cachedBase && address < cachedEnd;
}

namespace {
	struct RttiCacheState {
		uintptr_t base = 0;
		std::unordered_map<uintptr_t, std::string> byVtable;
	};

	RttiCacheState& rttiCache() {
		static RttiCacheState state;
		if (state.base != Globals::baseAddress) {
			state.base = Globals::baseAddress;
			state.byVtable.clear();
		}
		return state;
	}

	std::string resolveRttiName(uintptr_t vtableAddress) {
		const uintptr_t colAddress =
			Mem::Read<uintptr_t>(
				vtableAddress - sizeof(uintptr_t)
			);

		if (!colAddress || !inMainImage(colAddress)) {
			return "???";
		}

		const RttiCompleteObjectLocator col =
			Mem::Read<RttiCompleteObjectLocator>(colAddress);

		if (col.typeDescriptor == 0) {
			return "???";
		}

		const uintptr_t typeInfoAddress = Globals::baseAddress + static_cast<uintptr_t>(col.typeDescriptor);

		if (!inMainImage(typeInfoAddress)) {
			return "???";
		}

		const TypeDescriptor typeInfo =
			Mem::Read<TypeDescriptor>(typeInfoAddress);

		if (isAllZeros(typeInfo.name)) {
			return "???";
		}

		std::string mangled(typeInfo.name);
		if (mangled.rfind(".?A", 0) != 0) {
			return "???";
		}

		return demangleSymbol(mangled);
	}
}

std::string rtti::get(uintptr_t objectAddress) {
	if (!objectAddress || !Mem::IsValid(objectAddress) || !Globals::baseAddress) {
		return "???";
	}

	const uintptr_t vtableAddress =
		Mem::Read<uintptr_t>(objectAddress);

	if (!vtableAddress || !inMainImage(vtableAddress)) {
		return "???";
	}

	auto& cache = rttiCache();
	auto cached = cache.byVtable.find(vtableAddress);
	if (cached != cache.byVtable.end()) {
		return cached->second;
	}

	std::string resolved = resolveRttiName(vtableAddress);
	cache.byVtable.emplace(vtableAddress, resolved);
	return resolved;
}

uintptr_t rtti::getModuleImageSize() {
    if (!Globals::baseAddress) {
        return 0;
    }

    IMAGE_DOS_HEADER dosHeader =
        Mem::Read<IMAGE_DOS_HEADER>(Globals::baseAddress);

    if (dosHeader.e_magic != IMAGE_DOS_SIGNATURE ||
        dosHeader.e_lfanew <= 0 ||
        dosHeader.e_lfanew >= 0x10000) {
        return 0x10000000;
    }

    IMAGE_NT_HEADERS64 ntHeaders =
        Mem::Read<IMAGE_NT_HEADERS64>(
            Globals::baseAddress +
            static_cast<uintptr_t>(dosHeader.e_lfanew)
        );

    if (ntHeaders.Signature != IMAGE_NT_SIGNATURE ||
        ntHeaders.OptionalHeader.SizeOfImage <= 0x100000 ||
        ntHeaders.OptionalHeader.SizeOfImage > 0x40000000) {
        return 0x10000000;
    }

    return ntHeaders.OptionalHeader.SizeOfImage;
}

std::unordered_map<std::string, std::vector<uintptr_t>> rtti::scanAll(
    const std::vector<std::string>& symbols,
    uintptr_t startOffset,
    uintptr_t endOffset,
    size_t maxCandidatesPerSymbol
) {
    std::unordered_map<std::string, std::vector<uintptr_t>> results;

    if (symbols.empty() || !Globals::baseAddress) {
        return results;
    }

    for (const auto& symbol : symbols) {
        results[symbol];
    }

    const uintptr_t imageSize = getModuleImageSize();
    if (endOffset == 0 || endOffset > imageSize) {
        endOffset = imageSize;
    }

    if (endOffset <= startOffset) {
        return results;
    }

    size_t saturatedSymbols = 0;
    constexpr uintptr_t chunkSize = 0x100000;
    bool done = false;

    for (uintptr_t offset = startOffset;
         offset < endOffset && !done;
         offset += chunkSize) {

        const size_t bytesToRead = static_cast<size_t>(
            std::min<uintptr_t>(chunkSize, endOffset - offset)
        );

        std::vector<uint8_t> buffer;
        try {
            buffer = Mem::ReadBytesSafe(Globals::baseAddress + offset, bytesToRead);
        }
        catch (...) {
            continue;
        }

        if (buffer.size() < sizeof(uintptr_t)) {
            continue;
        }

        for (size_t i = 0; i + sizeof(uintptr_t) <= buffer.size(); i += sizeof(uintptr_t)) {
            uintptr_t objectAddress = 0;
            memcpy(&objectAddress, buffer.data() + i, sizeof(objectAddress));

            if (objectAddress < 0x10000 || !Mem::IsValid(objectAddress) || inMainImage(objectAddress)) {
                continue;
            }

            std::string rttiName;

            try {
                rttiName = get(objectAddress);
            }
            catch (...) {
                continue;
            }

            if (rttiName.empty() || rttiName == "???") {
                continue;
            }

            auto result = results.find(rttiName);

            if (result != results.end() &&
                result->second.size() < maxCandidatesPerSymbol) {

                result->second.push_back(offset + i);

                if (result->second.size() == maxCandidatesPerSymbol) {
                    ++saturatedSymbols;
                    if (saturatedSymbols >= results.size()) {
                        done = true;
                        break;
                    }
                }
            }
        }
    }

    return results;
}

std::unordered_map<std::string, uintptr_t> rtti::scan(
    const std::vector<std::string>& symbols
) {
    std::unordered_map<std::string, uintptr_t> results;

    if (symbols.empty() || !Globals::baseAddress) {
        return results;
    }

    for (const auto& symbol : symbols) {
        results.emplace(symbol, 0);
    }

    const auto candidates = scanAll(symbols, 0x8000000, 0, 1);

    for (const auto& symbol : symbols) {
        auto it = candidates.find(symbol);
        if (it != candidates.end() && !it->second.empty()) {
            results[symbol] = it->second.front();
        }
    }

    return results;
}
