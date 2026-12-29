// RavEngine .rvea joint-animation deserializer (DeserializeJointAnimation in AnimationAsset.cpp; see rve_parsers.hpp).
#include "rve_parsers.hpp"
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
	// The loader reads its fixed header unconditionally before any check; skip inputs shorter than it (trivial over-read).
	if (size < sizeof(RavEngine::SerializedJointAnimationHeader)) return 0;
	std::vector<uint8_t> buf(data, data + size);
	try {
		auto a = RavEngine::DeserializeJointAnimation(std::span<uint8_t>(buf.data(), buf.size()));
		volatile auto n = a.tracks.size() + a.name.size();
		(void)n;
	} catch (const RavEngine::FatalError&) {}
	return 0;
}
