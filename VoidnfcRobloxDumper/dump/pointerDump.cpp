#include "../globals.h"

bool isValidViewMatrix(const ViewMatrix_t& mat)
{
	if (std::abs(mat.arrData[2][3] - 0.1f) > 0.01f)
		return false;

	if (std::abs(mat.arrData[3][2] + 1.0f) < 0.01f &&
		std::abs(mat.arrData[3][3]) < 0.01f)
	{
		return false;
	}

	if (std::abs(mat.arrData[3][3]) < 10.0f ||
		std::abs(mat.arrData[3][3]) > 10000.0f)
	{
		return false;
	}

	for (int r = 0; r < 4; r++)
	{
		for (int c = 0; c < 4; c++)
		{
			const float value = mat.arrData[r][c];

			if (std::isnan(value) || std::isinf(value))
				return false;
		}
	}

	return true;
};

namespace
{
	constexpr uintptr_t kPreferredTaskSchedulerSlot = 0x939d9e8;
	constexpr uintptr_t kPreferredVisualEngineSlot = 0x8e87878;
	constexpr uintptr_t kPreferredFakeDataModelSlot = 0x940edf8;
	constexpr uintptr_t kPreferredRealDataModelOffset = 0x1f8;
	constexpr size_t kMaxRttiCandidates = 64;

	uintptr_t readSlot(uintptr_t slot)
	{
		if (!slot) return 0;
		const uintptr_t object = Mem::Read<uintptr_t>(Globals::baseAddress + slot);
		return Mem::IsValid(object) ? object : 0;
	}

	bool isConfiguredDataModelObject(uintptr_t object)
	{
		if (!Mem::IsValid(object)) return false;

		const bool hasExpected = DumperConfig::placeId || DumperConfig::gameId || DumperConfig::creatorId;
		if (hasExpected)
		{
			if (DumperConfig::placeId && Mem::Read<uintptr_t>(object + 0x1a8) != DumperConfig::placeId) return false;
			if (DumperConfig::gameId && Mem::Read<uintptr_t>(object + 0x1a0) != DumperConfig::gameId) return false;
			if (DumperConfig::creatorId && Mem::Read<uintptr_t>(object + 0x198) != DumperConfig::creatorId) return false;
			return true;
		}

		return rtti::get(object) == "RBX::DataModel";
	}

	bool resolveRealDataModelOffset(uintptr_t fake, uintptr_t& offsetOut, uintptr_t& realOut)
	{
		if (!Mem::IsValid(fake)) return false;

		auto tryOffset = [&](uintptr_t offset) -> bool {
			const uintptr_t candidate = Mem::Read<uintptr_t>(fake + offset);
			if (!isConfiguredDataModelObject(candidate)) return false;
			offsetOut = offset;
			realOut = candidate;
			return true;
		};

		if (tryOffset(kPreferredRealDataModelOffset)) return true;

		for (uintptr_t offset = 0x80; offset < 0x400; offset += sizeof(uintptr_t))
		{
			if (offset == kPreferredRealDataModelOffset) continue;
			if (tryOffset(offset)) return true;
		}
		return false;
	}

	bool validateDataModelSlot(uintptr_t slot, uintptr_t& fakeOut, uintptr_t& realOut, uintptr_t& realOffsetOut)
	{
		const uintptr_t fake = readSlot(slot);
		if (!Mem::IsValid(fake)) return false;

		uintptr_t realOffset = 0;
		uintptr_t real = 0;
		if (!resolveRealDataModelOffset(fake, realOffset, real)) return false;

		fakeOut = fake;
		realOut = real;
		realOffsetOut = realOffset;
		return true;
	}

	bool validateVisualEngineObject(uintptr_t object, uintptr_t expectedFakeDataModel)
	{
		if (!Mem::IsValid(object)) return false;

		const uintptr_t fake = Mem::Read<uintptr_t>(object + 0xaf0);
		if (expectedFakeDataModel)
		{
			return fake == expectedFakeDataModel;
		}

		if (rtti::get(object) == "RBX::Graphics::VisualEngine") return true;
		if (!Mem::IsValid(fake)) return false;

		uintptr_t realOffset = 0;
		uintptr_t real = 0;
		return resolveRealDataModelOffset(fake, realOffset, real);
	}

	bool validateVisualEngineSlot(uintptr_t slot, uintptr_t expectedFakeDataModel, uintptr_t& objectOut)
	{
		const uintptr_t object = readSlot(slot);
		if (!validateVisualEngineObject(object, expectedFakeDataModel)) return false;
		objectOut = object;
		return true;
	}

