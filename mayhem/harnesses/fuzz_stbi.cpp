// Fuzzes stb_image as used by RavEngine's Texture loader (stbi_load, forced to 4 channels).
#include <stb_image.h>
#include <cstdint>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size == 0 || size > 0x7fffffff) return -1;   // stbi_load_from_memory takes an int length
    int w = 0, h = 0, c = 0;
    unsigned char* px = stbi_load_from_memory(data, (int)size, &w, &h, &c, 4);
    if (px) {
        // Only the first byte is touched: the library's own allocation and decode are what is fuzzed.
        volatile unsigned char sink = px[0];
        (void)sink;
        stbi_image_free(px);
    }
    return 0;
}
