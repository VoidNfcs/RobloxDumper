#include "../globals.h"

// just deal with my different code style in this file
// - kitodoescode

namespace {
	struct MeshOffsetEntry {
		const char* name;
		const char* category;
		const char* type;
	};

	constexpr MeshOffsetEntry kMeshOffsets[] = {
		{ "LRUHolder", "MeshContentProvider", "unknown" },
		{ "MemEnforcedLRUCache", "LRUHolder", "unknown" },
		{ "Head", "MemEnforcedLRUCache", "unknown" },
		{ "Next", "LRUNode", "unknown" },
		{ "AssetID", "LRUNode", "unknown" },
		{ "CachedItem", "LRUNode", "unknown" },
		{ "FileMeshData", "CachedItem", "unknown" },
		{ "AABBMin", "FileMeshData", "unknown" },
		{ "AABBMax", "FileMeshData", "unknown" },
		{ "Vertices", "FileMeshData", "unknown" },
		{ "VerticesEnd", "FileMeshData", "unknown" },
		{ "Faces", "FileMeshData", "unknown" },
		{ "FacesEnd", "FileMeshData", "unknown" },
	};

	void fillMissingWithZero(const string& reason) {
		Logger::Log(Logger::Level::Warning, "MeshContentProvider: " + reason + "; filling missing offsets with zero.");
		for (const auto& entry : kMeshOffsets) {
			if (Globals::offsets.get(entry.name, entry.category).name.empty()) {
				Globals::offsets.add(entry.name, entry.category, 0, entry.type);
			}
		}
	}
}

