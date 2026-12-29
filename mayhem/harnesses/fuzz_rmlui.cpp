// Fuzzes RmlUi (deps/RmlUi, the engine's UI layer) over the two text formats RavEngine feeds it from
// asset files: an RCSS stylesheet (StyleSheetContainer::LoadStyleSheetContainer) and an RML document
// (Context::LoadDocumentFromMemory, with inline <style>), followed by a Context::Update so selectors,
// property parsing and decorators are resolved. The file interface serves nothing (no file reads).
#include <RmlUi/Core.h>
#include <RmlUi/Core/FontEngineInterface.h>
#include <RmlUi/Core/StreamMemory.h>
#include <RmlUi/Core/StyleSheetContainer.h>
#include <cstdint>
#include <cstdlib>
#include <string>

namespace {
struct NullFiles : Rml::FileInterface {
    Rml::FileHandle Open(const Rml::String&) override { return 0; }
    void Close(Rml::FileHandle) override {}
    size_t Read(void*, size_t, Rml::FileHandle) override { return 0; }
    bool Seek(Rml::FileHandle, long, int) override { return false; }
    size_t Tell(Rml::FileHandle) override { return 0; }
};
struct Sys : Rml::SystemInterface {
    double GetElapsedTime() override { return 0.0; }
    bool LogMessage(Rml::Log::Type, const Rml::String&) override { return true; }
};
struct NullRender : Rml::RenderInterface {
    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex>, Rml::Span<const int>) override { return 1; }
    void RenderGeometry(Rml::CompiledGeometryHandle, Rml::Vector2f, Rml::TextureHandle) override {}
    void ReleaseGeometry(Rml::CompiledGeometryHandle) override {}
    Rml::TextureHandle LoadTexture(Rml::Vector2i& d, const Rml::String&) override { d = {1, 1}; return 0; }
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte>, Rml::Vector2i) override { return 0; }
    void ReleaseTexture(Rml::TextureHandle) override {}
    void EnableScissorRegion(bool) override {}
    void SetScissorRegion(Rml::Rectanglei) override {}
};
// RmlUi needs a font engine to initialise; this one has no fonts (text measures as empty).
struct NoFonts : Rml::FontEngineInterface {};
NoFonts g_fonts; NullFiles g_files; Sys g_sys; NullRender g_render;
Rml::Context* g_ctx = nullptr;
}

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    Rml::SetFontEngineInterface(&g_fonts);
    Rml::SetFileInterface(&g_files);
    Rml::SetSystemInterface(&g_sys);
    Rml::SetRenderInterface(&g_render);
    if (!Rml::Initialise()) return 1;
    // RmlUi requires Shutdown() before its statics are destroyed (as the engine does on teardown);
    // without it every normal process exit is a use-after-free in ~ElementInstancerElement, so each
    // replayed input would look like a crash. atexit handlers run before those static destructors.
    std::atexit([] { Rml::Shutdown(); });
    g_ctx = Rml::CreateContext("fuzz", Rml::Vector2i(640, 480));
    return g_ctx ? 0 : 1;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    {
        Rml::StreamMemory stream(reinterpret_cast<const Rml::byte*>(data), size);
        Rml::StyleSheetContainer sheet;
        sheet.LoadStyleSheetContainer(&stream);
    }
    // Each input starts from an empty context: documents are unloaded afterwards.
    g_ctx->LoadDocumentFromMemory(std::string(reinterpret_cast<const char*>(data), size));
    g_ctx->Update();
    g_ctx->UnloadAllDocuments();
    g_ctx->Update();
    return 0;
}
