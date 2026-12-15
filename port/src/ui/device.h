// The drawing device: what the original asks of Direct3D (DrawPrimitive with
// transformed-and-lit vertices, render states, textures), on OpenGL through SDL3.
//
// The original transforms and lights every vertex itself (Render_DrawObject,
// ProcessDrawCommands, DrawTiledBackground) and hands Direct3D screen-space vertices
// (D3DTLVERTEX: x, y, z in 0..1, 1/w, diffuse, specular, u, v). So the device only
// rasterizes: a vertex goes to OpenGL as (x, y, z, 1) / rhw, which gives the same
// perspective-correct texturing.
#pragma once

#include "ui/bmp.h"

#include <cstdint>
#include <vector>

struct SDL_Window;

namespace ig2::ui {

struct TLVertex {
    float x = 0, y = 0, z = 0, rhw = 1;
    uint32_t diffuse = 0xffffffff; // 0xAARRGGBB
    uint32_t specular = 0;
    float u = 0, v = 0;
};

// D3DBLEND values, as the original passes them.
enum Blend : int { kZero = 1, kOne = 2, kSrcColor = 3, kInvSrcColor = 4, kSrcAlpha = 5, kInvSrcAlpha = 6 };

struct RenderState {
    bool blend = false;
    int src = kOne, dst = kZero;
    bool z_enable = true, z_write = true;
    bool linear = true; // D3DTFG_LINEAR (2); else point (1)
    bool clamp = false; // D3DTADDRESS_CLAMP (3); else wrap
};

struct Texture {
    unsigned id = 0; // GL name, 0 = none (Direct3D's null texture: the diffuse colour alone)
    int w = 0, h = 0;
};

class Device {
public:
    // Creates the GL context on the window. Throws std::runtime_error.
    void init(SDL_Window* window);
    void shutdown();

    // The game's screen: g_ScreenWidth x g_ScreenHeight pixels, a 4:3 area centred in
    // the window's drawable size. Call each frame (the window may have changed).
    void begin_frame();
    void end_frame();
    int width() const { return w_; }
    int height() const { return h_; }

    Texture create_texture(const Image& im);
    void destroy_texture(Texture& t);

    // the screen as drawn so far (RGBA, top row first)
    Image read_pixels() const;
    // ReadScreenPixel (0x4986f0): one pixel of the screen as drawn so far, red in the
    // low byte, then green, then blue
    uint32_t read_pixel(int x, int y) const;

    void clear(uint32_t argb);
    void clear_z();

    // A triangle list (n a multiple of 3), or indexed triangles.
    void draw(const RenderState& rs, const Texture* tex, const TLVertex* v, int n);
    void draw_indexed(const RenderState& rs, const Texture* tex, const TLVertex* v, const uint16_t* idx, int n_idx);
    // A line list (D3DPT_LINELIST), n a multiple of 2.
    void draw_lines(const RenderState& rs, const Texture* tex, const TLVertex* v, int n);

private:
    bool lines_ = false;
    void apply(const RenderState& rs, const Texture* tex);
    void submit(const TLVertex* v, int n, const uint16_t* idx, int n_idx);
    SDL_Window* window_ = nullptr;
    void* gl_ = nullptr;
    int w_ = 640, h_ = 480;
    int x0_ = 0, y0_ = 0;
    std::vector<float> pos_, uv_;
    std::vector<uint8_t> col_;
};

} // namespace ig2::ui
