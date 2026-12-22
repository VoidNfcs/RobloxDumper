#include "../globals.h"

inline auto isAlnumString = [](const string& str) -> bool {
    for (char c : str) {
        if (!isalnum(static_cast<unsigned char>(c))) return false;
    }
    return true;
};

enum class AttributeType : __int32 {
    String = 0,
    Boolean,
    Number
};

void Dump::General() {
    Globals::offsets.add("This", "Instance", 0x8, "unsigned __int64");

    if (!Mem::IsValid(Globals::dataModel)) {
        Logger::Log(Logger::Level::Error, "Dump::General skipped: invalid DataModel.");
        return;
    }

    auto addZero = [](const string& name, const string& category, const string& type) {
        Globals::offsets.add(name, category, 0, type);
    };

    // ---------------------------------------------------------------------
    // Instance::NameContainer / Instance::Name
    // ---------------------------------------------------------------------
    uintptr_t nameOffset = 0;
    uintptr_t nameBase = 0;

    for (uintptr_t i = 0; i < 0x400 && !nameBase; i++) {
        const uintptr_t one = Mem::Read<uintptr_t>(Globals::dataModel + i);
        if (!Mem::IsValid(one)) continue;

        for (uintptr_t j = 0; j < 0x40; j++) {
            const string s = Mem::ReadString(one + j);
            if (s == "Ugc") {
                nameBase = i;
                nameOffset = j;
                break;
            }
        }
    }

    if (nameBase) {
        Globals::offsets.add("NameContainer", "Instance", nameBase, "unsigned __int64");
        Globals::offsets.add("Name", "Instance", nameOffset, "unsigned __int64");
        Logger::Log(Logger::Level::Success, "Name offsets: NameContainer=0x" + [&]() { stringstream ss; ss << hex << nameBase; return ss.str(); }() +
            " Name=0x" + [&]() { stringstream ss; ss << hex << nameOffset; return ss.str(); }());
    }
    else {
        Logger::Log(Logger::Level::Warning, "!!!!! Name failed to bruteforce !!!!!");
        addZero("NameContainer", "Instance", "unsigned __int64");
        addZero("Name", "Instance", "unsigned __int64");
    }

    // ---------------------------------------------------------------------
    // Instance::ChildrenStart / ChildrenEnd
    // ---------------------------------------------------------------------
    uintptr_t childrenStartOffset = 0;
    uintptr_t nameBaseOff = Globals::offsets.get("NameContainer", "Instance").value;
    uintptr_t nameFieldOff = Globals::offsets.get("Name", "Instance").value;

    if (nameBaseOff) {
        for (uintptr_t i = 0; i < 0x1000 && !childrenStartOffset; i++) {
            const uintptr_t childrenListPtr = Mem::Read<uintptr_t>(Globals::dataModel + i);
            if (!Mem::IsValid(childrenListPtr)) continue;

            const uintptr_t listStart = Mem::Read<uintptr_t>(childrenListPtr);
            const uintptr_t listEnd = Mem::Read<uintptr_t>(childrenListPtr + 0x8);
            if (!Mem::IsValid(listStart) || !Mem::IsValid(listEnd) || listEnd <= listStart) continue;
            if ((listEnd - listStart) > 0x200000) continue;

            bool found = false;
            size_t scanned = 0;
            for (uintptr_t ptr = listStart; ptr + 0x8 <= listEnd && scanned < 1024; ptr += 0x10, scanned++) {
                const uintptr_t child = Mem::Read<uintptr_t>(ptr);
                if (!Mem::IsValid(child)) continue;

                const uintptr_t childNameBase = Mem::Read<uintptr_t>(child + nameBaseOff);
                if (!Mem::IsValid(childNameBase)) continue;

                const string childName = Mem::ReadString(childNameBase + nameFieldOff);
                if (childName == "Workspace" || childName == "Players" || childName == "Run Service") {
                    childrenStartOffset = i;
                    found = true;
                    break;
                }
            }
            if (found) break;
        }
    }

    if (childrenStartOffset) {
        Globals::offsets.add("ChildrenStart", "Instance", childrenStartOffset, "unsigned __int64");
        Globals::offsets.add("ChildrenEnd", "Instance", 0x8, "unsigned __int64");
    }
    else {
        Logger::Log(Logger::Level::Warning, "Failed to locate Instance::ChildrenStart.");
        addZero("ChildrenStart", "Instance", "unsigned __int64");
        addZero("ChildrenEnd", "Instance", "unsigned __int64");
    }

    // ---------------------------------------------------------------------
    // StringLength (Misc)
    // ---------------------------------------------------------------------
    const uintptr_t workspace = Roblox::FindFirstChild(Globals::dataModel, "Workspace");
    if (workspace && nameBaseOff) {
        const uintptr_t workspaceName = Mem::Read<uintptr_t>(workspace + nameBaseOff);
        if (Mem::IsValid(workspaceName)) {
            const uintptr_t workspaceString = workspaceName + nameFieldOff;
            Helper::DoBasicScan(BasicScanConfig<int>(
                "StringLength",
                "Misc",
                { workspaceString },
                { 9 }
            ));
        }
        else {
            Logger::Log(Logger::Level::Warning, "Workspace name container invalid; skipping StringLength scan.");
            addZero("StringLength", "Misc", "int");
        }
    }
    else {
        Logger::Log(Logger::Level::Warning, "Workspace missing; skipping StringLength scan.");
        addZero("StringLength", "Misc", "int");
    }

    // ---------------------------------------------------------------------
    // Instance::Parent
    // ---------------------------------------------------------------------
    if (workspace) {
        Helper::DoBasicScan(BasicScanConfig<uintptr_t>(
            "Parent",
            "Instance",
            { workspace },
            { Globals::dataModel }
        ));
    }
    else {
        Logger::Log(Logger::Level::Warning, "Workspace missing; skipping Parent scan.");
        addZero("Parent", "Instance", "unsigned __int64");
    }

    // ---------------------------------------------------------------------
    // Instance::ClassDescriptor / ClassName
    // ---------------------------------------------------------------------
    constexpr uintptr_t classNameOffset = 0x8;
    uintptr_t classDescriptorOffset = 0;
    for (uintptr_t off = 0; off < 0x400; off++) {
        const uintptr_t classDescriptor = Mem::Read<uintptr_t>(Globals::dataModel + off);
        if (!Mem::IsValid(classDescriptor)) continue;

        const uintptr_t namePtr = Mem::Read<uintptr_t>(classDescriptor + classNameOffset);
        if (!Mem::IsValid(namePtr)) continue;

        if (Mem::ReadString(namePtr) == "DataModel") {
            classDescriptorOffset = off;
            break;
        }
    }

    if (classDescriptorOffset) {
        Globals::offsets.add("ClassDescriptor", "Instance", classDescriptorOffset, "unsigned __int64");
        Globals::offsets.add("ClassName", "Instance", classNameOffset, "string");
    }
    else {
        Logger::Log(Logger::Level::Warning, "Failed to locate Instance::ClassDescriptor.");
        addZero("ClassDescriptor", "Instance", "unsigned __int64");
        addZero("ClassName", "Instance", "string");
    }

    // ---------------------------------------------------------------------
    // Instance::ClassBase
    // ---------------------------------------------------------------------
    uintptr_t baseClassOffset = 0;
    if (workspace && classDescriptorOffset) {
        const uintptr_t classDescriptor = Mem::Read<uintptr_t>(workspace + classDescriptorOffset);
        if (Mem::IsValid(classDescriptor)) {
            for (uintptr_t off = 0x100; off < 0x400; off++) {
                const uintptr_t baseClass = Mem::Read<uintptr_t>(classDescriptor + off);
                if (!Mem::IsValid(baseClass)) continue;

                const uintptr_t baseNamePtr = Mem::Read<uintptr_t>(baseClass + classNameOffset);
                if (!Mem::IsValid(baseNamePtr)) continue;

                if (Mem::ReadString(baseNamePtr) == "WorldRoot") {
                    baseClassOffset = off;
                    break;
                }
            }
        }
    }

    if (baseClassOffset) {
        Globals::offsets.add("ClassBase", "Instance", baseClassOffset, "unsigned __int64");
    }
    else {
        Logger::Log(Logger::Level::Warning, "Failed to locate Instance::ClassBase.");
        addZero("ClassBase", "Instance", "unsigned __int64");
    }

    // ---------------------------------------------------------------------
    // Attributes (ComponentMap -> AttributeContainer)
    // ---------------------------------------------------------------------
    {
        constexpr uintptr_t kComponentEntryStride = 0x10;
        constexpr uintptr_t kComponentIdOffset = 0x8;
        constexpr uintptr_t kAttributeEntryStride = 0x58;
        const uintptr_t knownInstance = Roblox::FindFirstChild(workspace, "Position");

        bool foundAttributes = false;
        uintptr_t componentMapFieldOffset = 0;
        uint32_t attributeMode = 0;
        uintptr_t flatEntries = 0;
        uint32_t flatCount = 0;
        uint32_t flatCapacity = 0;

        if (knownInstance && Mem::IsValid(knownInstance)) {
            for (uintptr_t fieldOffset = 0x20; fieldOffset <= 0x80 && !foundAttributes; fieldOffset += sizeof(uintptr_t)) {
                const uintptr_t mapPtr = Mem::Read<uintptr_t>(knownInstance + fieldOffset);
                if (!Mem::IsValid(mapPtr)) continue;

                const uintptr_t begin = Mem::Read<uintptr_t>(mapPtr);
                const uintptr_t end = Mem::Read<uintptr_t>(mapPtr + 0x8);
                const uintptr_t capacity = Mem::Read<uintptr_t>(mapPtr + 0x10);
                if (!Mem::IsValid(begin) || !Mem::IsValid(end) || end <= begin) continue;
                if ((end - begin) > 0x2000 || ((end - begin) % kComponentEntryStride) != 0) continue;
                if (capacity && (!Mem::IsValid(capacity) || capacity < end)) continue;

                const size_t componentCount = static_cast<size_t>((end - begin) / kComponentEntryStride);
                if (componentCount == 0 || componentCount > 256) continue;

                for (size_t index = 0; index < componentCount && !foundAttributes; index++) {
                    const uintptr_t componentEntry = begin + index * kComponentEntryStride;
                    const uintptr_t component = Mem::Read<uintptr_t>(componentEntry);
                    if (!Mem::IsValid(component)) continue;

                    const uint32_t mode = Mem::Read<uint32_t>(component);
                    if (mode != 0) continue;

                    const uintptr_t entries = Mem::Read<uintptr_t>(component + 0x8);
                    const uint32_t count = Mem::Read<uint32_t>(component + 0x10);
                    const uint32_t cap = Mem::Read<uint32_t>(component + 0x14);
                    if (!Mem::IsValid(entries) || count == 0 || count > 4096) continue;
                    if (cap < count || cap > 0x10000) continue;

                    const size_t sampleCount = static_cast<size_t>(std::min<uint32_t>(count, 8));
                    size_t validNames = 0;
                    for (size_t sample = 0; sample < sampleCount; sample++) {
                        const uintptr_t entry = entries + sample * kAttributeEntryStride;
                        const uintptr_t namePtr = Mem::Read<uintptr_t>(entry);
                        if (!Mem::IsValid(namePtr)) continue;

                        const string attributeName = Mem::ReadString(namePtr);
                        if (attributeName.empty() || attributeName == "invalid_str" || attributeName.size() > 128) continue;

                        bool printable = true;
                        for (const unsigned char ch : attributeName) {
                            if (ch < 0x20 || ch > 0x7E) {
                                printable = false;
                                break;
                            }
                        }
                        if (printable) {
                            validNames++;
                        }
                    }

                    if (validNames == 0) continue;
                    if (validNames * 2 < sampleCount) continue;

                    foundAttributes = true;
                    componentMapFieldOffset = fieldOffset;
                    attributeMode = mode;
                    flatEntries = entries;
                    flatCount = count;
                    flatCapacity = cap;
                    break;
                }
            }
        }

        if (foundAttributes) {
            Globals::offsets.add("ComponentMap", "Instance", componentMapFieldOffset, "unsigned __int64");
            Globals::offsets.add("Components", "Instance", componentMapFieldOffset, "unsigned __int64");

            Globals::offsets.add("SmallStart", "ComponentMap", 0x0, "unsigned __int64");
            Globals::offsets.add("SmallEnd", "ComponentMap", 0x8, "unsigned __int64");
            Globals::offsets.add("EntryStride", "ComponentMap", kComponentEntryStride, "unsigned __int64");
            Globals::offsets.add("EntryId", "ComponentMap", kComponentIdOffset, "unsigned __int64");
            Globals::offsets.add("Components", "ComponentMap", componentMapFieldOffset, "unsigned __int64");

            Globals::offsets.add("Mode", "AttributeContainer", 0x0, "unsigned __int64");
            Globals::offsets.add("FlatEntries", "AttributeContainer", 0x8, "unsigned __int64");
            Globals::offsets.add("FlatCount", "AttributeContainer", 0x10, "unsigned __int64");
            Globals::offsets.add("FlatCapacity", "AttributeContainer", 0x14, "unsigned __int64");
            Globals::offsets.add("EntryStride", "AttributeContainer", kAttributeEntryStride, "unsigned __int64");

            Globals::offsets.add("Name", "AttributeEntry", 0x0, "unsigned __int64");
            Globals::offsets.add("Type", "AttributeEntry", 0x8, "unsigned __int64");
            Globals::offsets.add("ValueVTable", "AttributeEntry", 0x10, "unsigned __int64");
            Globals::offsets.add("ValueStorage", "AttributeEntry", 0x18, "unsigned __int64");

            Globals::offsets.add("Key", "Attribute", 0x0, "unsigned __int64");
            Globals::offsets.add("TypeDesc", "Attribute", 0x8, "unsigned __int64");
            Globals::offsets.add("Value", "Attribute", 0x18, "unsigned __int64");
            Globals::offsets.add("Size", "Attribute", kAttributeEntryStride, "unsigned __int64");

            Logger::Log(Logger::Level::Success, "Attribute offsets discovered: ComponentMap=0x" + [&]() { stringstream ss; ss << hex << componentMapFieldOffset; return ss.str(); }() +
                " mode=" + to_string(attributeMode) + " count=" + to_string(flatCount) + " capacity=" + to_string(flatCapacity) +
                " entries=0x" + [&]() { stringstream ss; ss << hex << flatEntries; return ss.str(); }());
        }
        else {
            Logger::Log(Logger::Level::Warning, "Failed to locate live ComponentMap/AttributeContainer offsets.");
            addZero("ComponentMap", "Instance", "unsigned __int64");
            addZero("Components", "Instance", "unsigned __int64");
            addZero("SmallStart", "ComponentMap", "unsigned __int64");
            addZero("SmallEnd", "ComponentMap", "unsigned __int64");
            addZero("EntryStride", "ComponentMap", "unsigned __int64");
            addZero("EntryId", "ComponentMap", "unsigned __int64");
            addZero("Components", "ComponentMap", "unsigned __int64");
            addZero("Mode", "AttributeContainer", "unsigned __int64");
            addZero("FlatEntries", "AttributeContainer", "unsigned __int64");
            addZero("FlatCount", "AttributeContainer", "unsigned __int64");
            addZero("FlatCapacity", "AttributeContainer", "unsigned __int64");
            addZero("EntryStride", "AttributeContainer", "unsigned __int64");
            addZero("Name", "AttributeEntry", "unsigned __int64");
            addZero("Type", "AttributeEntry", "unsigned __int64");
            addZero("ValueVTable", "AttributeEntry", "unsigned __int64");
            addZero("ValueStorage", "AttributeEntry", "unsigned __int64");
            addZero("Key", "Attribute", "unsigned __int64");
            addZero("TypeDesc", "Attribute", "unsigned __int64");
            addZero("Value", "Attribute", "unsigned __int64");
            addZero("Size", "Attribute", "unsigned __int64");
        }
    }

    // ---------------------------------------------------------------------
    // Misc adornments
    // ---------------------------------------------------------------------
    const uintptr_t boxHandleAdornment = workspace ? Roblox::FindFirstChild(workspace, "BoxHandleAdornment") : 0;
    const uintptr_t posPart = workspace ? Roblox::FindFirstChild(workspace, "Position") : 0;

    if (boxHandleAdornment && posPart) {
        Helper::DoBasicScan(BasicScanConfig<uintptr_t>(
            "Adornee",
            "Misc",
            { boxHandleAdornment },
            { posPart }
        ));
    }
    else {
        Logger::Log(Logger::Level::Warning, "BoxHandleAdornment or Position test object missing; skipping Adornee scan.");
        addZero("Adornee", "Misc", "unsigned __int64");
    }

    const uintptr_t lineHandleAdornment = workspace ? Roblox::FindFirstChild(workspace, "LineHandleAdornment") : 0;
    const CFrame expectedLineCFrame(
        0.987480283f, -0.0185016468f, 0.156653807f,
        0.0284607131f, 0.997696877f, -0.061571151f,
        -0.155153841f, 0.0652587786f, 0.985732555f,
        2.42000008f, 8.92000008f, 0.523000002f
    );
    Helper::DoBasicScan(BasicScanConfig<CFrame>(
        "CFrame",
        "HandleAdornment",
        { lineHandleAdornment },
        { expectedLineCFrame }
    ));
}
