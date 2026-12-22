#include "../globals.h"

void Dump::Camera() {
	auto addZero = [](const string& name, const string& category, const string& type) {
		Globals::offsets.add(name, category, 0, type);
	};

	const uintptr_t workspace = Roblox::FindFirstChild(Globals::dataModel, "Workspace");
	const uintptr_t currentCamera = workspace ? Roblox::FindFirstChild(workspace, "Camera") : 0;
	const uintptr_t players = Roblox::FindFirstChild(Globals::dataModel, "Players");
	const uintptr_t localPlayer = Roblox::GetFirstChild(players);

	if (workspace && currentCamera) {
		Helper::DoBasicScan(BasicScanConfig<uintptr_t>(
			"CurrentCamera",
			"Workspace",
			{ workspace },
			{ currentCamera }
		));
	}
	else {
		Logger::Log(Logger::Level::Warning, "Workspace or Camera missing; skipping Workspace::CurrentCamera scan.");
		addZero("CurrentCamera", "Workspace", "unsigned __int64");
	}

	// ---------------------------------------------------------------------
	// Camera::Rotation (Matrix3x3) and derived Camera::Position
	// ---------------------------------------------------------------------
	uintptr_t camRotOffset = 0;
	if (currentCamera) {
		for (uintptr_t offset = 0; offset < 0x2000; offset += sizeof(float)) {
			const Matrix3x3 rotation = Mem::Read<Matrix3x3>(currentCamera + offset);
			const Vector3 rotationVector = rotation.MatrixToEulerAngles();
			if (!std::isfinite(rotationVector.x) || !std::isfinite(rotationVector.y) || !std::isfinite(rotationVector.z)) continue;

			if (std::abs(rotationVector.x - 15.0f) <= 0.1f) {
				camRotOffset = offset;
				break;
			}
		}
	}

	if (camRotOffset) {
		Globals::offsets.add("Rotation", "Camera", camRotOffset, "Matrix3x3");
		const uintptr_t positionOffset = camRotOffset + 0x24;
		const Vector3 position = Mem::Read<Vector3>(currentCamera + positionOffset);
		const bool plausible =
			std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z) &&
			std::fabs(position.x) <= 1e5f && std::fabs(position.y) <= 1e5f && std::fabs(position.z) <= 1e5f &&
			(position.x != 0.0f || position.y != 0.0f || position.z != 0.0f);
		if (plausible) {
			Globals::offsets.add("Position", "Camera", positionOffset, "Vector3");
		}
		else {
			Logger::Log(Logger::Level::Warning, "Camera::Rotation found but derived Camera::Position is not plausible.");
			addZero("Position", "Camera", "Vector3");
		}
	}
	else {
		Logger::Log(Logger::Level::Warning, "Failed to locate Camera::Rotation.");
		addZero("Rotation", "Camera", "Matrix3x3");
		Logger::Log(Logger::Level::Warning, "Camera::Rotation missing; skipping derived Camera::Position.");
		addZero("Position", "Camera", "Vector3");
	}

	// ---------------------------------------------------------------------
	// Character / Humanoid
	// ---------------------------------------------------------------------
	uintptr_t humanoid = 0;
	if (workspace && localPlayer) {
		const string characterName = Roblox::GetName(localPlayer);
		if (!characterName.empty() && characterName != "invalid_str") {
			const uintptr_t character = Roblox::FindFirstChild(workspace, characterName);
			if (character) {
				humanoid = Roblox::FindFirstChild(character, "Humanoid");
			}
		}
	}

	if (currentCamera && humanoid) {
		Helper::DoBasicScan(BasicScanConfig<uintptr_t>(
			"CameraSubject",
			"Camera",
			{ currentCamera },
			{ humanoid }
		));
	}
	else {
		Logger::Log(Logger::Level::Warning, "Camera or local Humanoid missing; skipping Camera::CameraSubject scan.");
		addZero("CameraSubject", "Camera", "unsigned __int64");
	}

	if (currentCamera) {
		Helper::DoBasicScan(BasicScanConfig<float>(
			"FieldOfView",
			"Camera",
			{ currentCamera },
			{ 1.3166f }
		));

		const float imagePlaneDepth = 1.0f / (2.0f * tanf(1.3166f / 2.0f));
		Helper::DoBasicScan(BasicScanConfig<float>(
			"ImagePlaneDepth",
			"Camera",
			{ currentCamera },
			{ imagePlaneDepth }
		));

		Helper::DoBasicScan(BasicScanConfig<__int32>(
			"CameraType",
			"Camera",
			{ currentCamera },
			{ 5 },
			0x100
		));
	}
	else {
		addZero("FieldOfView", "Camera", "float");
		addZero("ImagePlaneDepth", "Camera", "float");
		addZero("CameraType", "Camera", "int");
	}

	// ---------------------------------------------------------------------
	// Player camera zoom / mode
	// ---------------------------------------------------------------------
	if (localPlayer) {
		const Voidnfc::Offset zoomMinDistance = Helper::DoBasicScan(BasicScanConfig<float>(
			"MinZoomDistance",
			"Player",
			{ localPlayer },
			{ 0.528f }
		));

		Helper::DoBasicScan(BasicScanConfig<float>(
			"MaxZoomDistance",
			"Player",
			{ localPlayer },
			{ 128.f }
		));

		if (zoomMinDistance.value) {
			Helper::DoBasicScan(BasicScanConfig<__int32>(
				"CameraMode",
				"Player",
				{ localPlayer },
				{ 0 },
				zoomMinDistance.value
			));
		}
		else {
			Logger::Log(Logger::Level::Warning, "MinZoomDistance missing; skipping Player::CameraMode scan.");
			addZero("CameraMode", "Player", "int");
		}
	}
	else {
		Logger::Log(Logger::Level::Warning, "localPlayer missing; skipping Player camera offset scans.");
		addZero("MinZoomDistance", "Player", "float");
		addZero("MaxZoomDistance", "Player", "float");
		addZero("CameraMode", "Player", "int");
	}

	// ---------------------------------------------------------------------
	// Viewport
	// ---------------------------------------------------------------------
	Globals::UpdateResolution();

	if (currentCamera) {
		Helper::DoBasicScan(BasicScanConfig<int16_t>(
			"Viewport",
			"Camera",
			{ currentCamera },
			{ static_cast<int16_t>(Globals::windowWidth) }
		));

		Helper::DoBasicScan(BasicScanConfig<Vector2>(
			"ViewportSize",
			"Camera",
			{ currentCamera },
			{ Globals::windowResolution }
		));
	}
	else {
		addZero("Viewport", "Camera", "int16_t");
		addZero("ViewportSize", "Camera", "Vector2");
	}
}
