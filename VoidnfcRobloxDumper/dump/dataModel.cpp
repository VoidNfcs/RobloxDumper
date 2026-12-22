#include "../globals.h"
#include <regex>

void Dump::DataModel() {
	auto addZero = [](const string& name, const string& category, const string& type) {
		Globals::offsets.add(name, category, 0, type);
	};

	if (!Mem::IsValid(Globals::dataModel)) {
		Logger::Log(Logger::Level::Error, "Dump::DataModel skipped: invalid DataModel.");
		return;
	}

	Helper::DoBasicScan(BasicScanConfig<uintptr_t>(
		"PlaceId",
		"DataModel",
		{ Globals::dataModel },
		{ DumperConfig::placeId }
	));

	Helper::DoBasicScan(BasicScanConfig<uintptr_t>(
		"GameId",
		"DataModel",
		{ Globals::dataModel },
		{ DumperConfig::gameId }
	));

	Helper::DoBasicScan(BasicScanConfig<uintptr_t>(
		"CreatorId",
		"DataModel",
		{ Globals::dataModel },
		{ DumperConfig::creatorId }
	));

	// GameLoaded: the legacy int-31 heuristic only produced spurious matches
	// (0x5e8/0x608/0x628/0x848/0x891), and the clue field at +0x670 reads 0 on
	// this loaded place with no validated boolean elsewhere. Keep the offset
	// present for consumers without emitting a known-bogus value.
	Logger::Log(Logger::Level::Info, "DataModel::GameLoaded: no live-verifiable loaded flag on this client (+0x670 reads 0); emitting compatibility 0.");
	addZero("GameLoaded", "DataModel", "bool");

	uintptr_t workspace = Roblox::FindFirstChild(Globals::dataModel, "Workspace");
	if (workspace) {
		Helper::DoBasicScan(BasicScanConfig<uintptr_t>(
			"Workspace",
			"DataModel",
			{ Globals::dataModel },
			{ workspace }
		));
	}
	else {
		Logger::Log(Logger::Level::Warning, "Workspace child not found in DataModel.");
		addZero("Workspace", "DataModel", "unsigned __int64");
	}

	uintptr_t jobIdFolder = workspace ? Roblox::FindFirstChild(workspace, "GetAJob") : 0;
	uintptr_t jobIdPart = jobIdFolder ? Roblox::GetFirstChild(jobIdFolder) : 0;
	string jobId = jobIdPart ? Roblox::GetName(jobIdPart) : "";
	if (!jobId.empty() && jobId != "invalid_str") {
		Helper::DoBasicScan(BasicScanConfig<string>(
			"JobId",
			"DataModel",
			{ Globals::dataModel },
			{ jobId },
			0x0, 0x2000
		));
	}
	else {
		Logger::Log(Logger::Level::Warning, "GetAJob child not found; unable to scan DataModel::JobId.");
		addZero("JobId", "DataModel", "string");
	}

	uintptr_t childrenStart = Globals::offsets.get("ChildrenStart", "Instance").value;
	uintptr_t scriptContext = Roblox::FindFirstChild(Globals::dataModel, "Script Context");
	uintptr_t childrenPtr = 0;
	if (childrenStart) {
		const uintptr_t childrenWrapper = Mem::Read<uintptr_t>(Globals::dataModel + childrenStart);
		if (Mem::IsValid(childrenWrapper)) {
			childrenPtr = Mem::Read<uintptr_t>(childrenWrapper);
		}
	}

	if (Mem::IsValid(childrenPtr) && scriptContext) {
		Helper::DoBasicScan(BasicScanConfig<uintptr_t>(
			"ScriptContext",
			"DataModel",
			{ childrenPtr },
			{ scriptContext },
			0x0, 0x10000
		));
	}
	else {
		Logger::Log(Logger::Level::Warning, "Unable to scan DataModel::ScriptContext (children list or Script Context missing).");
		addZero("ScriptContext", "DataModel", "unsigned __int64");
	}

	uintptr_t placeVersionFolder = workspace ? Roblox::FindFirstChild(workspace, "PlaceVersion") : 0;
	uintptr_t placeVersionPart = placeVersionFolder ? Roblox::GetFirstChild(placeVersionFolder) : 0;
	int expectedVersion = 0;
	if (placeVersionPart && Helper::TryParseInt(Roblox::GetName(placeVersionPart), expectedVersion)) {
		Helper::DoBasicScan(BasicScanConfig<int>(
			"PlaceVersion",
			"DataModel",
			{ Globals::dataModel },
			{ expectedVersion }
		));
	}
	else {
		Logger::Log(Logger::Level::Warning, "PlaceVersion folder/part missing or non-numeric.");
		addZero("PlaceVersion", "DataModel", "int");
	}

	// ---------------------------------------------------------------------
	// Heartbeat job + FPS
	// ---------------------------------------------------------------------
	uintptr_t runService = Roblox::FindFirstChild(Globals::dataModel, "Run Service");
	uintptr_t heartbeatJobOffset = 0;
	uintptr_t heartbeatFpsOffset = 0;

	if (runService) {
		auto tryHeartbeat = [&](uintptr_t offset) -> bool {
			const uintptr_t job = Mem::Read<uintptr_t>(runService + offset);
			if (!Mem::IsValid(job)) return false;

			const string jobName = Mem::ReadString(job + 0x18);
			if (jobName != "Heartbeat") return false;

			uintptr_t bestOffset = 0;
			double bestDiff = 1e9;
			for (uintptr_t fp = 0xa0; fp < 0x160; fp += sizeof(double)) {
				const double dt = Mem::Read<double>(job + fp);
				if (!(dt > 0.0001) || dt > 0.05) continue;
				const double fps = 1.0 / dt;
				if (fps < 20.0 || fps > 240.0) continue;
				const double diff = std::abs(fps - Globals::maxFps);
				if (diff < bestDiff) {
					bestDiff = diff;
					bestOffset = fp;
				}
			}

			if (!bestOffset) return false;
			heartbeatJobOffset = offset;
			heartbeatFpsOffset = bestOffset;
			return true;
		};

		if (!tryHeartbeat(0xd8)) {
			for (uintptr_t off = 0x40; off < 0x300; off += sizeof(uintptr_t)) {
				if (tryHeartbeat(off)) break;
			}
		}
	}

	if (heartbeatJobOffset && heartbeatFpsOffset) {
		Globals::offsets.add("HeartbeatTask", "RunService", heartbeatJobOffset, "unsigned __int64");
		Globals::offsets.add("HeartbeatFPS", "RunService", heartbeatFpsOffset, "double");
	}
	else {
		Logger::Log(Logger::Level::Warning, "Failed to locate RunService Heartbeat job/FPS.");
		addZero("HeartbeatTask", "RunService", "unsigned __int64");
		addZero("HeartbeatFPS", "RunService", "double");
	}

	// ---------------------------------------------------------------------
	// ServerIP
	// ---------------------------------------------------------------------
	{
		bool foundServerIp = false;
		static const regex serverIpPattern(R"(^((25[0-5]|2[0-4]\d|1\d\d|\d\d|\d)\.){3}(25[0-5]|2[0-4]\d|1\d\d|\d\d|\d)\|(\d{1,5})$)");
		for (int i = 0; i < 0x2000; i++) {
			const string maybeIp = Mem::ReadString(Globals::dataModel + i);
			if (maybeIp.size() < 7 || maybeIp.size() > 32) continue;
			if (regex_match(maybeIp, serverIpPattern)) {
				Globals::offsets.add("ServerIP", "DataModel", i, "string");
				foundServerIp = true;
				break;
			}
		}
		if (!foundServerIp) {
			Logger::Log(Logger::Level::Warning, "No offset found for DataModel::ServerIP");
		}
	}

	// ---------------------------------------------------------------------
	// RenderJob
	// ---------------------------------------------------------------------
	uintptr_t renderJob = 0;
	{
		uintptr_t taskScheduler = Globals::taskScheduler;
		if (!Mem::IsValid(taskScheduler)) {
			taskScheduler = Mem::Read<uintptr_t>(Globals::baseAddress + Globals::offsets.get("Pointer", "TaskScheduler").value);
		}
		const uintptr_t jobStartOffset = Globals::offsets.get("JobStart", "TaskScheduler").value;
		const uintptr_t jobEndOffset = Globals::offsets.get("JobEnd", "TaskScheduler").value;
		const uintptr_t jobNameOffset = Globals::offsets.get("JobName", "TaskScheduler").value;

		if (Mem::IsValid(taskScheduler) && jobStartOffset && jobEndOffset && jobNameOffset) {
			const uintptr_t jobStart = Mem::Read<uintptr_t>(taskScheduler + jobStartOffset);
			const uintptr_t jobEnd = Mem::Read<uintptr_t>(taskScheduler + jobEndOffset);
			if (Mem::IsValid(jobStart) && Mem::IsValid(jobEnd) && jobEnd > jobStart && (jobEnd - jobStart) <= 0x10000) {
				const size_t count = static_cast<size_t>((jobEnd - jobStart) / 0x10);
				for (size_t i = 0; i < count && i < 1024; i++) {
					const uintptr_t job = Mem::Read<uintptr_t>(jobStart + i * 0x10);
					if (!Mem::IsValid(job)) continue;
					const string jobName = Mem::ReadString(job + jobNameOffset);
					if (jobName == "RenderJob") {
						renderJob = job;
						break;
					}
				}
			}
		}
		if (!renderJob) {
			Logger::Log(Logger::Level::Warning, "Failed to find RenderJob in TaskScheduler!");
		}
	}

	uintptr_t renderViewOffset = 0;
	uintptr_t renderView = 0;
	if (renderJob) {
		renderViewOffset = Helper::DoRTTIScan(RTTIScanConfig(
			"RenderView",
			"RenderJob",
			{ renderJob },
			{ "RBX::Graphics::RenderView" },
			"unsigned __int64"
		)).value;

		if (renderViewOffset) {
			renderView = Mem::Read<uintptr_t>(renderJob + renderViewOffset);
		}

		bool rvFound = false;
		if (renderView) {
			for (int i = 0x100; i < 0x250; i++) {
				const uintptr_t ptr1 = Mem::Read<uintptr_t>(Globals::dataModel + i);
				if (!Mem::IsValid(ptr1)) continue;
				const uintptr_t ptr2 = Mem::Read<uintptr_t>(ptr1 + 0x8);
				if (!Mem::IsValid(ptr2)) continue;

				for (int j = 0x8; j < 0x50; j++) {
					const uintptr_t ptr3 = Mem::Read<uintptr_t>(ptr2 + j);
					if (ptr3 == renderView) {
						Globals::offsets.add("ToRenderView1", "DataModel", i, "unsigned __int64");
						Globals::offsets.add("ToRenderView2", "DataModel", 0x8, "unsigned __int64");
						Globals::offsets.add("ToRenderView3", "DataModel", j, "unsigned __int64");
						rvFound = true;
						break;
					}
				}
				if (rvFound) break;
			}
		}
		if (!rvFound) {
			Logger::Log(Logger::Level::Warning, "Failed to locate DataModel::ToRenderView chain.");
			addZero("ToRenderView1", "DataModel", "unsigned __int64");
			addZero("ToRenderView2", "DataModel", "unsigned __int64");
			addZero("ToRenderView3", "DataModel", "unsigned __int64");
		}
	}
	else {
		addZero("RenderView", "RenderJob", "unsigned __int64");
		addZero("ToRenderView1", "DataModel", "unsigned __int64");
		addZero("ToRenderView2", "DataModel", "unsigned __int64");
		addZero("ToRenderView3", "DataModel", "unsigned __int64");
	}

	// ---------------------------------------------------------------------
	// TaskScheduler::MaxFPS
	// ---------------------------------------------------------------------
	{
		uintptr_t targetFpsOffset = 0;
		uintptr_t taskScheduler = Globals::taskScheduler;
		if (!Mem::IsValid(taskScheduler)) {
			taskScheduler = Mem::Read<uintptr_t>(Globals::baseAddress + Globals::offsets.get("Pointer", "TaskScheduler").value);
		}
		if (Mem::IsValid(taskScheduler)) {
			auto tryFps = [&](uintptr_t off) -> bool {
				const double dt = Mem::Read<double>(taskScheduler + off);
				if (!(dt > 0.0) || dt > 0.1) return false;
				const double fps = 1.0 / dt;
				return fps >= 20.0 && fps <= 240.0 && std::abs(fps - Globals::maxFps) <= 10.0;
			};
			if (tryFps(0xb0)) {
				targetFpsOffset = 0xb0;
			}
			else {
				double bestDiff = 1e9;
				for (uintptr_t off = 0x40; off < 0x300; off += sizeof(double)) {
					const double dt = Mem::Read<double>(taskScheduler + off);
					if (!(dt > 0.0) || dt > 0.1) continue;
					const double fps = 1.0 / dt;
					if (fps < 20.0 || fps > 240.0) continue;
					const double diff = std::abs(fps - Globals::maxFps);
					if (diff < bestDiff && diff <= 10.0) {
						bestDiff = diff;
						targetFpsOffset = off;
					}
				}
			}
		}
		if (targetFpsOffset) {
			Globals::offsets.add("MaxFPS", "TaskScheduler", targetFpsOffset, "double");
		}
		else {
			Logger::Log(Logger::Level::Warning, "No offset found for TaskScheduler::MaxFPS");
			addZero("MaxFPS", "TaskScheduler", "double");
		}
	}

	// ---------------------------------------------------------------------
	// RenderJob -> FakeDataModel / RealDataModel
	// ---------------------------------------------------------------------
	auto isDataModel = [](uintptr_t object) -> bool {
		if (!Mem::IsValid(object)) return false;
		const bool hasExpected = DumperConfig::placeId || DumperConfig::gameId || DumperConfig::creatorId;
		if (hasExpected) {
			if (DumperConfig::placeId && Mem::Read<uintptr_t>(object + 0x1a8) != DumperConfig::placeId) return false;
			if (DumperConfig::gameId && Mem::Read<uintptr_t>(object + 0x1a0) != DumperConfig::gameId) return false;
			if (DumperConfig::creatorId && Mem::Read<uintptr_t>(object + 0x198) != DumperConfig::creatorId) return false;
			return true;
		}
		return rtti::get(object) == "RBX::DataModel";
	};

	if (renderJob) {
		uintptr_t fakeOffsetFound = 0;
		uintptr_t realOffsetFound = 0;

		auto tryRenderJobPair = [&](uintptr_t offset1) -> bool {
			const uintptr_t fakeDatamodel = Mem::Read<uintptr_t>(renderJob + offset1);
			if (!Mem::IsValid(fakeDatamodel)) return false;

			auto tryReal = [&](uintptr_t offset2) -> bool {
				const uintptr_t maybeRealDatamodel = Mem::Read<uintptr_t>(fakeDatamodel + offset2);
				if (!isDataModel(maybeRealDatamodel)) return false;
				fakeOffsetFound = offset1;
				realOffsetFound = offset2;
				return true;
			};

			if (tryReal(0x1f0)) return true;
			for (uintptr_t offset2 = 0x100; offset2 < 0x300; offset2 += sizeof(uintptr_t)) {
				if (offset2 == 0x1f0) continue;
				if (tryReal(offset2)) return true;
			}
			return false;
		};

		bool found = tryRenderJobPair(0x38);
		if (!found) {
			for (uintptr_t offset1 = 0x20; offset1 < 0x100; offset1 += sizeof(uintptr_t)) {
				if (offset1 == 0x38) continue;
				if (tryRenderJobPair(offset1)) {
					found = true;
					break;
				}
			}
		}

		if (found) {
			Globals::offsets.add("FakeDataModel", "RenderJob", fakeOffsetFound, "unsigned __int64");
			Globals::offsets.add("RealDataModel", "RenderJob", realOffsetFound, "unsigned __int64");
		}
		else {
			Logger::Log(Logger::Level::Warning, "Failed to locate RenderJob FakeDataModel/RealDataModel.");
			addZero("FakeDataModel", "RenderJob", "unsigned __int64");
			addZero("RealDataModel", "RenderJob", "unsigned __int64");
		}
	}
	else {
		addZero("FakeDataModel", "RenderJob", "unsigned __int64");
		addZero("RealDataModel", "RenderJob", "unsigned __int64");
	}

	// ---------------------------------------------------------------------
	// VisualEngine::FakeDataModel
	// ---------------------------------------------------------------------
	uintptr_t visualEngine = Globals::visualEngine;
	uintptr_t fakeDataModel = Globals::fakeDataModel;
	if (Mem::IsValid(visualEngine) && Mem::IsValid(fakeDataModel)) {
		Helper::DoBasicScan(BasicScanConfig<uintptr_t>(
			"FakeDataModel",
			"VisualEngine",
			{ visualEngine },
			{ fakeDataModel }
		));
	}
	else {
		Logger::Log(Logger::Level::Warning, "Skipping VisualEngine::FakeDataModel scan (missing VisualEngine or FakeDataModel).");
		addZero("FakeDataModel", "VisualEngine", "unsigned __int64");
	}
}
