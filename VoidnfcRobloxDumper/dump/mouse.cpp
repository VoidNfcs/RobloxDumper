#include "../globals.h"

vector<string> splitString(const string& input, char delimiter) {
	vector<string> result;
	string current;
	for (char c : input) {
		if (c == delimiter) {
			if (!current.empty()) result.push_back(current);
			current.clear();
		}
		else if (c != ' ' && c != '\t' && c != '\r' && c != '\n') {
			current += c;
		}
	}
	if (!current.empty()) result.push_back(current);
	return result;
}

void Dump::Mouse() {
	auto addZero = [](const string& name, const string& category, const string& type) {
		Globals::offsets.add(name, category, 0, type);
	};

	const uintptr_t workspace = Roblox::FindFirstChild(Globals::dataModel, "Workspace");
	const uintptr_t players = Roblox::FindFirstChild(Globals::dataModel, "Players");
	const uintptr_t localPlayer = Roblox::GetFirstChild(players);
	const uintptr_t mouseService = Roblox::FindFirstChild(Globals::dataModel, "MouseService");

	// ---------------------------------------------------------------------
	// InputObject / MousePosition
	// ---------------------------------------------------------------------
	const uintptr_t folder = Roblox::FindFirstChild(workspace, "MousePosition");
	const uintptr_t part = Roblox::GetFirstChild(folder);
	const string mousePosString = part ? Roblox::GetName(part) : "";
	const vector<string> parts = splitString(mousePosString, ',');

	float mouseX = 0.0f;
	float mouseY = 0.0f;
	const bool validPosition =
		parts.size() == 2 &&
		Helper::TryParseFloat(parts[0], mouseX) &&
		Helper::TryParseFloat(parts[1], mouseY);

	bool foundMouse = false;
	uintptr_t inputOffsetFound = 0;
	uintptr_t input2OffsetFound = 0;
	uintptr_t mousePosOffsetFound = 0;

	if (!validPosition) {
		Logger::Log(Logger::Level::Warning, "MousePosition folder missing or non-numeric ('" + mousePosString + "'); skipping MouseService scan.");
	}
	else if (!Mem::IsValid(mouseService)) {
		Logger::Log(Logger::Level::Warning, "MouseService missing; skipping MouseService scan.");
	}
	else {
		auto matchesMousePosition = [&](uintptr_t inputObj, uintptr_t j) -> bool {
			const Vector2 position = Mem::Read<Vector2>(inputObj + j);
			if (!std::isfinite(position.x) || !std::isfinite(position.y)) return false;
			return std::fabs(position.x - mouseX) <= 1.0f && std::fabs(position.y - mouseY) <= 75.0f;
		};

		auto isInputObject = [&](uintptr_t inputObj) -> bool {
			if (!Mem::IsValid(inputObj)) return false;
			const uintptr_t vtable = Mem::Read<uintptr_t>(inputObj);
			return Mem::IsValid(vtable) &&
				vtable >= Globals::baseAddress &&
				vtable < Globals::baseAddress + 0x10000000;
		};

		// Returns the matching MousePosition offset for the InputObject stored at
		// mouseService + slot, or 0 when the slot is not a valid InputObject.
		auto matchInputSlot = [&](uintptr_t slot, uintptr_t preferredPositionOffset) -> uintptr_t {
			const uintptr_t inputObj = Mem::Read<uintptr_t>(mouseService + slot);
			if (!isInputObject(inputObj)) return 0;

			if (preferredPositionOffset && matchesMousePosition(inputObj, preferredPositionOffset)) {
				return preferredPositionOffset;
			}

			for (uintptr_t j = 0x40; j < 0x300; j += sizeof(float)) {
				if (j == preferredPositionOffset) continue;
				if (matchesMousePosition(inputObj, j)) return j;
			}
			return 0;
		};

		// Clue layout has adjacent InputObject / InputObject2 slots 0x10 apart;
		// with the -0x30 shift observed on this client that pair is 0xd8 / 0xe8
		// and MousePosition is 0xbc. Only report the pair when both slots point
		// at a live InputObject carrying the expected mouse position.
		const uintptr_t primaryPos = matchInputSlot(0xd8, 0xbc);
		if (primaryPos && matchInputSlot(0xe8, primaryPos) == primaryPos) {
			inputOffsetFound = 0xd8;
			input2OffsetFound = 0xe8;
			mousePosOffsetFound = primaryPos;
			foundMouse = true;
		}
		else {
			for (uintptr_t i = 0x40; i < 0x400 && !foundMouse; i += sizeof(uintptr_t)) {
				const uintptr_t positionOffset = matchInputSlot(i, (i == 0xd8 || i == 0xe8) ? 0xbc : 0);
				if (!positionOffset) continue;

				inputOffsetFound = i;
				mousePosOffsetFound = positionOffset;
				if (matchInputSlot(i + 0x10, positionOffset) == positionOffset) {
					input2OffsetFound = i + 0x10;
				}
				foundMouse = true;
			}
		}
	}

	if (!foundMouse) {
		Logger::Log(Logger::Level::Warning, "MouseService scan failed. Move the mouse inside the Roblox window and run again.");
		addZero("InputObject", "MouseService", "unsigned __int64");
		addZero("MousePosition", "MouseService", "Vector2");
		addZero("InputObject2", "MouseService", "unsigned __int64");
	}
	else {
		Globals::offsets.add("InputObject", "MouseService", inputOffsetFound, "unsigned __int64");
		Globals::offsets.add("MousePosition", "MouseService", mousePosOffsetFound, "Vector2");
		if (input2OffsetFound) {
			Globals::offsets.add("InputObject2", "MouseService", input2OffsetFound, "unsigned __int64");
			Logger::Log(Logger::Level::Info, "MouseService::InputObject / InputObject2 validated as adjacent live pointer pair (0x" + [&]() { stringstream ss; ss << hex << inputOffsetFound; return ss.str(); }() + " / 0x" + [&]() { stringstream ss; ss << hex << input2OffsetFound; return ss.str(); }() + ").");
		}
		else {
			addZero("InputObject2", "MouseService", "unsigned __int64");
			Logger::Log(Logger::Level::Info, "MouseService::InputObject2 has no validated adjacent pointer slot on this client; emitting compatibility 0.");
		}
	}

	Helper::DoBasicScan(BasicScanConfig<float>(
		"Sensitivity",
		"MouseService",
		{ mouseService },
		{ 1.0f },
		0x200,
		0x220,
		0x4,
		false,
		0.0001f
	));

	// ---------------------------------------------------------------------
	// Player::Mouse (PlayerMouse)
	// ---------------------------------------------------------------------
	uintptr_t playerMouseOffset = 0;

	if (Mem::IsValid(localPlayer) && Mem::IsValid(workspace)) {
		auto tryPlayerMouseOffset = [&](uintptr_t offset) -> bool {
			const uintptr_t playerMouseCandidate = Mem::Read<uintptr_t>(localPlayer + offset);
			if (!Mem::IsValid(playerMouseCandidate)) return false;

			for (uintptr_t i = 0x80; i <= 0x300; i += sizeof(uintptr_t)) {
				if (Mem::Read<uintptr_t>(playerMouseCandidate + i) == workspace) {
					playerMouseOffset = offset;
					return true;
				}
			}
			return false;
		};

		if (!tryPlayerMouseOffset(0x1390)) {
			for (uintptr_t offset = 0x100; offset < 0x3000; offset += sizeof(uintptr_t)) {
				if (offset == 0x1390) continue;
				if (tryPlayerMouseOffset(offset)) break;
			}
		}
	}

	if (playerMouseOffset) {
		Globals::offsets.add("Mouse", "Player", playerMouseOffset, "unsigned __int64");
		const uintptr_t playerMouse = Mem::Read<uintptr_t>(localPlayer + playerMouseOffset);
		Helper::DoBasicScan(BasicScanConfig<string>(
			"Icon",
			"PlayerMouse",
			{ playerMouse },
			{ "meow" }
		));
	}
	else {
		Logger::Log(Logger::Level::Warning, "Failed to locate Player::Mouse / PlayerMouse.");
		addZero("Mouse", "Player", "unsigned __int64");
		addZero("Icon", "PlayerMouse", "string");
	}
}
