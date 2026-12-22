#include "../globals.h"

void Dump::Workspace() {
	uintptr_t workspace = Roblox::FindFirstChild(Globals::dataModel, "Workspace");
	if (!workspace) {
		Logger::Log(Logger::Level::Error, "Dump::Workspace skipped: Workspace missing.");
		return;
	}

	auto addZero = [](const string& name, const string& category, const string& type = "unknown") {
		Globals::offsets.add(name, category, 0, type);
	};

	auto childName = [](uintptr_t parent, const char* folderName) -> string {
		if (!Mem::IsValid(parent)) return "";
		const uintptr_t folder = Roblox::FindFirstChild(parent, folderName);
		if (!folder) return "";
		const uintptr_t part = Roblox::GetFirstChild(folder);
		if (!part) return "";
		const string name = Roblox::GetName(part);
		return name == "invalid_str" ? "" : name;
	};

	// ---------------------------------------------------------------------
	// Workspace::World + World::Gravity
	// ---------------------------------------------------------------------
	uintptr_t pointer2Offset = 0;
	uintptr_t realGravityOffset = 0;

	auto tryWorldOffset = [&](uintptr_t offset) -> bool {
		const uintptr_t worldCandidate = Mem::Read<uintptr_t>(workspace + offset);
		if (!Mem::IsValid(worldCandidate)) return false;

		for (uintptr_t i = 0; i < 0x400; i += sizeof(float)) {
			const float gravity = Mem::Read<float>(worldCandidate + i);
			if (std::abs(gravity - 165.231f) <= 0.001f) {
				pointer2Offset = offset;
				realGravityOffset = i;
				return true;
			}
		}
		return false;
	};

	if (!tryWorldOffset(0x430)) {
		for (uintptr_t offset = 0x40; offset < 0x1000; offset += sizeof(uintptr_t)) {
			if (offset == 0x430) continue;
			if (tryWorldOffset(offset)) break;
		}
	}

	if (pointer2Offset && realGravityOffset) {
		Globals::offsets.add("World", "Workspace", pointer2Offset, "unsigned __int64");
		Globals::offsets.add("Gravity", "World", realGravityOffset, "float");
	}
	else {
		Logger::Log(Logger::Level::Warning, "Failed to locate Workspace::World / World::Gravity.");
		addZero("World", "Workspace", "unsigned __int64");
		addZero("Gravity", "World", "float");
	}

	const uintptr_t world = pointer2Offset ? Mem::Read<uintptr_t>(workspace + pointer2Offset) : 0;
	if (!Mem::IsValid(world)) {
		Logger::Log(Logger::Level::Warning, "World pointer invalid; skipping remaining World scans.");
	}

	// ---------------------------------------------------------------------
	// World fields
	// ---------------------------------------------------------------------
	if (Mem::IsValid(world)) {
		Helper::DoBasicScan(BasicScanConfig<float>(
			"worldStepsPerSec",
			"World",
			{ world },
			{ 240.f },
			0x600
		));

		Helper::DoBasicScan(BasicScanConfig<float>(
			"FallenPartsDestroyHeight",
			"World",
			{ world },
			{ -231.232f }
		));
	}
	else {
		addZero("worldStepsPerSec", "World", "float");
		addZero("FallenPartsDestroyHeight", "World", "float");
	}

	Helper::DoBasicScan(BasicScanConfig<float>(
		"ReadOnlyGravity",
		"Workspace",
		{ workspace },
		{ 165.231f }
	));

	// ---------------------------------------------------------------------
	// DistributedGameTime
	// ---------------------------------------------------------------------
	const string gameTimeString = childName(workspace, "GameTime");
	double realGameTime = 0.0;
	if (!gameTimeString.empty() && Helper::TryParseDouble(gameTimeString, realGameTime)) {
		Helper::DoBasicScan(BasicScanConfig<double>(
			"DistributedGameTime",
			"Workspace",
			{ workspace },
			{ realGameTime },
			0x0, 0x1000, 0x1, false, 2.f
		));
	}
	else {
		Logger::Log(Logger::Level::Warning, "GameTime folder/part missing or non-numeric.");
		addZero("DistributedGameTime", "Workspace", "double");
	}

	// ---------------------------------------------------------------------
	// AirProperties + GlobalWind
	// ---------------------------------------------------------------------
	uintptr_t airOffset = 0;
	uintptr_t airDensityOffset = 0;

	if (Mem::IsValid(world)) {
		auto tryAirOffset = [&](uintptr_t offset) -> bool {
			const uintptr_t airCandidate = Mem::Read<uintptr_t>(world + offset);
			if (!Mem::IsValid(airCandidate)) return false;

			for (uintptr_t j = 0x8; j < 0x100; j += sizeof(float)) {
				const float airDensity = Mem::Read<float>(airCandidate + j);
				if (std::abs(airDensity - 0.201f) <= 0.001f) {
					airOffset = offset;
					airDensityOffset = j;
					return true;
				}
			}
			return false;
		};

		if (!tryAirOffset(0x2b0)) {
			for (uintptr_t i = 0x50; i < 0x400; i += sizeof(uintptr_t)) {
				if (i == 0x2b0) continue;
				if (tryAirOffset(i)) break;
			}
		}
	}

	if (airOffset && airDensityOffset) {
		Globals::offsets.add("AirProperties", "World", airOffset, "unsigned __int64");
		Globals::offsets.add("AirDensity", "AirProperties", airDensityOffset, "float");
	}
	else {
		Logger::Log(Logger::Level::Warning, "Failed to locate World::AirProperties / AirDensity.");
		addZero("AirProperties", "World", "unsigned __int64");
		addZero("AirDensity", "AirProperties", "float");
	}

	const uintptr_t air = airOffset ? Mem::Read<uintptr_t>(world + airOffset) : 0;
	if (Mem::IsValid(air)) {
		Helper::DoBasicScan(BasicScanConfig<Vector3>(
			"GlobalWind",
			"AirProperties",
			{ air },
			{ Vector3(154.632f, 155.632f, 156.632f) }
		));
	}
	else {
		Logger::Log(Logger::Level::Warning, "AirProperties pointer invalid; skipping GlobalWind.");
		addZero("GlobalWind", "AirProperties", "Vector3");
	}

	// ---------------------------------------------------------------------
	// Primitives + PrimitiveCount
	// ---------------------------------------------------------------------
	int primCount = 0;
	bool hasPrimCount = false;
	{
		const string value = childName(workspace, "PrimCount");
		hasPrimCount = !value.empty() && Helper::TryParseInt(value, primCount);
	}
	int allPrimCount = 0;
	bool hasAllPrimCount = false;
	{
		const string value = childName(workspace, "AllPrimCount");
		hasAllPrimCount = !value.empty() && Helper::TryParseInt(value, allPrimCount);
	}

	uintptr_t primitivesPointer2Offset = 0;
	if (Mem::IsValid(world) && hasPrimCount) {
		auto tryPrimitivesOffset = [&](uintptr_t offset) -> bool {
			const uintptr_t arrayPtr = Mem::Read<uintptr_t>(world + offset);
			if (!Mem::IsValid(arrayPtr)) return false;

			int totalPrims = 0;
			size_t entries = 0;
			for (; entries < 8192; entries++) {
				const uintptr_t primitive = Mem::Read<uintptr_t>(arrayPtr + entries * sizeof(uintptr_t));
				if (!primitive || !Mem::IsValid(primitive)) break;

				if (Mem::Read<int>(primitive + 0x8) == 0x6) {
					totalPrims++;
				}
			}

			if (entries > 0 && totalPrims == primCount) {
				primitivesPointer2Offset = offset;
				return true;
			}
			return false;
		};

		if (!tryPrimitivesOffset(0x320)) {
			for (uintptr_t off = 0x100; off < 0x800; off += sizeof(uintptr_t)) {
				if (off == 0x320) continue;
				if (tryPrimitivesOffset(off)) break;
			}
		}
	}

	if (primitivesPointer2Offset) {
		Globals::offsets.add("Primitives", "World", primitivesPointer2Offset, "unsigned __int64");
	}
	else {
		Logger::Log(Logger::Level::Warning, "Failed to locate World::Primitives array pointer.");
		addZero("Primitives", "World", "unsigned __int64");
	}

	if (hasAllPrimCount) {
		Helper::DoBasicScan(BasicScanConfig<int>(
			"PrimitiveCount",
			"DataModel",
			{ Globals::dataModel },
			{ allPrimCount }
		));
	}
	else {
		Logger::Log(Logger::Level::Warning, "AllPrimCount folder/part missing or non-numeric.");
		addZero("PrimitiveCount", "DataModel", "int");
	}

	// ---------------------------------------------------------------------
	// Terrain
	// ---------------------------------------------------------------------
	const uintptr_t terrain = Roblox::FindFirstChild(workspace, "Terrain");
	if (Mem::IsValid(terrain)) {
		Helper::DoBasicScan(BasicScanConfig<float>(
			"GrassLength",
			"Terrain",
			{ terrain },
			{ 0.723f }
		));

		Helper::DoBasicScan(BasicScanConfig<float>(
			"WaterReflectance",
			"Terrain",
			{ terrain },
			{ 0.652f }
		));

		Helper::DoBasicScan(BasicScanConfig<float>(
			"WaterTransparency",
			"Terrain",
			{ terrain },
			{ 0.323f }
		));

		Helper::DoBasicScan(BasicScanConfig<float>(
			"WaterWaveSize",
			"Terrain",
			{ terrain },
			{ 0.123f }
		));

		Helper::DoBasicScan(BasicScanConfig<float>(
			"WaterWaveSpeed",
			"Terrain",
			{ terrain },
			{ 35.234f }
		));

		Helper::DoBasicScan(BasicScanConfig<Color3>(
			"WaterColor",
			"Terrain",
			{ terrain },
			{ Color3(0.047f, 0.329f, 0.361f) }
		));
	}
	else {
		Logger::Log(Logger::Level::Warning, "Terrain missing; skipping Terrain property scans.");
		addZero("GrassLength", "Terrain", "float");
		addZero("WaterReflectance", "Terrain", "float");
		addZero("WaterTransparency", "Terrain", "float");
		addZero("WaterWaveSize", "Terrain", "float");
		addZero("WaterWaveSpeed", "Terrain", "float");
		addZero("WaterColor", "Terrain", "Color3");
	}

	uintptr_t materialColorsOffset = 0;
	if (Mem::IsValid(terrain)) {
		for (uintptr_t i = 0; i < 0x1000; i += sizeof(uintptr_t)) {
			const uintptr_t colors = Mem::Read<uintptr_t>(terrain + i);
			if (!Mem::IsValid(colors)) continue;

			bool found = false;
			for (uintptr_t j = 0x10; j < 0x50; j++) {
				const ColorUint_8 color = Mem::Read<ColorUint_8>(colors + j);
				if (color == ColorUint_8(80, 84, 84)) {
					materialColorsOffset = i;
					found = true;
					break;
				}
			}
			if (found) break;
		}
	}

	const vector<pair<string, ColorUint_8>> materials = {
		{"Asphalt", ColorUint_8(80, 84, 84)},
		{"Basalt", ColorUint_8(75, 74, 74)},
		{"Brick", ColorUint_8(138, 97, 73)},
		{"Cobblestone", ColorUint_8(134, 134, 118)},
		{"Concrete", ColorUint_8(152, 152, 152)},
		{"CrackedLava", ColorUint_8(255, 24, 67)},
		{"Glacier", ColorUint_8(221, 228, 229)},
		{"Grass", ColorUint_8(111, 126, 62)},
		{"Ground", ColorUint_8(140, 130, 104)},
		{"Ice", ColorUint_8(204, 210, 223)},
		{"LeafyGrass", ColorUint_8(106, 134, 64)},
		{"Limestone", ColorUint_8(255, 243, 192)},
		{"Mud", ColorUint_8(121, 112, 98)},
		{"Pavement", ColorUint_8(143, 144, 135)},
		{"Rock", ColorUint_8(99, 100, 102)},
		{"Salt", ColorUint_8(255, 255, 254)},
		{"Sand", ColorUint_8(207, 203, 167)},
		{"Sandstone", ColorUint_8(148, 124, 95)},
		{"Slate", ColorUint_8(88, 89, 86)},
		{"Snow", ColorUint_8(235, 253, 255)},
		{"WoodPlanks", ColorUint_8(172, 148, 108)}
	};

	const uintptr_t materialColors = materialColorsOffset ? Mem::Read<uintptr_t>(terrain + materialColorsOffset) : 0;
	if (materialColorsOffset && Mem::IsValid(materialColors)) {
		Globals::offsets.add("MaterialColors", "Terrain", materialColorsOffset, "unsigned __int64");
		for (const auto& [materialName, materialColor] : materials) {
			Helper::DoBasicScan(BasicScanConfig<ColorUint_8>(
				materialName,
				"MaterialColors",
				{ materialColors },
				{ materialColor }
			));
		}
	}
	else {
		Logger::Log(Logger::Level::Warning, "Terrain MaterialColors not found; skipping material color scans.");
		addZero("MaterialColors", "Terrain", "unsigned __int64");
		for (const auto& [materialName, materialColor] : materials) {
			addZero(materialName, "MaterialColors", "ColorUint_8");
		}
	}

	// ---------------------------------------------------------------------
	// Sound
	// ---------------------------------------------------------------------
	const uintptr_t sound = Roblox::FindFirstChild(workspace, "Sound");

	Helper::DoBasicScan(BasicScanConfig<string>(
		"SoundId",
		"Sound",
		{ sound },
		{ "rbxassetid://skibidi" }
	));

	Helper::DoBasicScan(BasicScanConfig<float>(
		"RollOffMaxDistance",
		"Sound",
		{ sound },
		{ 2312.321f }
	));

	Helper::DoBasicScan(BasicScanConfig<float>(
		"RollOffMinDistance",
		"Sound",
		{ sound },
		{ 2423.213f }
	));

	Helper::DoBasicScan(BasicScanConfig<float>(
		"PlaybackSpeed",
		"Sound",
		{ sound },
		{ 1.237f }
	));

	Helper::DoBasicScan(BasicScanConfig<float>(
		"Volume",
		"Sound",
		{ sound },
		{ 0.523f }
	));

	const uintptr_t soundGroup = Roblox::FindFirstChild(workspace, "SoundGroup");

	Helper::DoBasicScan(BasicScanConfig<uintptr_t>(
		"SoundGroup",
		"Sound",
		{ sound },
		{ soundGroup }
	));

	const uintptr_t sound2 = Roblox::FindFirstChild(workspace, "Sound2");
	const uintptr_t sound3 = Roblox::FindFirstChild(workspace, "Sound3");
	const uintptr_t sound4 = Roblox::FindFirstChild(workspace, "Sound4");

	Helper::DoBasicScan(BasicScanConfig<bool>(
		"IsPlaying",
		"Sound",
		{ sound, sound2, sound3, sound4 },
		{ false, true, false, true }
	));

	Helper::DoBasicScan(BasicScanConfig<bool>(
		"Looped",
		"Sound",
		{ sound, sound2, sound3, sound4 },
		{ false, true, true, false }
	));

	// ---------------------------------------------------------------------
	// SpawnLocation
	// ---------------------------------------------------------------------
	const uintptr_t spawnLocation = Roblox::FindFirstChild(workspace, "SpawnLocation");
	const uintptr_t spawnLocation2 = Roblox::FindFirstChild(workspace, "SpawnLocation2");
	const uintptr_t spawnLocation3 = Roblox::FindFirstChild(workspace, "SpawnLocation3");

	Helper::DoBasicScan(BasicScanConfig<bool>(
		"AllowTeamChangeOnTouch",
		"SpawnLocation",
		{ spawnLocation, spawnLocation2, spawnLocation3 },
		{ true, true, false }
	));

	Helper::DoBasicScan(BasicScanConfig<bool>(
		"Enabled",
		"SpawnLocation",
		{ spawnLocation, spawnLocation2, spawnLocation3 },
		{ true, false, true }
	));

	Helper::DoBasicScan(BasicScanConfig<bool>(
		"Neutral",
		"SpawnLocation",
		{ spawnLocation, spawnLocation2, spawnLocation3 },
		{ false, true, false }
	));

	Helper::DoBasicScan(BasicScanConfig<int>(
		"ForcefieldDuration",
		"SpawnLocation",
		{ spawnLocation, spawnLocation2 },
		{ 4345, 4350 }
	));

	Helper::DoBasicScan(BasicScanConfig<int>(
		"TeamColor",
		"SpawnLocation",
		{ spawnLocation, spawnLocation2 },
		{ 307, 315 }
	));

	// ---------------------------------------------------------------------
	// SurfaceAppearance
	// ---------------------------------------------------------------------
	const uintptr_t surfaceAppearance = Roblox::FindFirstChild(workspace, "SurfaceAppearance");
	const uintptr_t surfaceAppearance2 = Roblox::FindFirstChild(workspace, "SurfaceAppearance2");
	const uintptr_t surfaceAppearance3 = Roblox::FindFirstChild(workspace, "SurfaceAppearance3");

	Helper::DoBasicScan(BasicScanConfig<int>(
		"AlphaMode",
		"SurfaceAppearance",
		{ surfaceAppearance, surfaceAppearance2, surfaceAppearance3 },
		{ 0, 2, 1 }
	));

	Helper::DoBasicScan(BasicScanConfig<Color3>(
		"Color",
		"SurfaceAppearance",
		{ surfaceAppearance },
		{ Color3(45, 172, 102) }
	));

	Helper::DoBasicScan(BasicScanConfig<string>(
		"ColorMap",
		"SurfaceAppearance",
		{ surfaceAppearance },
		{ "rbxassetid://73879578225090" }
	));

	Helper::DoBasicScan(BasicScanConfig<string>(
		"EmissiveMaskContent",
		"SurfaceAppearance",
		{ surfaceAppearance },
		{ "rbxassetid://73879578225091" }
	));

	Helper::DoBasicScan(BasicScanConfig<float>(
		"EmissiveStrength",
		"SurfaceAppearance",
		{ surfaceAppearance },
		{ 3.532f }
	));

	Helper::DoBasicScan(BasicScanConfig<Color3>(
		"EmissiveTint",
		"SurfaceAppearance",
		{ surfaceAppearance },
		{ Color3(18, 100, 231) }
	));

	Helper::DoBasicScan(BasicScanConfig<string>(
		"MetalnessMap",
		"SurfaceAppearance",
		{ surfaceAppearance },
		{ "rbxassetid://73879578225092" }
	));

	Helper::DoBasicScan(BasicScanConfig<string>(
		"NormalMap",
		"SurfaceAppearance",
		{ surfaceAppearance },
		{ "rbxassetid://73879578225093" }
	));

	Helper::DoBasicScan(BasicScanConfig<string>(
		"RoughnessMap",
		"SurfaceAppearance",
		{ surfaceAppearance },
		{ "rbxassetid://73879578225094" }
	));

	// ---------------------------------------------------------------------
	// ParticleEmitter
	// ---------------------------------------------------------------------
	const uintptr_t particleEmitter = Roblox::FindFirstChild(workspace, "ParticleEmitter");

	Helper::DoBasicScan(BasicScanConfig<float>("Brightness", "ParticleEmitter", { particleEmitter }, { 1.993f }));
	Helper::DoBasicScan(BasicScanConfig<float>("LightEmission", "ParticleEmitter", { particleEmitter }, { 0.872f }));
	Helper::DoBasicScan(BasicScanConfig<float>("LightInfluence", "ParticleEmitter", { particleEmitter }, { 1.332f }));
	Helper::DoBasicScan(BasicScanConfig<string>("Texture", "ParticleEmitter", { particleEmitter }, { "rbxasset://textures/particles/sparkles_main.dds" }));
	Helper::DoBasicScan(BasicScanConfig<float>("ZOffset", "ParticleEmitter", { particleEmitter }, { 832.235f }));
	Helper::DoBasicScan(BasicScanConfig<Vector2>("Lifetime", "ParticleEmitter", { particleEmitter }, { Vector2(5.32f, 10.88f) }));
	Helper::DoBasicScan(BasicScanConfig<float>("Rate", "ParticleEmitter", { particleEmitter }, { 33.884f }));
	Helper::DoBasicScan(BasicScanConfig<float>("Rotation", "ParticleEmitter", { particleEmitter }, { 88.243f }));
	Helper::DoBasicScan(BasicScanConfig<float>("RotSpeed", "ParticleEmitter", { particleEmitter }, { 23.856f }));
	Helper::DoBasicScan(BasicScanConfig<float>("Speed", "ParticleEmitter", { particleEmitter }, { 2.123f }));
	Helper::DoBasicScan(BasicScanConfig<Vector2>("SpreadAngle", "ParticleEmitter", { particleEmitter }, { Vector2(4.233f, 8.354f) }));
	Helper::DoBasicScan(BasicScanConfig<Vector3>("Acceleration", "ParticleEmitter", { particleEmitter }, { Vector3(90.394f, 32.234f, 12.857f) }));
	Helper::DoBasicScan(BasicScanConfig<float>("Drag", "ParticleEmitter", { particleEmitter }, { 0.376f }));
	Helper::DoBasicScan(BasicScanConfig<float>("TimeScale", "ParticleEmitter", { particleEmitter }, { 0.728f }));
	Helper::DoBasicScan(BasicScanConfig<float>("VelocityInheritance", "ParticleEmitter", { particleEmitter }, { 0.238f }));

	// ---------------------------------------------------------------------
	// Beam
	// ---------------------------------------------------------------------
	const uintptr_t beam = Roblox::FindFirstChild(workspace, "Beam");
	const uintptr_t beamAttach1 = Roblox::FindFirstChild(workspace, "BeamAttach1");
	const uintptr_t beamAttach2 = Roblox::FindFirstChild(workspace, "BeamAttach2");

	Helper::DoBasicScan(BasicScanConfig<float>("Brightness", "Beam", { beam }, { 1.775f }));
	Helper::DoBasicScan(BasicScanConfig<float>("LightEmission", "Beam", { beam }, { 0.392f }));
	Helper::DoBasicScan(BasicScanConfig<float>("LightInfluence", "Beam", { beam }, { 0.745f }));
	Helper::DoBasicScan(BasicScanConfig<string>("Texture", "Beam", { beam }, { "rbxassetid://73879578225090" }));
	Helper::DoBasicScan(BasicScanConfig<float>("TextureLength", "Beam", { beam }, { 1.625f }));
	Helper::DoBasicScan(BasicScanConfig<float>("TextureSpeed", "Beam", { beam }, { 0.642f }));
	Helper::DoBasicScan(BasicScanConfig<float>("ZOffset", "Beam", { beam }, { 0.975f }));

	Helper::DoBasicScan(BasicScanConfig<uintptr_t>("Attachment0", "Beam", { beam }, { beamAttach1 }));
	Helper::DoBasicScan(BasicScanConfig<uintptr_t>("Attachment1", "Beam", { beam }, { beamAttach2 }));

	Helper::DoBasicScan(BasicScanConfig<float>("CurveSize0", "Beam", { beam }, { 3.324f }));
	Helper::DoBasicScan(BasicScanConfig<float>("CurveSize1", "Beam", { beam }, { 7.885f }));
	Helper::DoBasicScan(BasicScanConfig<float>("Width0", "Beam", { beam }, { 0.328f }));
	Helper::DoBasicScan(BasicScanConfig<float>("Width1", "Beam", { beam }, { 5.775f }));
}
