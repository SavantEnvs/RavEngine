// RavEngine .rvem mesh deserializer (MeshAsset::DeserializeMeshFromMemory; see rve_parsers.hpp).
#include "rve_parsers.hpp"
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
	// The loaders read their fixed header unconditionally before any check, so an input shorter than it is a trivial
	// over-read of every call; start from inputs that hold a whole header so the fuzzer reaches the count-driven reads.
	if (size < sizeof(RavEngine::SerializedMeshDataHeader)) return 0;
	std::vector<uint8_t> buf(data, data + size);  // exact-size heap copy so ASan sees every overread
	try {
		auto r = RavEngine::DeserializeMeshFromMemory(std::span<uint8_t>(buf.data(), buf.size()));
		volatile auto n = r.first.positions.size() + r.first.indices.size() + r.second;
		(void)n;
	} catch (const RavEngine::FatalError&) {}
	return 0;
}
