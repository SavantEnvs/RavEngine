// The pure-parsing parts of RavEngine's binary asset loaders, copied VERBATIM from
//   src/MeshAsset.cpp      MeshAsset::DeserializeMeshFromMemory
//   src/SkeletonAsset.cpp  DeserializeSkeleton
//   src/AnimationAsset.cpp DeserializeJointAnimation
// (the real translation units need GetApp(), the GPU and the engine headers). The header structs come from
// include/RavEngine/{Mesh,Skeleton,Animation}.hpp; Debug::Fatal is stubbed to throw so a bad magic does not abort.
#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <vector>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace RavEngine {
template <typename T> using Vector = std::vector<T>;
template <typename T, size_t N> using Array = std::array<T, N>;
struct FatalError {};
namespace Debug { [[noreturn]] inline void Fatal(const char*) { throw FatalError{}; } }

using VertexAttrib_t = uint8_t;
struct SerializedMeshDataHeader {
	const std::array<char, 4> header = {'r','v','e','m'};
	uint32_t numVertices = 0;
	uint32_t numIndicies = 0;
	VertexAttrib_t attributes = 0;
	constexpr static VertexAttrib_t
		SkinnedMeshBit = 1 << 0, hasPositionsBit = 1 << 1, hasNormalsBit = 1 << 2, hasTangentsBit = 1 << 3,
		hasBitangentsBit = 1 << 4, hasUV0Bit = 1 << 5, hasLightmapUVBit = 1 << 6;
};
struct MeshAttributes { bool position = false, normal = false, tangent = false, bitangent = false, uv0 = false, lightmapUV = false; };
struct MeshPart {
	Vector<uint32_t> indices;
	Vector<glm::vec3> positions, normals, tangents, bitangents;
	Vector<glm::vec2> uv0, lightmapUVs;
	MeshAttributes attributes;
	void ReserveVerts(uint32_t size) {
		positions.reserve(size); normals.reserve(size); tangents.reserve(size);
		bitangents.reserve(size); uv0.reserve(size); lightmapUVs.reserve(size);
	}
};

struct SerializedSkeletonDataHeader {
	Array<char, 4> header = {'r','v','e','s'};
	uint32_t numBones = 0;
};
struct BoneTransform { glm::quat rotation; glm::vec3 translation, scale; };
struct SerializedSkeleton {
	struct Bone { BoneTransform transform; std::string name; };
	Vector<Bone> allBones;
	Vector<Vector<uint16_t>> childrenMap;
};
struct SkeletonData {
	struct Bone { BoneTransform transform; std::string name; Vector<Bone> children; };
	Bone root;
};

template <typename T> struct TKey { T value; float time = 0; };
using TranslationKey = TKey<glm::vec3>;
using ScaleKey = TranslationKey;
using RotationKey = TKey<glm::quat>;
struct JointAnimationTrack { Vector<TranslationKey> translations; Vector<RotationKey> rotations; Vector<ScaleKey> scales; };
struct JointAnimation { Vector<JointAnimationTrack> tracks; std::string name; float duration = 0; float ticksPerSecond = 0; };
struct SerializedJointAnimationHeader {
	const Array<char, 4> header = {'r','v','e','a'};
	float duration = 0;
	float ticksPerSecond = 0;
	uint32_t numTracks = 0;
	uint16_t nameLength = 0;
};
struct SerializedJointAnimationTrackHeader { uint32_t numTranslations = 0, numRotations = 0, numScales = 0; };

// ---- MeshAsset.cpp (verbatim body) ----
inline std::pair<MeshPart, uint32_t> DeserializeMeshFromMemory(const std::span<uint8_t> mem)
{
	uint8_t* fp = mem.data();
	SerializedMeshDataHeader header = *reinterpret_cast<SerializedMeshDataHeader*>(fp);
	fp += sizeof(SerializedMeshDataHeader);

	// check header
	if (strncmp(header.header.data(), "rvem", sizeof("rvem") - 1) != 0) {
		Debug::Fatal("Header does not match, data is not a mesh!");
	}

	MeshPart mesh;
	mesh.indices.reserve(header.numIndicies);
	mesh.ReserveVerts(header.numVertices);

	auto loadMeshProperty = [&fp, &header](auto&& destination) {
		for (int i = 0; i < header.numVertices; i++) {
			std::remove_reference_t<decltype(destination[0])> prop = *reinterpret_cast<decltype(prop)*>(fp);
			destination.push_back(prop);
			fp += sizeof(prop);
		}
	};

	// load vertices
	if (header.attributes & SerializedMeshDataHeader::hasPositionsBit) {
		mesh.attributes.position = true;
		loadMeshProperty(mesh.positions);
	}
	if (header.attributes & SerializedMeshDataHeader::hasNormalsBit) {
		mesh.attributes.normal = true;
		loadMeshProperty(mesh.normals);
	}
	if (header.attributes & SerializedMeshDataHeader::hasTangentsBit) {
		mesh.attributes.tangent = true;
		loadMeshProperty(mesh.tangents);
	}
	if (header.attributes & SerializedMeshDataHeader::hasBitangentsBit) {
		mesh.attributes.bitangent = true;
		loadMeshProperty(mesh.bitangents);
	}
	if (header.attributes & SerializedMeshDataHeader::hasUV0Bit) {
		mesh.attributes.uv0 = true;
		loadMeshProperty(mesh.uv0);
	}
	if (header.attributes & SerializedMeshDataHeader::hasLightmapUVBit) {
		mesh.attributes.lightmapUV = true;
		loadMeshProperty(mesh.lightmapUVs);
	}

	for (int i = 0; i < header.numIndicies; i++) {
		uint32_t ind = *reinterpret_cast<decltype(ind)*>(fp);
		mesh.indices.push_back(ind);

		fp += sizeof(ind);
	}

	return { mesh, fp - mem.data()};
}

