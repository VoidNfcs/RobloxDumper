#include "../globals.h"

namespace {
	constexpr uintptr_t kBytecodeSizeOffset = 0x28;
	constexpr uintptr_t kBytecodePointerOffset = 0x18;
	constexpr uintptr_t kBytecodeCapacityOffset = 0x30;

	bool isLiveBytecodeObject(uintptr_t embedded) {
		if (!Mem::IsValid(embedded)) return false;

		const uintptr_t data = Mem::Read<uintptr_t>(embedded + kBytecodePointerOffset);
		const uintptr_t size = Mem::Read<uintptr_t>(embedded + kBytecodeSizeOffset);
		const uintptr_t capacity = Mem::Read<uintptr_t>(embedded + kBytecodeCapacityOffset);

		if (!Mem::IsValid(data)) return false;
		if (size < 0x10 || size > 0x1000000) return false;
		if (capacity < size || capacity > 0x2000000) return false;
		if (capacity > size + 0x100000) return false;

		const size_t sampleSize = static_cast<size_t>(std::min<uintptr_t>(size, 16));
		const auto bytes = Mem::ReadBytesSafe(data, sampleSize);
		if (bytes.size() < sampleSize) return false;

		bool nonZero = false;
		for (uint8_t byte : bytes) {
			if (byte != 0x00 && byte != 0xCC) {
				nonZero = true;
				break;
			}
		}
		return nonZero;
	}

	uintptr_t findBytecodeOffset(uintptr_t instance) {
		if (!Mem::IsValid(instance)) return 0;

		for (uintptr_t i = 0x100; i < 0x1000; i += sizeof(uintptr_t)) {
			const uintptr_t embedded = Mem::Read<uintptr_t>(instance + i);
			if (isLiveBytecodeObject(embedded)) {
				return i;
			}
		}
		return 0;
	}
}

void Dump::Scripts() {
	const uintptr_t workspace = Roblox::FindFirstChild(Globals::dataModel, "Workspace");
	const uintptr_t localScript = workspace ? Roblox::FindFirstChild(workspace, "LocalScript") : 0;

	const uintptr_t bytecodeSize = kBytecodeSizeOffset;
	const uintptr_t bytecodePointer = kBytecodePointerOffset;

	const string lsGuid = "{704E7537-4EFC-4E9E-BB5A-60CDCA238EAD}";
	const string lsHash = "d41d8cd98f00b204e9800998ecf8427e";

	Helper::DoBasicScan(BasicScanConfig<string>(
		"GUID",
		"LocalScript",
		{ localScript },
		{ lsGuid }
	));

	Helper::DoBasicScan(BasicScanConfig<string>(
		"Hash",
		"LocalScript",
		{ localScript },
		{ lsHash }
	));

	const uintptr_t localScriptBytecodeOffset = findBytecodeOffset(localScript);
	if (!localScriptBytecodeOffset) {
		Logger::Log(Logger::Level::Warning, "Failed to locate LocalScript::ByteCode.");
	}
	Globals::offsets.add("ByteCode", "LocalScript", localScriptBytecodeOffset, "unsigned __int64");

	Globals::offsets.add("Size", "ByteCode", bytecodeSize, "unsigned __int64");
	Globals::offsets.add("Pointer", "ByteCode", bytecodePointer, "unsigned __int64");

	const uintptr_t moduleScript = workspace ? Roblox::FindFirstChild(workspace, "ModuleScript") : 0;
	const string msGuid = "{4330BBB6-38D5-43C8-B302-C2DC97068AF6}";

	Helper::DoBasicScan(BasicScanConfig<string>(
		"GUID",
		"ModuleScript",
		{ moduleScript },
		{ msGuid }
	));

	// ModuleScript::Hash has no validated live hash field on this client: the
	// known hash string is not present in sampled ModuleScripts, and candidate
	// offsets contain pointers or adjacent string bytes rather than a hash string.
	Logger::Log(Logger::Level::Info, "ModuleScript::Hash: no validated live hash field on this client; emitting compatibility 0.");
	Globals::offsets.add("Hash", "ModuleScript", 0, "string");

	// The +0x95 byte seen across live ModuleScript samples holds group/flag
	// values (0x0/0x1/0x8), not a clean boolean, so IsCoreScript stays zero.
	Logger::Log(Logger::Level::Info, "ModuleScript::IsCoreScript: +0x95 is a multi-value flag byte (observed 0/1/8), not a validated bool; emitting compatibility 0.");
	Globals::offsets.add("IsCoreScript", "ModuleScript", 0, "bool");

	const uintptr_t moduleScriptBytecodeOffset = findBytecodeOffset(moduleScript);
	if (!moduleScriptBytecodeOffset) {
		Logger::Log(Logger::Level::Warning, "Failed to locate ModuleScript::ByteCode.");
	}
	Globals::offsets.add("ByteCode", "ModuleScript", moduleScriptBytecodeOffset, "unsigned __int64");

	const uintptr_t script = workspace ? Roblox::FindFirstChild(workspace, "Script") : 0;
	const string scriptGuid = "{7C692C7B-5ABE-400F-AA26-035C6BC2A36A}";

	Helper::DoBasicScan(BasicScanConfig<string>(
		"GUID",
		"Script",
		{ script },
		{ scriptGuid }
	));

	Helper::DoBasicScan(BasicScanConfig<string>(
		"Hash",
		"Script",
		{ script },
		{ lsHash }
	));

	const uintptr_t scriptBytecodeOffset = findBytecodeOffset(script);
	if (!scriptBytecodeOffset) {
		Logger::Log(Logger::Level::Warning, "Failed to locate Script::ByteCode.");
	}
	Globals::offsets.add("ByteCode", "Script", scriptBytecodeOffset, "unsigned __int64");
}
