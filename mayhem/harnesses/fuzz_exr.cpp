// Fuzzes tinyexr as RavEngine's Texture::InitFromEXR does: LoadEXRFromMemory on the file bytes.
#include <tinyexr.h>
#include <cstdint>
#include <cstdlib>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size == 0) return -1;
    int w = 0, h = 0;
    float* rgba = nullptr;
    const char* err = nullptr;
    int rc = LoadEXRFromMemory(&rgba, &w, &h, data, size, &err);
    if (rc == TINYEXR_SUCCESS) free(rgba);
    if (err) FreeEXRErrorMessage(err);
    return 0;
}
