// Known-answer checks for the vendored parsers the fuzz harnesses cover. Built with the project's
// normal flags (no sanitizers) by build.sh; mayhem/test.sh runs it and diffs the output against
// mayhem/selftest.expected, so a neutered or no-op build fails.
#include <dds.hpp>
#include <stb_image.h>
#include <tinyexr.h>
#include <simdjson.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <vector>
#include <fstream>
#include <iterator>
#include "harnesses/rve_parsers.hpp"

static void put32(std::vector<uint8_t>& v, uint32_t x) { for (int i = 0; i < 4; i++) v.push_back((x >> (8 * i)) & 0xff); }

int main() {
    // DDS: 8x8 DXT1 with 4 mips = 32+8+8+8 bytes (4x4 min block 8 bytes: 8x8->32, 4x4->8, 2x2->8, 1x1->8).
    {
        std::vector<uint8_t> f;
        put32(f, 0x20534444); put32(f, 124); put32(f, 0x1007 | 0x20000);
        put32(f, 8); put32(f, 8); put32(f, 32); put32(f, 0); put32(f, 4);
        for (int i = 0; i < 11; i++) put32(f, 0);
        put32(f, 32); put32(f, 4); put32(f, 0x31545844 /*DXT1*/);
        for (int i = 0; i < 5; i++) put32(f, 0);
        put32(f, 0x1000); for (int i = 0; i < 4; i++) put32(f, 0);
        f.resize(f.size() + 56, 0xAB);
        dds::Image img;
        auto r = dds::readImage(f.data(), f.size(), &img);
        std::printf("dds result=%d w=%u h=%u mips=%u fmt=%d\n", (int)r, img.width, img.height, img.numMips, (int)img.format);
        for (auto& m : img.mipmaps) std::printf("dds mip size=%zu\n", (size_t)m.size());
        std::vector<uint8_t> bad = {'D', 'D', 'S', 'X', 0, 0};
        dds::Image img2;
        std::printf("dds bad=%d\n", (int)dds::readImage(bad.data(), bad.size(), &img2));
    }
    // stb_image: 2x1 24-bit uncompressed TGA, pixels BGR (0,0,255) and (255,0,0). (BMP is avoided: stb's
    // BMP loader reports "bad offset" for every 24/32-bit BMP read from memory in this vendored version.)
    {
        const unsigned char tga[] = {0,0,2, 0,0,0,0,0, 0,0,0,0, 2,0, 1,0, 24, 0x20, 0,0,255, 255,0,0};
        int w, h, c;
        unsigned char* px = stbi_load_from_memory(tga, sizeof tga, &w, &h, &c, 4);
        if (px) std::printf("stbi w=%d h=%d px0=%d,%d,%d,%d px1=%d,%d,%d,%d\n", w, h, px[0], px[1], px[2], px[3], px[4], px[5], px[6], px[7]);
        else std::printf("stbi failed: %s\n", stbi_failure_reason());
        stbi_image_free(px);
        const unsigned char junk[] = {1, 2, 3, 4};
        std::printf("stbi junk=%p\n", (void*)stbi_load_from_memory(junk, 4, &w, &h, &c, 4));
    }
    // tinyexr: version header "v/1\x01", version 2 with the tiled flag.
    {
        const unsigned char hdr[] = {0x76, 0x2f, 0x31, 0x01, 0x02, 0x02, 0x00, 0x00};
        EXRVersion v;
        int rc = ParseEXRVersionFromMemory(&v, hdr, sizeof hdr);
        std::printf("exr rc=%d version=%d tiled=%d\n", rc, v.version, v.tiled);
        const unsigned char bad[] = {0, 1, 2, 3, 4, 5, 6, 7};
        std::printf("exr bad=%d\n", ParseEXRVersionFromMemory(&v, bad, sizeof bad));
        static const unsigned char exr[] = {118,47,49,1,2,0,0,0,99,104,97,110,110,101,108,115,0,99,104,108,105,115,116,0,55,0,0,0,66,0,1,0,0,0,0,0,0,0,1,0,0,0,1,0,0,0,71,0,1,0,0,0,0,0,0,0,1,0,0,0,1,0,0,0,82,0,1,0,0,0,0,0,0,0,1,0,0,0,1,0,0,0,0,99,111,109,112,114,101,115,115,105,111,110,0,99,111,109,112,114,101,115,115,105,111,110,0,1,0,0,0,0,100,97,116,97,87,105,110,100,111,119,0,98,111,120,50,105,0,16,0,0,0,0,0,0,0,0,0,0,0,1,0,0,0,1,0,0,0,100,105,115,112,108,97,121,87,105,110,100,111,119,0,98,111,120,50,105,0,16,0,0,0,0,0,0,0,0,0,0,0,1,0,0,0,1,0,0,0,108,105,110,101,79,114,100,101,114,0,108,105,110,101,79,114,100,101,114,0,1,0,0,0,0,112,105,120,101,108,65,115,112,101,99,116,82,97,116,105,111,0,102,108,111,97,116,0,4,0,0,0,0,0,128,63,115,99,114,101,101,110,87,105,110,100,111,119,67,101,110,116,101,114,0,118,50,102,0,8,0,0,0,0,0,0,0,0,0,0,0,115,99,114,101,101,110,87,105,110,100,111,119,87,105,100,116,104,0,102,108,111,97,116,0,4,0,0,0,0,0,128,63,0,73,1,0,0,0,0,0,0,93,1,0,0,0,0,0,0,0,0,0,0,12,0,0,0,0,0,0,0,0,56,0,56,0,60,0,60,1,0,0,0,12,0,0,0,0,0,0,0,0,56,0,56,0,60,0,60};
        float* rgba = nullptr; int ew = 0, eh = 0; const char* err = nullptr;
        int lr = LoadEXRFromMemory(&rgba, &ew, &eh, exr, sizeof exr, &err);
        if (lr == TINYEXR_SUCCESS)
            std::printf("exr load w=%d h=%d p0=%.2f,%.2f,%.2f,%.2f p3=%.2f,%.2f,%.2f,%.2f\n", ew, eh, rgba[0], rgba[1], rgba[2], rgba[3], rgba[12], rgba[13], rgba[14], rgba[15]);
        else std::printf("exr load failed %d\n", lr);
        free(rgba);
    }
    // simdjson: DOM and On Demand.
    {
        using namespace simdjson;
        padded_string js(std::string_view(R"({"a":[1,2,3],"b":{"c":"hi"},"d":2.5})"));
        dom::parser p;
        int64_t sum = 0;
        for (int64_t x : p.parse(js)["a"].get_array()) sum += x;
        std::string_view c = p.parse(js)["b"]["c"];
        std::printf("simdjson sum=%lld c=%.*s\n", (long long)sum, (int)c.size(), c.data());
        ondemand::parser op;
        auto doc = op.iterate(js);
        double d = doc["d"].get_double();
        std::printf("simdjson d=%.1f\n", d);
        padded_string bad(std::string_view("{\"a\":"));
        dom::parser p2;
        std::printf("simdjson bad=%d\n", p2.parse(bad).error() != SUCCESS);
    }
    // RavEngine asset deserializers: parse the seed files committed under mayhem/fuzz_rve*/testsuite.
    {
        auto slurp = [](const char* path) { std::ifstream f(std::string(MAYHEM_DIR) + "/" + path, std::ios::binary); return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {}); };
        auto m = slurp("fuzz_rvem/testsuite/tri.rvem");
        auto mr = RavEngine::DeserializeMeshFromMemory(std::span<uint8_t>(m.data(), m.size()));
        std::printf("rvem verts=%zu idx=%zu used=%u p2=%.1f,%.1f,%.1f i2=%u\n", mr.first.positions.size(), mr.first.indices.size(), mr.second,
                    mr.first.positions[2].x, mr.first.positions[2].y, mr.first.positions[2].z, mr.first.indices[2]);
        auto s = slurp("fuzz_rveskel/testsuite/two_bones.rves");
        auto sk = RavEngine::DeserializeSkeleton(std::span<uint8_t>(s.data(), s.size()));
        std::printf("rves root=%s children=%zu child=%s ty=%.1f\n", sk.root.name.c_str(), sk.root.children.size(), sk.root.children[0].name.c_str(), sk.root.children[0].transform.translation.y);
        auto a = slurp("fuzz_rveanim/testsuite/walk.rvea");
        auto an = RavEngine::DeserializeJointAnimation(std::span<uint8_t>(a.data(), a.size()));
        std::printf("rvea name=%s dur=%.1f tps=%.1f tracks=%zu t=%zu r=%zu s=%zu t1x=%.1f\n", an.name.c_str(), an.duration, an.ticksPerSecond, an.tracks.size(),
                    an.tracks[0].translations.size(), an.tracks[0].rotations.size(), an.tracks[0].scales.size(), an.tracks[0].translations[1].value.x);
    }
    return 0;
}