void Dump::MeshContentProvider() {
	const auto mcp = Roblox::FindFirstChild(Globals::dataModel, "MeshContentProvider");

	if (!mcp) {
		fillMissingWithZero("Failed to find MeshContentProvider");
		return;
	}

	uintptr_t lrucache = 0; // MemEnforcedLRUCache pointer, not offset
	bool found = false;
	for (uintptr_t i = 0; i < 0x300 && !found; i += 0x8) {
		const uintptr_t lruholder = Mem::Read<uintptr_t>(mcp + i);
		if (!Mem::IsValid(lruholder)) continue;
		for (uintptr_t j = 0; j < 0x100; j += 0x8) {
			const uintptr_t candidate = Mem::Read<uintptr_t>(lruholder + j);
			if (!Mem::IsValid(candidate)) continue;
			const auto rttiName = rtti::get(candidate);
			if (!rttiName.empty() && rttiName.find("MemEnforcedLRUCache") != std::string::npos) {
				Globals::offsets.add("LRUHolder", "MeshContentProvider", i);
				Globals::offsets.add("MemEnforcedLRUCache", "LRUHolder", j);
				lrucache = candidate;
				found = true;
				break;
			}
		}
	}

	if (!found || !Mem::IsValid(lrucache)) {
		fillMissingWithZero("Failed to get MeshContentProvider::LRUHolder or LRUHolder::MemEnforcedLRUCache");
		return;
	}

	for (uintptr_t i = 0x8; i < 0x100; i += 0x8) {
		const uintptr_t ptr = Mem::Read<uintptr_t>(lrucache + i);
		if (!Mem::IsValid(ptr)) continue;
		const uintptr_t next = Mem::Read<uintptr_t>(ptr);
		const uintptr_t prev = Mem::Read<uintptr_t>(ptr + 0x8);
		if (Mem::IsValid(next) && Mem::IsValid(prev)) {
			Globals::offsets.add("Head", "MemEnforcedLRUCache", i);
			break;
		}
	}

	const uintptr_t head = Globals::offsets.get("Head", "MemEnforcedLRUCache").value; // offset
	if (!head) {
		fillMissingWithZero("Failed to get MemEnforcedLRUCache::Head");
		return;
	}

	const uintptr_t sentinel = Mem::Read<uintptr_t>(lrucache + head);
	if (!Mem::IsValid(sentinel)) {
		fillMissingWithZero("MemEnforcedLRUCache sentinel invalid");
		return;
	}

	const uintptr_t first_node = Mem::Read<uintptr_t>(sentinel);
	if (!Mem::IsValid(first_node) || sentinel == first_node) {
		fillMissingWithZero("MemEnforcedLRUCache is empty");
		return;
	}

	for (uintptr_t i = 0; i < 0x100; i += 0x8) {
		const auto str = Mem::ReadString(first_node + i);
		if (!str.empty() && str != "invalid_str" &&
			(str.find("rbxasset") != std::string::npos || str.find("http") != std::string::npos)) {
			Globals::offsets.add("Next", "LRUNode", 0x0);
			Globals::offsets.add("AssetID", "LRUNode", i);
			break;
		}
	}

	const uintptr_t assetid = Globals::offsets.get("AssetID", "LRUNode").value;
	if (!assetid) {
		fillMissingWithZero("Failed to get LRUNode::AssetID");
		return;
	}

	const std::string str = "rightleg";
	uintptr_t node = first_node;
	uintptr_t rightleg_node = 0;
	for (uintptr_t i = 0; i < 0x2000 && node != sentinel && node != 0; i++) {
		const auto id = Mem::ReadString(node + assetid);
		if (!id.empty() && id != "invalid_str" && id.find(str) != std::string::npos) {
			rightleg_node = node;
			break;
		}
		const uintptr_t next = Mem::Read<uintptr_t>(node);
		if (!Mem::IsValid(next) || next == node) break;
		node = next;
	}

	if (!Mem::IsValid(rightleg_node)) {
		fillMissingWithZero("Failed to get rightleg in LRUCache");
		return;
	}

	found = false;
	const Vector3 expected_min(-0.5f, -1.0f, -0.5f);
	const float expected[3] = { expected_min.x, expected_min.y, expected_min.z };
	uintptr_t fmd_ptr = 0; // pointer to filemeshdata of rightleg node
	for (uintptr_t i = 0; i < 0x100 && !found; i += 0x8) {
		if (!i || i == assetid) continue;
		const uintptr_t cached_item = Mem::Read<uintptr_t>(rightleg_node + i);
		if (!Mem::IsValid(cached_item)) continue;
		const uintptr_t vtable = Mem::Read<uintptr_t>(cached_item);
		if (!Mem::IsValid(vtable)) continue;
		if (vtable < Globals::baseAddress || vtable >= Globals::baseAddress + 0x10000000) continue;
		for (uintptr_t j = 0x8; j < 0x100 && !found; j += 0x8) {
			const uintptr_t filemeshdata = Mem::Read<uintptr_t>(cached_item + j);
			if (!Mem::IsValid(filemeshdata)) continue;
			for (uintptr_t k = 0; k < 0x300; k += 0x4) {
				bool all_match = true;
				for (size_t l = 0; l < 3; l++) {
					const float val = Mem::Read<float>(filemeshdata + k + (l * 4));
					if (std::isnan(val) || std::isinf(val) || std::abs(val - expected[l]) >= 0.01f) {
						all_match = false;
						break;
					}
				}
				if (all_match) {
					fmd_ptr = filemeshdata;
					Globals::offsets.add("CachedItem", "LRUNode", i);
					Globals::offsets.add("FileMeshData", "CachedItem", j);
					Globals::offsets.add("AABBMin", "FileMeshData", k);
					Globals::offsets.add("AABBMax", "FileMeshData", k + 12);
					found = true;
					break;
				}
			}
		}
	}

	if (!fmd_ptr || !found) {
		fillMissingWithZero("Failed to get LRUNode::CachedItem or CachedItem::FileMeshData or FileMeshData::AABBMin or FileMeshData::AABBMax");
		return;
	}

	const size_t vert_bytes = 0x690;
	const size_t face_bytes = 0x210;

	size_t verts = SIZE_MAX;
	for (uintptr_t i = 0; i < 0x100; i += 0x8) {
		const uintptr_t start = Mem::Read<uintptr_t>(fmd_ptr + i);
		const uintptr_t end = Mem::Read<uintptr_t>(fmd_ptr + i + 0x8);
		if (start && end &&
			Mem::IsValid(start) && Mem::IsValid(end) &&
			end >= start && (end - start) == vert_bytes) {
			verts = i;
			break;
		}
	}

	if (verts == SIZE_MAX) {
		fillMissingWithZero("Failed to get FileMeshData::Vertices");
		return;
	}

	size_t faces = SIZE_MAX;
	for (uintptr_t i = static_cast<uintptr_t>(verts) + 0x10; i < 0x100; i += 0x8) {
		const uintptr_t start = Mem::Read<uintptr_t>(fmd_ptr + i);
		const uintptr_t end = Mem::Read<uintptr_t>(fmd_ptr + i + 0x8);
		if (start && end &&
			Mem::IsValid(start) && Mem::IsValid(end) &&
			end >= start && (end - start) == face_bytes) {
			faces = i;
			break;
		}
	}

	if (faces == SIZE_MAX) {
		fillMissingWithZero("Failed to get FileMeshData::Faces");
		return;
	}

	Globals::offsets.add("Vertices", "FileMeshData", verts);
	Globals::offsets.add("VerticesEnd", "FileMeshData", verts + 0x8);
	Globals::offsets.add("Faces", "FileMeshData", faces);
	Globals::offsets.add("FacesEnd", "FileMeshData", faces + 0x8);
}