	bool findJobList(uintptr_t taskScheduler, uintptr_t& jobStartOff, uintptr_t& jobEndOff, uintptr_t& jobNameOff)
	{
		if (!Mem::IsValid(taskScheduler)) return false;

		for (uintptr_t i = 0x10; i < 0x300; i += sizeof(uintptr_t))
		{
			const uintptr_t start = Mem::Read<uintptr_t>(taskScheduler + i);
			if (!Mem::IsValid(start)) continue;

			for (uintptr_t j = 0x10; j < 0x300; j += sizeof(uintptr_t))
			{
				if (i == j) continue;
				const uintptr_t end = Mem::Read<uintptr_t>(taskScheduler + j);
				if (!Mem::IsValid(end)) continue;
				if (end <= start) continue;

				const uintptr_t byteSize = end - start;
				if (byteSize > 0x10000 || (byteSize % 0x10) != 0) continue;

				const size_t count = static_cast<size_t>(byteSize / 0x10);
				if (count == 0 || count > 1024) continue;

				size_t validJobs = 0;
				bool foundRenderJob = false;
				uintptr_t renderJobNameOffset = 0;

				for (size_t k = 0; k < count; k++)
				{
					const uintptr_t job = Mem::Read<uintptr_t>(start + k * 0x10);
					if (!Mem::IsValid(job)) continue;
					++validJobs;

					// Prefer the known name offset first.
					for (uintptr_t r : { uintptr_t(0x18) })
					{
						if (Mem::ReadString(job + r) == "RenderJob")
						{
							foundRenderJob = true;
							renderJobNameOffset = r;
						}
					}

					if (!foundRenderJob)
					{
						for (uintptr_t r = 0x10; r < 0x30; r++)
						{
							const string name = Mem::ReadString(job + r);
							if (name == "RenderJob")
							{
								foundRenderJob = true;
								renderJobNameOffset = r;
								break;
							}
						}
					}
				}

				if (foundRenderJob && validJobs > 0)
				{
					jobStartOff = i;
					jobEndOff = j;
					jobNameOff = renderJobNameOffset;
					return true;
				}
			}
		}

		return false;
	}

	vector<uintptr_t> scanTaskSchedulerSlotsFromStrings()
	{
		vector<uintptr_t> slots;
		const string target = "Default job arbiter must always be valid";
		auto stringMatches = Helper::ScanStringRuntime(target);
		if (stringMatches.empty()) return slots;

		size_t processedStrings = 0;
		for (uintptr_t strAddr : stringMatches)
		{
			if (processedStrings++ >= 4) break;
			auto xrefs = Helper::ScanXrefsRuntime(strAddr);
			size_t processedXrefs = 0;

			for (uintptr_t xref : xrefs)
			{
				if (processedXrefs++ >= 8) break;
				auto taskInstructions = Helper::DisassembleRuntime(xref, 200, 50);

				for (const auto& instruction : taskInstructions)
				{
					if (instruction.info.mnemonic != ZYDIS_MNEMONIC_MOV) continue;

					const uintptr_t disp = Dissasembler::Decoder::GetRipDisplacement(instruction);
					if (disp == 0) continue;

					const uintptr_t slot = instruction.address + instruction.info.length + disp;
					if (!slot) continue;
					if (std::find(slots.begin(), slots.end(), slot) == slots.end())
					{
						slots.push_back(slot);
					}
				}
			}
		}
		return slots;
	}

	vector<uintptr_t> scanRttiCandidates(const string& symbol)
	{
		vector<uintptr_t> slots;
		auto all = rtti::scanAll({ symbol }, 0, 0, kMaxRttiCandidates);
		const auto it = all.find(symbol);
		if (it != all.end()) slots = it->second;
		return slots;
	}
}

