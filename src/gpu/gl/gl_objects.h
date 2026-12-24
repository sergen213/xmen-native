#pragma once
#include "gpu/gl/gl_api.h"
#include "gpu/gpu.h"
#include <algorithm>

namespace xmn::gpu::gl {
struct FormatInfo {
    GLenum internal = 0, format = 0, type = 0;
    GLenum srgb = 0;                 // internal format of the view for sRGB sampling, 0 when there is none
};
FormatInfo format_info(Format);
constexpr bool is_integer(Format f) { return f == Format::R32U || f == Format::RG32U; }

class GlTexture;
class GlBuffer;
class GlProgram;
// Objects without references wait here until the next begin_frame, so whatever the device still has bound stays valid.
// Objects that outlive the device are plainly deleted; their OpenGL side went with the context.
struct Graveyard {
    std::vector<GlTexture*> textures;
    std::vector<GlBuffer*> buffers;
    std::vector<GlProgram*> programs;
    bool open = true;
};
using Graves = std::shared_ptr<Graveyard>;

// `serial` is unique for the life of the device. State shadows compare serials, because OpenGL reuses names.
class GlTexture final : public Texture {
public:
    GlTexture(const TextureDesc& d, uint64_t number, Graves g) : Texture(d), serial(number), graves(std::move(g)) { desc_.name = ""; }
    uint32_t width(uint32_t level) const { return std::max(desc_.width >> level, 1u); }
    uint32_t height(uint32_t level) const { return std::max(desc_.height >> level, 1u); }
    const uint64_t serial;
    GLuint name = 0, srgb_view = 0;
    GLenum target = 0;
    uint64_t bytes = 0;
private:
    void dispose() override { if (graves->open) graves->textures.push_back(this); else delete this; }
    Graves graves;
};

class GlBuffer final : public Buffer {
public:
    GlBuffer(const BufferDesc& d, uint64_t number, Graves g) : Buffer(d), serial(number), graves(std::move(g)) { desc_.name = ""; }
    const uint64_t serial;
    GLuint name = 0;
    std::byte* mapped = nullptr;     // upload blocks only
private:
    void dispose() override { if (graves->open) graves->buffers.push_back(this); else delete this; }
    Graves graves;
};

class GlProgram final : public Program {
public:
    GlProgram(uint64_t number, Graves g) : serial(number), graves(std::move(g)) {}
    const uint64_t serial;
    GLuint name = 0;
    bool point_size = false;         // writes gl_PointSize
    bool stores = false;             // may write images or storage buffers
    uint8_t outputs = 0;             // bit mask of the colour targets it writes
private:
    void dispose() override { if (graves->open) graves->programs.push_back(this); else delete this; }
    Graves graves;
};

// Compiles GLSL and keeps linked programs on disk. A file belongs to one driver; after a driver update it is rewritten.
class ProgramCache {
public:
    void init(const Api&, const std::string& folder, std::string_view driver);
    // `fragment` may be empty. Returns 0 and the driver's text in `error` on failure.
    GLuint graphics(std::string_view vertex, std::string_view fragment, std::string& error);
    GLuint compute(std::string_view source, std::string& error);
    // From now on vertex stages turn the picture upside down, see GlDevice::init.
    void mirror() { mirrored_ = true; }
    uint32_t loaded() const { return loaded_; }
private:
    struct Stage { GLenum kind; std::string_view text; };
    GLuint make(std::span<const Stage>, std::string& error);
    GLuint compile(const Stage&, std::string& error);
    GLuint load(const std::string& path, uint64_t check);
    void store(const std::string& path, uint64_t check, GLuint program);
    const Api* gl_ = nullptr;
    std::string folder_;             // empty: no disk cache
    uint64_t driver_ = 0;
    uint32_t loaded_ = 0;
    bool mirrored_ = false;
};
} // namespace xmn::gpu::gl
