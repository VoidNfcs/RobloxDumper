#include "../globals.h"

void Dump::Parts() {
	auto addZero = [](const string& name, const string& category, const string& type) {
		Globals::offsets.add(name, category, 0, type);
	};

	const uintptr_t workspace = Roblox::FindFirstChild(Globals::dataModel, "Workspace");

	// Position (BasePart::Primitive + Primitive::Position)
	uintptr_t testPart1 = workspace ? Roblox::FindFirstChild(workspace, "Position") : 0;
	uintptr_t primitiveOffset = 0;
	uintptr_t positionOffset = 0;

	if (testPart1) {
		for (uintptr_t i = 0x20; i < 0x400 && !primitiveOffset; i += sizeof(uintptr_t)) {
			const uintptr_t primitive = Mem::Read<uintptr_t>(testPart1 + i);
			if (!Mem::IsValid(primitive)) continue;

			for (uintptr_t j = 0x0; j <= 0x1000; j += sizeof(float)) {
				const Vector3 position = Mem::Read<Vector3>(primitive + j);

				if (std::abs(position.x - 255.0f) <= 0.1f &&
					std::abs(position.y - 84.7f) <= 0.1f &&
					std::abs(position.z + 255.0f) <= 0.1f) {
					primitiveOffset = i;
					positionOffset = j;
					break;
				}
			}
		}
	}

	if (primitiveOffset && positionOffset) {
		Globals::offsets.add("Primitive", "BasePart", primitiveOffset, "unsigned __int64");
		Globals::offsets.add("Position", "Primitive", positionOffset, "Vector3");
		if (Mem::IsValid(testPart1 + primitiveOffset) && Mem::Read<uintptr_t>(testPart1 + primitiveOffset) != 0) {
			// offsets added above
		}
	}
	else {
		Logger::Log(Logger::Level::Warning, "Failed to locate BasePart::Primitive / Primitive::Position test part.");
		addZero("Primitive", "BasePart", "unsigned __int64");
		addZero("Position", "Primitive", "Vector3");
	}

	auto getPrimitive = [&](uintptr_t part) -> uintptr_t {
		if (!Mem::IsValid(part) || !primitiveOffset) return 0;
		const uintptr_t primitive = Mem::Read<uintptr_t>(part + primitiveOffset);
		return Mem::IsValid(primitive) ? primitive : 0;
	};

	const uintptr_t testPart1Prim = getPrimitive(testPart1);
	if (testPart1Prim && testPart1) {
		Globals::offsets.add("Validate", "Primitive", 0x6, "unsigned __int64");
		Helper::DoBasicScan(BasicScanConfig<uintptr_t>(
			"Owner",
			"Primitive",
			{ testPart1Prim },
			{ testPart1 }
		));
	}
	else {
		Logger::Log(Logger::Level::Warning, "Skipping Primitive::Validate / Owner (test part primitive missing).");
		addZero("Owner", "Primitive", "unsigned __int64");
	}

	// Size
	const uintptr_t testPart2 = workspace ? Roblox::FindFirstChild(workspace, "Size") : 0;
	const uintptr_t testPart2Prim = getPrimitive(testPart2);
	if (testPart2Prim) {
		Helper::DoBasicScan(BasicScanConfig<Vector3>(
			"Size",
			"Primitive",
			{ testPart2Prim },
			{ Vector3(77.1f, 4.2f, 99.f) }
		));
	}
	else {
		Logger::Log(Logger::Level::Warning, "Skipping Primitive::Size (Size test part missing).");
		addZero("Size", "Primitive", "Vector3");
	}

	// Rotation
	const uintptr_t testPart3 = workspace ? Roblox::FindFirstChild(workspace, "Rotation") : 0;
	const uintptr_t testPart3Prim = getPrimitive(testPart3);
	uintptr_t rotationOffset = 0;
	if (testPart3Prim) {
		for (uintptr_t offset = 0; offset < 0x1000; offset += sizeof(float)) {
			const Matrix3x3 rotationMatrix = Mem::Read<Matrix3x3>(testPart3Prim + offset);
			const Vector3 rotation = rotationMatrix.MatrixToEulerAngles();
			if (!std::isfinite(rotation.x) || !std::isfinite(rotation.y) || !std::isfinite(rotation.z)) continue;

			if (std::abs(rotation.x + 78.81f) <= 0.1f &&
				std::abs(rotation.y - 16.93f) <= 0.1f &&
				std::abs(rotation.z - 21.32f) <= 0.1f) {
				rotationOffset = offset;
				break;
			}
		}
	}
	if (rotationOffset) {
		Globals::offsets.add("Rotation", "Primitive", rotationOffset, "Matrix3x3");
	}
	else {
		Logger::Log(Logger::Level::Warning, "Failed to locate Primitive::Rotation.");
		addZero("Rotation", "Primitive", "Matrix3x3");
	}

	// Flags
	const uintptr_t testPart4 = workspace ? Roblox::FindFirstChild(workspace, "67") : 0;
	const uintptr_t testPart4Prim = getPrimitive(testPart4);

	if (testPart1Prim && testPart2Prim && testPart3Prim && testPart4Prim) {
		Helper::DoBasicScan(BasicScanConfig<float>(
			"Transparency",
			"BasePart",
			{ testPart4, testPart1 },
			{ 0.231f, 0.749f }
		));

		uintptr_t flagsOffset = 0;
		for (uintptr_t off = 0; off < 0x1000; off++) {
			const uint8_t f1 = Mem::Read<uint8_t>(testPart1Prim + off);
			const uint8_t f2 = Mem::Read<uint8_t>(testPart2Prim + off);
			const uint8_t f3 = Mem::Read<uint8_t>(testPart3Prim + off);
			const uint8_t f4 = Mem::Read<uint8_t>(testPart4Prim + off);

			const bool anchoredOk = (f1 & 0x1) != 0 && (f2 & 0x1) != 0 && (f3 & 0x1) != 0 && (f4 & 0x1) == 0;
			const bool collideOk = (f1 & 0x2) != 0 && (f2 & 0x2) == 0 && (f3 & 0x2) != 0 && (f4 & 0x2) != 0;
			const bool queryOk = (f1 & 0x8) == 0 && (f2 & 0x8) == 0 && (f3 & 0x8) != 0 && (f4 & 0x8) == 0;
			const bool touchOk = (f1 & 0x4) != 0 && (f2 & 0x4) == 0 && (f3 & 0x4) != 0 && (f4 & 0x4) == 0;

			if (anchoredOk && collideOk && queryOk && touchOk) {
				flagsOffset = off;
				break;
			}
		}

		if (flagsOffset) {
			Globals::offsets.add("Flags", "Primitive", flagsOffset, "BYTE");
		}
		else {
			Logger::Log(Logger::Level::Warning, "Failed to locate Primitive::Flags.");
			addZero("Flags", "Primitive", "BYTE");
		}
	}
	else {
		Logger::Log(Logger::Level::Warning, "Test part primitives missing; skipping Transparency/Flags scans.");
		addZero("Transparency", "BasePart", "float");
		addZero("Flags", "Primitive", "BYTE");
	}

	Globals::offsets.add("Anchored", "PrimitiveFlags", 0x1);
	Globals::offsets.add("CanCollide", "PrimitiveFlags", 0x2);
	Globals::offsets.add("CanTouch", "PrimitiveFlags", 0x4);
	Globals::offsets.add("CanQuery", "PrimitiveFlags", 0x8);

	const uintptr_t players = Roblox::FindFirstChild(Globals::dataModel, "Players");
	const uintptr_t localPlayer = Roblox::GetFirstChild(players);
	uintptr_t humanoidRootPartPrim = 0;
	if (workspace && localPlayer) {
		const string characterName = Roblox::GetName(localPlayer);
		if (!characterName.empty() && characterName != "invalid_str") {
			const uintptr_t character = Roblox::FindFirstChild(workspace, characterName);
			const uintptr_t humanoidRootPart = character ? Roblox::FindFirstChild(character, "HumanoidRootPart") : 0;
			humanoidRootPartPrim = getPrimitive(humanoidRootPart);
		}
	}

	const uintptr_t meshPart = workspace ? Roblox::FindFirstChild(workspace, "MeshPart") : 0;

	Helper::DoBasicScan(BasicScanConfig<uint8_t>(
		"Color3",
		"BasePart",
		{ testPart1 },
		{ 121 }
	));

	const uintptr_t testPart5 = workspace ? Roblox::FindFirstChild(workspace, "Anchored") : 0;
	const uintptr_t testPart5Prim = getPrimitive(testPart5);

	if (testPart2Prim) {
		Helper::DoBasicScan(BasicScanConfig<uint16_t>(
			"Material",
			"Primitive",
			{ testPart2Prim },
			{ 1088 }
		));
	}
	else {
		addZero("Material", "Primitive", "uint16_t");
	}

	if (testPart1 && testPart2 && testPart3) {
		Helper::DoBasicScan(BasicScanConfig<uint8_t>(
			"Shape",
			"BasePart",
			{ testPart1, testPart2, testPart3 },
			{ 1, 0, 2 },
			0x0,
			0x1000,
			0x1
		));
	}
	else {
		addZero("Shape", "BasePart", "int");
	}

	const uintptr_t testPart6 = workspace ? Roblox::FindFirstChild(workspace, "Velocity") : 0;
	const uintptr_t testPart6Prim = getPrimitive(testPart6);

	if (testPart6Prim) {
		Helper::DoBasicScan(BasicScanConfig<Vector3>(
			"AssemblyLinearVelocity",
			"Primitive",
			{ testPart6Prim },
			{ Vector3(100.f, 59.2f, 2.f) }
		));

		Helper::DoBasicScan(BasicScanConfig<Vector3>(
			"AssemblyAngularVelocity",
			"Primitive",
			{ testPart6Prim },
			{ Vector3(67.f, 67.69f, 6.f) }
		));
	}
	else {
		addZero("AssemblyLinearVelocity", "Primitive", "Vector3");
		addZero("AssemblyAngularVelocity", "Primitive", "Vector3");
	}

	Helper::DoBasicScan(BasicScanConfig<string>(
		"MeshId",
		"MeshPart",
		{ meshPart },
		{ "rbxassetid://5281167063" }
	));

	Helper::DoBasicScan(BasicScanConfig<string>(
		"Texture",
		"MeshPart",
		{ meshPart },
		{ "rbxassetid://73879578225090" }
	));

	Helper::DoBasicScan(BasicScanConfig<Vector3>(
		"MeshSize",
		"MeshPart",
		{ meshPart },
		{ Vector3(4.028f, 2.956f, 4.028f) }
	));

	const uintptr_t thePart = workspace ? Roblox::FindFirstChild(workspace, "ThePart") : 0;
	const uintptr_t thePart2 = workspace ? Roblox::FindFirstChild(workspace, "ThePart2") : 0;
	const uintptr_t thePart3 = workspace ? Roblox::FindFirstChild(workspace, "ThePart3") : 0;
	const uintptr_t thePart4 = workspace ? Roblox::FindFirstChild(workspace, "ThePart4") : 0;

	Helper::DoBasicScan(BasicScanConfig<bool>(
		"Massless",
		"BasePart",
		{ thePart, thePart2, thePart3, thePart4 },
		{ true, false, true, true }
	));

	Helper::DoBasicScan(BasicScanConfig<bool>(
		"CastShadow",
		"BasePart",
		{ thePart, thePart2, thePart3, thePart4 },
		{ true, false, true, false }
	));

	Helper::DoBasicScan(BasicScanConfig<bool>(
		"Locked",
		"BasePart",
		{ thePart, thePart2, thePart3, thePart4 },
		{ false, true, false, true }
	));

	Helper::DoBasicScan(BasicScanConfig<float>(
		"Reflectance",
		"BasePart",
		{ thePart },
		{ 0.832f }
	));

	const uintptr_t value = workspace ? Roblox::FindFirstChild(workspace, "Value") : 0;
	Helper::DoBasicScan(BasicScanConfig<string>(
		"Value",
		"Misc",
		{ value },
		{ "Value :3" }
	));

	const uintptr_t model = workspace ? Roblox::FindFirstChild(workspace, "Model") : 0;
	const uintptr_t part0 = Roblox::GetFirstChild(model);
	if (model && part0) {
		Helper::DoBasicScan(BasicScanConfig<uintptr_t>(
			"PrimaryPart",
			"Model",
			{ model },
			{ part0 }
		));
	}
	else {
		Logger::Log(Logger::Level::Warning, "Model or first child missing; skipping Model::PrimaryPart scan.");
		addZero("PrimaryPart", "Model", "unsigned __int64");
	}

	Helper::DoBasicScan(BasicScanConfig<float>(
		"Scale",
		"Model",
		{ model },
		{ 1.622f }
	));

	const uintptr_t specialMesh = workspace ? Roblox::FindFirstChild(workspace, "Mesh") : 0;

	Helper::DoBasicScan(BasicScanConfig<Vector3>(
		"Scale",
		"SpecialMesh",
		{ specialMesh },
		{ Vector3(17.2f, 13.f, 23.f) }
	));

	Helper::DoBasicScan(BasicScanConfig<string>(
		"MeshId",
		"SpecialMesh",
		{ specialMesh },
		{ "rbxassetid://5281167063" }
	));

	const uintptr_t attachment = workspace ? Roblox::FindFirstChild(workspace, "Attachment") : 0;

	Helper::DoBasicScan(BasicScanConfig<Vector3>(
		"Position",
		"Attachment",
		{ attachment },
		{ Vector3(12.23f, 24.23f, 1.23f) }
	));

	const uintptr_t weldFolder = workspace ? Roblox::FindFirstChild(workspace, "Welds") : 0;
	const uintptr_t weldPart1 = weldFolder ? Roblox::FindFirstChild(weldFolder, "Part1") : 0;
	const uintptr_t weldPart2 = weldFolder ? Roblox::FindFirstChild(weldFolder, "Part2") : 0;
	const uintptr_t weld = weldFolder ? Roblox::FindFirstChild(weldFolder, "Weld") : 0;
	const uintptr_t weldConstraint = weldFolder ? Roblox::FindFirstChild(weldFolder, "WeldConstraint") : 0;

	Helper::DoBasicScan(BasicScanConfig<uintptr_t>(
		"Part0",
		"JointInstance",
		{ weld },
		{ weldPart1 }
	));

	Helper::DoBasicScan(BasicScanConfig<uintptr_t>(
		"Part1",
		"JointInstance",
		{ weld },
		{ weldPart2 }
	));

	Helper::DoBasicScan(BasicScanConfig<uintptr_t>(
		"Part0",
		"WeldConstraint",
		{ weldConstraint },
		{ weldPart1 }
	));

	Helper::DoBasicScan(BasicScanConfig<uintptr_t>(
		"Part1",
		"WeldConstraint",
		{ weldConstraint },
		{ weldPart2 }
	));

	const uintptr_t union2 = workspace ? Roblox::FindFirstChild(workspace, "Union2") : 0;
	Helper::DoBasicScan(BasicScanConfig<string>(
		"AssetId",
		"UnionOperation",
		{ union2 },
		{ "https://www.roblox.com//asset/?id=83292086558510" }
	));
}
