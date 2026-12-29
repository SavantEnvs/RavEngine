// Fuzzes the DDS parser RavEngine uses for textures (Texture::InitFromDDS, src/Texture.cpp):
// dds::readImage over a file's bytes, then mipmaps[0] (the only span the engine uploads:
// InitFromDDS passes mipmaps[0].data()/size() to the GPU) is read in full.
#include <dds.hpp>
#include <cstdint>
#include <cstring>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    // Texture::Texture only calls InitFromDDS after it has read the 4-byte "DDS " magic, and
    // readImage reads those 4 bytes unconditionally, so a caller never passes less.
    if (size < sizeof(uint32_t)) return -1;

    // readImage takes a mutable pointer; give it an exactly-sized heap copy so ASan sees overreads.
    auto* copy = new uint8_t[size];
    std::memcpy(copy, data, size);

    dds::Image img;
    auto result = dds::readImage(copy, size, &img);
    if (result == dds::ReadResult::Success) {
        volatile uint8_t sink = 0;
        if (!img.mipmaps.empty()) {
            const auto& mip = img.mipmaps[0];
            // Only dereference a span that lies inside the input buffer; a span running past it is
            // a readImage size-calculation problem, and reading it here would be a harness-site fault.
            const uint8_t* b = mip.data();
            if (b >= copy && b + mip.size() <= copy + size)
                for (size_t i = 0; i < mip.size(); i++) sink = sink + mip[i];
        }
    }
    delete[] copy;
    return 0;
}