// ---- SkeletonAsset.cpp (verbatim body) ----
inline SkeletonData DeserializeSkeleton(std::span<uint8_t> binaryData) {
	uint8_t* fp = binaryData.data();

	SerializedSkeletonDataHeader header = *reinterpret_cast<decltype(header)*>(fp);
	fp += sizeof(header);

	// check header
	if (strncmp(header.header.data(), "rves", sizeof("rves") - 1) != 0) {
		Debug::Fatal("Header does not match, data is not a mesh!");
	}

	SerializedSkeleton deserialized;
	deserialized.allBones.reserve(header.numBones);
	deserialized.childrenMap.reserve(header.numBones);

	// Get bone transforms
	for (uint32_t i = 0; i < header.numBones; i++) {
		BoneTransform transform = *reinterpret_cast<decltype(transform)*>(fp);
		fp += sizeof(transform);
        deserialized.allBones.push_back({transform});
	}
	// get bone names
	for (uint32_t i = 0; i < header.numBones; i++) {
		uint16_t length = *reinterpret_cast<decltype(length)*>(fp);
		fp += sizeof(length);
		auto& name = deserialized.allBones[i].name;
		name.reserve(length);
		for (int i = 0; i < length; i++) {
			name += (char(*fp));
			fp++;
		}
	}
	// get bone children
	for (uint32_t i = 0; i < header.numBones; i++) {
		uint16_t numchildren = *reinterpret_cast<decltype(numchildren)*>(fp);
		fp += sizeof(numchildren);

		auto& vec = deserialized.childrenMap.emplace_back();
		vec.reserve(numchildren);
		for (int i = 0; i < numchildren; i++) {
			uint16_t childIdx = *reinterpret_cast<decltype(childIdx)*>(fp);
			fp += sizeof(childIdx);
			vec.push_back(childIdx);
		}
	}

	auto deserializeBone = [&deserialized](SkeletonData::Bone& bone, uint32_t index, auto&& fn) -> void {
		auto& boneData = deserialized.allBones[index];
		auto& childData = deserialized.childrenMap[index];

		bone.name = boneData.name;
		bone.transform = boneData.transform;

		bone.children.reserve(childData.size());
		for (const auto childIdx : childData) {
			auto& childbone = bone.children.emplace_back();
			fn(childbone, childIdx, fn);
		}
	};

	SkeletonData data;
	// we know the root bone is the first one
	deserializeBone(data.root,0, deserializeBone);

	return data;
}

// ---- AnimationAsset.cpp (verbatim bodies) ----
template<typename T>
T ReadBytesFromMem(uint8_t*& fp) {
	T val = *reinterpret_cast<T*>(fp);
	fp += sizeof(T);
	return val;
}

template<typename T>
void ReadNFromMem(uint8_t*& fp, T* dest, uint32_t count) {
	auto nbytes = count * sizeof(T);
	std::memcpy(dest, fp, nbytes);
	fp += nbytes;
}

inline JointAnimation DeserializeJointAnimation(const std::span<uint8_t> data) {
	uint8_t* fp = data.data();
	auto header = ReadBytesFromMem<SerializedJointAnimationHeader>(fp);

	// check header
	if (strncmp(header.header.data(), "rvea", sizeof("rvea") - 1) != 0) {
		Debug::Fatal("Header does not match, data is not a mesh!");
	}

	JointAnimation anim{
		.duration = header.duration,
        .ticksPerSecond = header.ticksPerSecond
	};
	anim.tracks.reserve(header.numTracks);
	anim.name.resize(header.nameLength);

	// read the track name
	memcpy(anim.name.data(), fp, anim.name.size());
	fp += anim.name.size();

	for (int i = 0; i < header.numTracks; i++) {
		auto header = ReadBytesFromMem<SerializedJointAnimationTrackHeader>(fp);
		auto& track = anim.tracks.emplace_back();
		track.translations.resize(header.numTranslations);
		track.rotations.resize(header.numRotations);
		track.scales.resize(header.numScales);

		ReadNFromMem(fp, track.translations.data(), header.numTranslations);
		ReadNFromMem(fp, track.rotations.data(), header.numRotations);
		ReadNFromMem(fp, track.scales.data(), header.numScales);
	}

	return anim;
}
}  // namespace RavEngine
