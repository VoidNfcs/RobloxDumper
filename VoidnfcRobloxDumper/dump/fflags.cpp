// shout out to https://github.com/NtReadVirtualMemory/Roblox-FFlag-Dumper all credit to them ♥

#include "../globals.h"

namespace offsets {
	uintptr_t fflagList = 0x0;
	uintptr_t valueGetSet = 0x30;
	uintptr_t flagToValue = 0x0;
}

void Dump::FFlags() {
	bool foundMap = false;

	const uintptr_t imageSize = rtti::getModuleImageSize();
	const uintptr_t scanStart = 0x6000000;
	uintptr_t scanEnd = imageSize;
	if (scanEnd == 0 || scanEnd > 0x10000000) scanEnd = 0x10000000;
	const uintptr_t chunkSize = 0x10000;

	for (uintptr_t currentOffset = scanStart; currentOffset < scanEnd && !foundMap; currentOffset += chunkSize) {
		const size_t bytesToRead = static_cast<size_t>(std::min<uintptr_t>(chunkSize, scanEnd - currentOffset));
		const auto buffer = Mem::ReadBytesSafe(Globals::baseAddress + currentOffset, bytesToRead);
		if (buffer.size() < sizeof(uintptr_t)) continue;

		for (size_t i = 0; i + sizeof(uintptr_t) <= buffer.size(); i += sizeof(uintptr_t)) {
			uintptr_t maybeMap = 0;
			memcpy(&maybeMap, buffer.data() + i, sizeof(maybeMap));

			if (!maybeMap || maybeMap < 0x100000 || maybeMap > 0x00007FFFFFFFFFFF)
				continue;

			if (Mem::Read<uintptr_t>(maybeMap) != 0x3F800000)
				continue;

			const uintptr_t mapStart = Mem::Read<uintptr_t>(maybeMap + 0x8);
			if (!Mem::IsValid(mapStart)) continue;

			const uintptr_t mapEnd = Mem::Read<uintptr_t>(mapStart + 0x8);
			uintptr_t current = Mem::Read<uintptr_t>(mapStart);
			if (!Mem::IsValid(mapEnd) || !Mem::IsValid(current)) continue;

			const uintptr_t wow = currentOffset + i;
			size_t steps = 0;
			uintptr_t previous = 0;

			while (current != 0 && current != mapEnd && steps++ < 100000) {
				if (!Mem::IsValid(current) || current == previous) break;
				previous = current;

				const std::string name = Mem::ReadString(current + 0x10);
				if (name == "BatchThumbnailMinWaitMs") {
					const uintptr_t valueGetSet = Mem::Read<uintptr_t>(current + offsets::valueGetSet);
					if (Mem::IsValid(valueGetSet)) {
						for (uintptr_t pointerToValueOffset = 0x0; pointerToValueOffset < 0x300; pointerToValueOffset += 0x8) {
							const uintptr_t pointerToValue = Mem::Read<uintptr_t>(valueGetSet + pointerToValueOffset);
							if (!Mem::IsValid(pointerToValue)) continue;

							const int value = Mem::Read<int>(pointerToValue);
							if (value == 15) {
								foundMap = true;
								offsets::fflagList = wow;
								offsets::flagToValue = pointerToValueOffset;
								break;
							}
						}
					}
					if (foundMap) break;
				}

				current = Mem::Read<uintptr_t>(current);
			}
		}
	}

	if (!foundMap) {
		Logger::Log(Logger::Level::Warning, "FFlagList map validation failed; FFlag offsets will be empty.");
		Globals::fflagOffsets.add("Pointer", "FFlagList", offsets::fflagList, "unsigned __int64");
		Globals::fflagOffsets.add("ToFlag", "FFlagList", offsets::valueGetSet, "unsigned __int64");
		Globals::fflagOffsets.add("ToValue", "FFlagList", offsets::flagToValue, "unsigned __int64");
		return;
	}

	Globals::fflagOffsets.add("Pointer", "FFlagList", offsets::fflagList, "unsigned __int64");
	Globals::fflagOffsets.add("ToFlag", "FFlagList", offsets::valueGetSet, "unsigned __int64");
	Globals::fflagOffsets.add("ToValue", "FFlagList", offsets::flagToValue, "unsigned __int64");

	const uintptr_t fflagPointer1 = Mem::Read<uintptr_t>(Globals::baseAddress + offsets::fflagList);
	const uintptr_t mapStart = Mem::Read<uintptr_t>(fflagPointer1 + 0x8);
	if (!Mem::IsValid(mapStart)) {
		Logger::Log(Logger::Level::Warning, "FFlagList header invalid after discovery.");
		return;
	}

	const uintptr_t last = Mem::Read<uintptr_t>(mapStart + 0x8);
	uintptr_t current = Mem::Read<uintptr_t>(mapStart);

	size_t steps = 0;
	uintptr_t previous = 0;
	size_t dumped = 0;

	while (current != 0 && current != last && steps++ < 100000) {
		if (!Mem::IsValid(current) || current == previous) break;
		previous = current;

		const std::string name = Mem::ReadString(current + 0x10);
		const uintptr_t valueGetSet = Mem::Read<uintptr_t>(current + offsets::valueGetSet);

		if (Mem::IsValid(valueGetSet)) {
			const std::string mhm = Mem::ReadString(valueGetSet + offsets::flagToValue);

			if (mhm != "True" && mhm != "False") {
				const uintptr_t absAddr = Mem::Read<uintptr_t>(valueGetSet + offsets::flagToValue);
				if (absAddr > Globals::baseAddress) {
					const uintptr_t offset = absAddr - Globals::baseAddress;
					if (offset > 0x10000 && offset < imageSize) {
						std::string sanitized = name;
						for (auto& c : sanitized) {
							if (!isalnum(static_cast<unsigned char>(c)))
								c = '_';
						}
						if (!sanitized.empty() && sanitized != "invalid_str") {
							Globals::fflagOffsets.addSilent(sanitized, "FFlags", offset);
							++dumped;
						}
					}
				}
			}
		}

		const uintptr_t next = Mem::Read<uintptr_t>(current);
		if (!Mem::IsValid(next)) break;
		current = next;
	}

	Logger::Log(Logger::Level::Info, "Dumped " + to_string(dumped) + " FFlag offsets.");
}