void Dump::StaticDump()
{
	// ---------------------------------------------------------------------
	// TaskScheduler
	// ---------------------------------------------------------------------
	uintptr_t taskSchedulerSlot = 0;
	uintptr_t taskScheduler = 0;
	uintptr_t jobStartOff = 0;
	uintptr_t jobEndOff = 0;
	uintptr_t jobNameOff = 0;

	// Preferred slot first (validated), dynamic string/xref scan as fallback.
	if (findJobList(readSlot(kPreferredTaskSchedulerSlot), jobStartOff, jobEndOff, jobNameOff))
	{
		taskSchedulerSlot = kPreferredTaskSchedulerSlot;
		taskScheduler = readSlot(taskSchedulerSlot);
	}
	else
	{
		Logger::Log(Logger::Level::Info, "Preferred TaskScheduler slot failed validation, scanning...");
		for (uintptr_t slot : scanTaskSchedulerSlotsFromStrings())
		{
			const uintptr_t candidate = readSlot(slot);
			if (findJobList(candidate, jobStartOff, jobEndOff, jobNameOff))
			{
				taskSchedulerSlot = slot;
				taskScheduler = candidate;
				break;
			}
		}
		if (!taskSchedulerSlot)
		{
			// Last chance: run the classic pattern based discovery.
			auto stringMatches = Helper::ScanStringRuntime("Default job arbiter must always be valid");
			for (uintptr_t strAddr : stringMatches)
			{
				auto xrefs = Helper::ScanXrefsRuntime(strAddr);
				for (uintptr_t xref : xrefs)
				{
					auto taskInstructions = Helper::DisassembleRuntime(xref, 200, 50);
					for (const auto& instruction : taskInstructions)
					{
						if (instruction.info.mnemonic != ZYDIS_MNEMONIC_MOV) continue;
						const uintptr_t disp = Dissasembler::Decoder::GetRipDisplacement(instruction);
						if (disp == 0) continue;
						const uintptr_t slot = instruction.address + instruction.info.length + disp;
						const uintptr_t candidate = readSlot(slot);
						if (findJobList(candidate, jobStartOff, jobEndOff, jobNameOff))
						{
							taskSchedulerSlot = slot;
							taskScheduler = candidate;
							break;
						}
					}
					if (taskSchedulerSlot) break;
				}
				if (taskSchedulerSlot) break;
			}
		}
	}

	if (taskSchedulerSlot && taskScheduler)
	{
		Globals::taskScheduler = taskScheduler;
		Globals::offsets.add("Pointer", "TaskScheduler", taskSchedulerSlot, "unsigned __int64");
		Globals::offsets.add("JobStart", "TaskScheduler", jobStartOff, "unsigned __int64");
		Globals::offsets.add("JobEnd", "TaskScheduler", jobEndOff, "unsigned __int64");
		Globals::offsets.add("JobName", "TaskScheduler", jobNameOff, "string");
		Logger::Log(Logger::Level::Success, "TaskScheduler found at slot 0x" + [&]() { stringstream ss; ss << hex << taskSchedulerSlot; return ss.str(); }());
	}
	else
	{
		Logger::Log(Logger::Level::Error, "!!!!! TaskScheduler::Pointer failed to dump !!!!!");
		Globals::offsets.add("Pointer", "TaskScheduler", 0, "unsigned __int64");
		Globals::offsets.add("JobStart", "TaskScheduler", 0, "unsigned __int64");
		Globals::offsets.add("JobEnd", "TaskScheduler", 0, "unsigned __int64");
		Globals::offsets.add("JobName", "TaskScheduler", 0, "string");
		Globals::fatalError = true;
	}

	// ---------------------------------------------------------------------
	// FakeDataModel -> RealDataModel
	// ---------------------------------------------------------------------
	Logger::Log(Logger::Level::Info, "Scanning for VisualEngine::Pointer && FakeDataModel::Pointer...");

	uintptr_t fakeDataModelSlot = 0;
	uintptr_t fakeDataModel = 0;
	uintptr_t realDataModel = 0;
	uintptr_t realDataModelOffset = 0;

	if (validateDataModelSlot(kPreferredFakeDataModelSlot, fakeDataModel, realDataModel, realDataModelOffset))
	{
		fakeDataModelSlot = kPreferredFakeDataModelSlot;
	}
	else
	{
		Logger::Log(Logger::Level::Info, "Preferred FakeDataModel slot failed validation, scanning RTTI candidates...");
		for (uintptr_t slot : scanRttiCandidates("RBX::DataModel"))
		{
			if (slot == kPreferredFakeDataModelSlot) continue;
			if (validateDataModelSlot(slot, fakeDataModel, realDataModel, realDataModelOffset))
			{
				fakeDataModelSlot = slot;
				break;
			}
		}
	}

	if (fakeDataModelSlot && fakeDataModel && realDataModel)
	{
		Globals::fakeDataModel = fakeDataModel;
		Globals::realDataModelOffset = realDataModelOffset;
		Globals::dataModel = realDataModel;
		Globals::offsets.add("Pointer", "FakeDataModel", fakeDataModelSlot, "unsigned __int64");
		Globals::offsets.add("RealDataModel", "FakeDataModel", realDataModelOffset, "unsigned __int64");
	}
	else
	{
		Logger::Log(Logger::Level::Error, "!!!!! FakeDataModel::Pointer failed to dump !!!!!");
		Globals::offsets.add("Pointer", "FakeDataModel", 0, "unsigned __int64");
		Globals::offsets.add("RealDataModel", "FakeDataModel", 0, "unsigned __int64");
		Globals::fatalError = true;
	}

	// ---------------------------------------------------------------------
	// VisualEngine
	// ---------------------------------------------------------------------
	uintptr_t visualEngineSlot = 0;
	uintptr_t visualEngine = 0;

	if (validateVisualEngineSlot(kPreferredVisualEngineSlot, fakeDataModel, visualEngine))
	{
		visualEngineSlot = kPreferredVisualEngineSlot;
	}
	else
	{
		Logger::Log(Logger::Level::Info, "Preferred VisualEngine slot failed validation, scanning RTTI candidates...");
		for (uintptr_t slot : scanRttiCandidates("RBX::Graphics::VisualEngine"))
		{
			if (slot == kPreferredVisualEngineSlot) continue;
			if (validateVisualEngineSlot(slot, fakeDataModel, visualEngine))
			{
				visualEngineSlot = slot;
				break;
			}
		}
	}

	if (visualEngineSlot && visualEngine)
	{
		Globals::visualEngine = visualEngine;
		Globals::offsets.add("Pointer", "VisualEngine", visualEngineSlot, "unsigned __int64");
	}
	else
	{
		Logger::Log(Logger::Level::Error, "!!!!! VisualEngine::Pointer failed to dump !!!!!");
		Globals::offsets.add("Pointer", "VisualEngine", 0, "unsigned __int64");
		Globals::fatalError = true;
	}

	Logger::Log(Logger::Level::Success, "Finished main pointer dump!");

	if (visualEngine)
	{
		Helper::DoBasicScan(BasicScanConfig<Vector2>(
			"Dimensions",
			"VisualEngine",
			{ visualEngine },
			{ Globals::windowResolution }
		));

		bool foundMatrix = false;
		for (uintptr_t offset = 0x0; offset < 0x1000; offset += 0x10)
		{
			const ViewMatrix_t candidateMatrix = Mem::Read<ViewMatrix_t>(visualEngine + offset);

			if (isValidViewMatrix(candidateMatrix))
			{
				Globals::offsets.add("ViewMatrix", "VisualEngine", offset, "ViewMatrix_t");
				foundMatrix = true;
				break;
			}
		}
		if (!foundMatrix)
		{
			Logger::Log(Logger::Level::Warning, "No offset found for VisualEngine::ViewMatrix");
		}

		Helper::DoRTTIScan(RTTIScanConfig(
			"RenderView",
			"VisualEngine",
			{ visualEngine },
			{ "RBX::Graphics::RenderView" }
		));
	}
	else
	{
		Globals::offsets.add("Dimensions", "VisualEngine", 0, "Vector2");
		Globals::offsets.add("ViewMatrix", "VisualEngine", 0, "ViewMatrix_t");
		Globals::offsets.add("RenderView", "VisualEngine", 0, "unsigned __int64");
	}

	if (fakeDataModel && realDataModel)
	{
		Logger::Log(Logger::Level::Success, "DataModel found: fake=0x" + [&]() { stringstream ss; ss << hex << fakeDataModel; return ss.str(); }() +
			" real=0x" + [&]() { stringstream ss; ss << hex << realDataModel; return ss.str(); }());
	}

	// ---------------------------------------------------------------------
	// RenderView::VisualEngine / DeviceD3D11
	// ---------------------------------------------------------------------
	bool foundRenderViewVisualEngine = false;
	bool foundRenderViewDevice = false;
	{
		uintptr_t renderJob = 0;
		if (Mem::IsValid(taskScheduler) && jobStartOff && jobEndOff && jobNameOff) {
			const uintptr_t jobStart = Mem::Read<uintptr_t>(taskScheduler + jobStartOff);
			const uintptr_t jobEnd = Mem::Read<uintptr_t>(taskScheduler + jobEndOff);
			if (Mem::IsValid(jobStart) && Mem::IsValid(jobEnd) && jobEnd > jobStart && (jobEnd - jobStart) <= 0x10000) {
				const size_t count = static_cast<size_t>((jobEnd - jobStart) / 0x10);
				for (size_t i = 0; i < count && i < 1024; i++) {
					const uintptr_t job = Mem::Read<uintptr_t>(jobStart + i * 0x10);
					if (!Mem::IsValid(job)) continue;
					if (Mem::ReadString(job + jobNameOff) == "RenderJob") {
						renderJob = job;
						break;
					}
				}
			}
		}

		uintptr_t renderView = 0;
		if (renderJob && visualEngine) {
			auto tryRenderViewOffset = [&](uintptr_t offset) -> bool {
				const uintptr_t candidate = Mem::Read<uintptr_t>(renderJob + offset);
				if (!Mem::IsValid(candidate)) return false;
				if (Mem::Read<uintptr_t>(candidate + 0x20) != visualEngine) return false;
				renderView = candidate;
				return true;
			};

			if (!tryRenderViewOffset(0x1e0)) {
				for (uintptr_t offset = 0x8; offset < 0x400; offset += sizeof(uintptr_t)) {
					if (offset == 0x1e0) continue;
					if (tryRenderViewOffset(offset)) break;
				}
			}
		}

		if (renderView) {
			if (visualEngine && Mem::Read<uintptr_t>(renderView + 0x20) == visualEngine) {
				Globals::offsets.add("VisualEngine", "RenderView", 0x20, "unsigned __int64");
				foundRenderViewVisualEngine = true;
			}

			const uintptr_t device = Mem::Read<uintptr_t>(renderView + 0x10);
			const uintptr_t deviceVTable = Mem::IsValid(device) ? Mem::Read<uintptr_t>(device) : 0;
			if (Mem::IsValid(device) && Mem::IsValid(deviceVTable)) {
				Globals::offsets.add("DeviceD3D11", "RenderView", 0x10, "unsigned __int64");
				foundRenderViewDevice = true;
			}
		}
	}

	if (!foundRenderViewVisualEngine) {
		Logger::Log(Logger::Level::Warning, "RenderView::VisualEngine validation failed; emitting 0.");
		Globals::offsets.add("VisualEngine", "RenderView", 0, "unsigned __int64");
	}
	if (!foundRenderViewDevice) {
		Logger::Log(Logger::Level::Warning, "RenderView::DeviceD3D11 validation failed; emitting 0.");
		Globals::offsets.add("DeviceD3D11", "RenderView", 0, "unsigned __int64");
	}

	Logger::Log(Logger::Level::Info, "RenderView::SkyValid / LightingValid: no validated live fields on this client (candidate blocks read 0); emitting compatibility 0.");
	Globals::offsets.add("LightingValid", "RenderView", 0, "bool");
	Globals::offsets.add("SkyValid", "RenderView", 0, "bool");

	// ---------------------------------------------------------------------
	// PlayerConfigurer
	// ---------------------------------------------------------------------
	{
		constexpr uintptr_t kPlayerConfigurerSlot = 0x92d0bd8;
		bool foundPlayerConfigurer = false;
		if (fakeDataModel) {
			const uintptr_t candidate = readSlot(kPlayerConfigurerSlot);
			if (Mem::IsValid(candidate)) {
				const uintptr_t vtable = Mem::Read<uintptr_t>(candidate);
				const bool vtableInModule = Mem::IsValid(vtable) &&
					vtable >= Globals::baseAddress && vtable < Globals::baseAddress + 0x10000000;
				if (vtableInModule && Mem::Read<uintptr_t>(candidate + 0x18) == fakeDataModel) {
					foundPlayerConfigurer = true;
				}
			}
		}

		if (foundPlayerConfigurer) {
			Globals::offsets.add("Pointer", "PlayerConfigurer", kPlayerConfigurerSlot, "unsigned __int64");
		}
		else {
			Logger::Log(Logger::Level::Warning, "PlayerConfigurer slot validation failed; emitting 0.");
			Globals::offsets.add("Pointer", "PlayerConfigurer", 0, "unsigned __int64");
		}
	}

	// Unverified compatibility fields remain zero.
	Logger::Log(Logger::Level::Info, "ScriptContext::RequireBypass and MouseService::SensitivityPointer: unverified on this client; emitting compatibility 0.");
	Globals::offsets.add("RequireBypass", "ScriptContext", 0);
	Globals::offsets.add("SensitivityPointer", "MouseService", 0, "float");
}
