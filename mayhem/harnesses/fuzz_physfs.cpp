// Fuzzes PhysicsFS (deps/physfs), the archive layer under RavEngine's VirtualFileSystem
// (src/VirtualFileSystem.cpp mounts the game's asset archive with PHYSFS_mount). The input is mounted
// as an in-memory archive (ZIP, 7z, GRP, WAD, ISO9660, ... — PhysFS probes every archiver), then
// every entry is enumerated, stat'ed and read back, as the engine's FileContentsAt does.
#include <physfs.h>
#include <cstdint>
#include <cstdlib>
#include <string>

namespace {
int g_budget;  // entries visited per input (bounds pathological directory trees)

PHYSFS_EnumerateCallbackResult visit(void*, const char* dir, const char* name) {
    if (--g_budget < 0) return PHYSFS_ENUM_STOP;
    std::string path = std::string(dir) + (*dir && dir[std::string(dir).size() - 1] != '/' ? "/" : "") + name;
    PHYSFS_Stat st;
    if (!PHYSFS_stat(path.c_str(), &st)) return PHYSFS_ENUM_OK;
    if (st.filetype == PHYSFS_FILETYPE_DIRECTORY) {
        PHYSFS_enumerate(path.c_str(), visit, nullptr);
    } else if (PHYSFS_File* f = PHYSFS_openRead(path.c_str())) {
        char buf[4096];
        PHYSFS_sint64 total = 0;
        PHYSFS_fileLength(f);
        for (PHYSFS_sint64 n; total < (1 << 20) && (n = PHYSFS_readBytes(f, buf, sizeof buf)) > 0;) total += n;
        PHYSFS_seek(f, 0);
        PHYSFS_readBytes(f, buf, 16);
        PHYSFS_close(f);
    }
    return PHYSFS_ENUM_OK;
}
}

extern "C" int LLVMFuzzerInitialize(int*, char*** argv) {
    if (!PHYSFS_init((*argv)[0])) return 1;
    std::atexit([] { PHYSFS_deinit(); });
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (!PHYSFS_mountMemory(data, size, nullptr, "fuzz.zip", "/", 0)) return 0;
    g_budget = 256;
    PHYSFS_enumerate("/", visit, nullptr);
    PHYSFS_unmount("fuzz.zip");
    return 0;
}
