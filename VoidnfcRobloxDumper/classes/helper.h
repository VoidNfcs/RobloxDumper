#pragma once

template<typename T>
class BasicScanConfig {
public:
	string name;
	string catagory;

	vector<uintptr_t> targetInstances;
	vector<T> expectedValues;

	uintptr_t start = 0x0;
	uintptr_t end = 0x1000;
	uintptr_t step = 0x1;

	bool doubleRead = false;
	float elipson = 0.001f;

	BasicScanConfig(string name, string catagory, vector<uintptr_t> targetInstances, vector<T> expectedValues, uintptr_t start = 0x0, uintptr_t end = 0x1000, uintptr_t step = 0x1, bool doubleRead = false, float elipson = 0.001f) {
		this->name = name;
		this->catagory = catagory;
		this->targetInstances = targetInstances;
		this->expectedValues = expectedValues;
		this->start = start;
		this->end = end;
		this->step = step;
		this->doubleRead = doubleRead;
		this->elipson = elipson;
	}
};

class RTTIScanConfig {
public:
	string name;
	string catagory;
	string type;

	vector<uintptr_t> targetInstances;
	vector<string> expectedValues;

	uintptr_t start = 0x0;
	uintptr_t end = 0x1000;
	uintptr_t step = 0x1;

	RTTIScanConfig(string name, string catagory, vector<uintptr_t> targetInstances, vector<string> expectedValues, string type = "unknown", uintptr_t start = 0x0, uintptr_t end = 0x1000, uintptr_t step = 0x1) {
		this->name = name;
		this->catagory = catagory;
		this->targetInstances = targetInstances;
		this->expectedValues = expectedValues;
		this->start = start;
		this->end = end;
		this->step = step;
		this->type = type;
	}
};

namespace Helper {
	inline string NormalizeTypeName(const string& input)
	{
		string result = input;

		if (result.rfind("struct ", 0) == 0)
			result.erase(0, 7);

		if (result.rfind("class ", 0) == 0)
			result.erase(0, 6);

		size_t pos = result.find("std::basic_string");
		if (pos != string::npos)
			result = "string";

		return result;
	}

	inline bool TryParseInt(const string& input, int& output)
	{
		try {
			size_t pos = 0;
			long value = stol(input, &pos, 10);
			if (pos == 0 || pos != input.size()) return false;
			output = static_cast<int>(value);
			return true;
		}
		catch (...) { return false; }
	}

	inline bool TryParseUInt64(const string& input, uintptr_t& output)
	{
		try {
			size_t pos = 0;
			unsigned long long value = stoull(input, &pos, 10);
			if (pos == 0 || pos != input.size()) return false;
			output = static_cast<uintptr_t>(value);
			return true;
		}
		catch (...) { return false; }
	}

	inline bool TryParseDouble(const string& input, double& output)
	{
		try {
			size_t pos = 0;
			double value = stod(input, &pos);
			if (pos == 0 || pos != input.size() || std::isnan(value) || std::isinf(value)) return false;
			output = value;
			return true;
		}
		catch (...) { return false; }
	}

	inline bool TryParseFloat(const string& input, float& output)
	{
		double value = 0.0;
		if (!TryParseDouble(input, value)) return false;
		output = static_cast<float>(value);
		return true;
	}

	inline bool IsReadableInstance(uintptr_t address)
	{
		if (!Mem::IsValid(address)) return false;
		if (address >= Globals::baseAddress && address < Globals::baseAddress + 0x10000000) {
			// Still allow objects inside the image only if they look mapped; the read below covers this.
		}
		const uintptr_t first = Mem::Read<uintptr_t>(address);
		return Mem::IsValid(first);
	}

	template<typename T>
	inline Voidnfc::Offset DoBasicScan(BasicScanConfig<T> config)
	{
		string typeString = NormalizeTypeName(typeid(T).name());
		const string label = config.catagory + "::" + config.name;

		auto skip = [&](const string& reason) -> Voidnfc::Offset {
			Logger::Log(Logger::Level::Warning, "Skipping " + label + ": " + reason);
			Voidnfc::Offset offset(config.name, config.catagory, 0, typeString);
			Globals::offsets.add(offset);
			return offset;
		};

		if (config.step == 0) config.step = 1;
		if (config.end <= config.start || config.start > 0x10000) {
			return skip("invalid scan range");
		}
		if (config.end > 0x10000) config.end = 0x10000;
		if (config.targetInstances.empty() || config.expectedValues.empty()) {
			return skip("no target or expected value");
		}
		if (config.expectedValues.size() < config.targetInstances.size()) {
			return skip("expected values missing");
		}
		for (uintptr_t target : config.targetInstances) {
			if (!IsReadableInstance(target)) {
				return skip("target instance missing or invalid");
			}
		}
		if constexpr (is_same_v<T, uintptr_t>) {
			for (size_t j = 0; j < config.targetInstances.size(); j++) {
				if (config.expectedValues[j] == 0) {
					return skip("expected instance pointer is zero");
				}
			}
		}
		if constexpr (is_same_v<T, string>) {
			for (size_t j = 0; j < config.targetInstances.size(); j++) {
				if (config.expectedValues[j].empty() || config.expectedValues[j] == "invalid_str") {
					return skip("expected string is empty or invalid");
				}
			}
		}

		for (uintptr_t i = config.start; i < config.end; i += config.step) {
			bool allMatch = true;

			for (size_t j = 0; j < config.targetInstances.size(); j++) {
				uintptr_t addressToCheck = config.targetInstances[j] + i;
				T valueAtAddress;

				if constexpr (is_same_v<T, string>)
				{
					if (config.doubleRead) {
						uintptr_t firstRead = Mem::Read<uintptr_t>(addressToCheck);
						if (!Mem::IsValid(firstRead)) {
							allMatch = false;
							break;
						}
						addressToCheck = firstRead;
					}

					valueAtAddress = Mem::ReadString(addressToCheck);
				}
				else {
					valueAtAddress = Mem::Read<T>(addressToCheck);
				}

				if constexpr (is_floating_point_v<T>) {
					T expected = config.expectedValues[j];
					if (std::isnan(valueAtAddress) || std::isinf(valueAtAddress) || std::fabs(valueAtAddress - expected) > config.elipson) {
						allMatch = false;
						break;
					}
				}
				else {
					if (valueAtAddress != config.expectedValues[j]) {
						allMatch = false;
						break;
					}
				}
			}

			if (allMatch) {
				Voidnfc::Offset offset(config.name, config.catagory, i, typeString);
				Globals::offsets.add(offset);
				return offset;
			}
		}

		Logger::Log(Logger::Level::Warning, "No offset found for " + label);

		Voidnfc::Offset offset(config.name, config.catagory, 0, typeString);
		Globals::offsets.add(offset);
		return offset;
	}

	Voidnfc::Offset DoRTTIScan(RTTIScanConfig config);
	
	std::vector<uintptr_t> ScanStringRuntime(const std::string& target, uintptr_t maxScanSize = 0x10000000);
	std::vector<uintptr_t> ScanXrefsRuntime(uintptr_t targetAddress, uintptr_t maxScanSize = 0x8000000);
	std::vector<Dissasembler::Instruction> DisassembleRuntime(uintptr_t address, size_t size, size_t bytesAbove = 0);
	std::vector<Dissasembler::Instruction> FindStringRuntime(const std::string& targetString, size_t bytesAbove = 100, size_t bytesTotal = 200);
}
