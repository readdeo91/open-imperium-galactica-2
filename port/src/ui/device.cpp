#include "ui/device.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include <algorithm>
#include <stdexcept>
#include <string>

namespace ig2::ui {

namespace {

GLenum gl_blend(int b)
{
    switch (b) {
    case kZero: return GL_ZERO;
    case kOne: return GL_ONE;
    case kSrcColor: return GL_SRC_COLOR;
    case kInvSrcColor: return GL_ONE_MINUS_SRC_COLOR;
    case kSrcAlpha: return GL_SRC_ALPHA;
    case kInvSrcAlpha: return GL_ONE_MINUS_SRC_ALPHA;
    case 7: return GL_DST_ALPHA;
    case 8: return GL_ONE_MINUS_DST_ALPHA;
    case 9: return GL_DST_COLOR;
    case 10: return GL_ONE_MINUS_DST_COLOR;
    default: return GL_ONE;
    }
}

} // namespace

void Device::init(SDL_Window* window)
{
    window_ = window;
    gl_ = SDL_GL_CreateContext(window);
    if (!gl_)
        throw std::runtime_error(std::string("SDL_GL_CreateContext: ") + SDL_GetError());
    SDL_GL_MakeCurrent(window, static_cast<SDL_GLContext>(gl_));
    SDL_GL_SetSwapInterval(1);
    glDisable(GL_LIGHTING);
    glShadeModel(GL_SMOOTH);
    glDepthFunc(GL_LEQUAL); // D3DCMP_LESSEQUAL, the device default
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE); // stage 0: texture x diffuse
}

void Device::shutdown()
{
    if (gl_)
        SDL_GL_DestroyContext(static_cast<SDL_GLContext>(gl_));
    gl_ = nullptr;
}

void Device::begin_frame()
{
    int ww = 640, wh = 480;
    SDL_GetWindowSizeInPixels(window_, &ww, &wh);
    // the largest 4:3 area of the window
    w_ = std::max(640, std::min(ww, wh * 4 / 3));
    h_ = w_ * 3 / 4;
    if (h_ > wh) {
        h_ = std::max(480, wh);
        w_ = h_ * 4 / 3;
    }
    glViewport(0, 0, ww, wh);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    const int x0 = (ww - w_) / 2, y0 = (wh - h_) / 2;
    x0_ = x0;
    y0_ = y0;
    glViewport(x0, y0, w_, h_);
    glScissor(x0, y0, w_, h_);
    glEnable(GL_SCISSOR_TEST);
    // screen pixels (y down) and z 0..1 to clip space
    const float m[16] = {2.0f / static_cast<float>(w_), 0, 0, 0, 0, -2.0f / static_cast<float>(h_), 0, 0, 0, 0, 2, 0, -1, 1, -1, 1};
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(m);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}

void Device::end_frame()
{
    SDL_GL_SwapWindow(window_);
}

Texture Device::create_texture(const Image& im)
{
    Texture t;
    t.w = im.w;
    t.h = im.h;
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, im.w, im.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, im.rgba.data());
    t.id = id;
    return t;
}

void Device::destroy_texture(Texture& t)
{
    if (t.id) {
        GLuint id = t.id;
        glDeleteTextures(1, &id);
    }
    t = {};
}

Image Device::read_pixels() const
{
    Image im;
    im.w = w_;
    im.h = h_;
    im.rgba.resize(static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_) * 4);
    std::vector<uint8_t> rows(im.rgba.size());
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(x0_, y0_, w_, h_, GL_RGBA, GL_UNSIGNED_BYTE, rows.data());
    const std::size_t stride = static_cast<std::size_t>(w_) * 4;
    for (int y = 0; y < h_; y++)
        std::copy_n(rows.data() + static_cast<std::size_t>(h_ - 1 - y) * stride, stride, im.rgba.data() + static_cast<std::size_t>(y) * stride);
    return im;
}

uint32_t Device::read_pixel(int x, int y) const
{
    uint8_t px[4] = {};
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(x0_ + x, y0_ + (h_ - 1 - y), 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    return (static_cast<uint32_t>(px[2]) * 0x100 + px[1]) * 0x100 + px[0];
}

void Device::clear(uint32_t argb)
{
    glClearColor(static_cast<float>((argb >> 16) & 255) / 255.0f, static_cast<float>((argb >> 8) & 255) / 255.0f,
                 static_cast<float>(argb & 255) / 255.0f, 1);
    glClear(GL_COLOR_BUFFER_BIT);
}

void Device::clear_z()
{
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
}

void Device::apply(const RenderState& rs, const Texture* tex)
{
    if (rs.blend) {
        glEnable(GL_BLEND);
        glBlendFunc(gl_blend(rs.src), gl_blend(rs.dst));
    } else
        glDisable(GL_BLEND);
    if (rs.z_enable)
        glEnable(GL_DEPTH_TEST);
    else
        glDisable(GL_DEPTH_TEST);
    glDepthMask(rs.z_write ? GL_TRUE : GL_FALSE);
    // the colour key (D3DRENDERSTATE_COLORKEYENABLE): texels keyed out carry alpha 0
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.0f);
    if (tex && tex->id) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, tex->id);
        const GLint f = rs.linear ? GL_LINEAR : GL_NEAREST;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
        const GLint a = rs.clamp ? GL_CLAMP_TO_EDGE : GL_REPEAT;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, a);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, a);
    } else
        glDisable(GL_TEXTURE_2D);
}

void Device::submit(const TLVertex* v, int n, const uint16_t* idx, int n_idx)
{
    if (n <= 0)
        return;
    pos_.resize(static_cast<std::size_t>(n) * 4);
    uv_.resize(static_cast<std::size_t>(n) * 2);
    col_.resize(static_cast<std::size_t>(n) * 4);
    const float sx = static_cast<float>(w_), sy = static_cast<float>(h_);
    (void)sx;
    (void)sy;
    for (int i = 0; i < n; i++) {
        const TLVertex& a = v[i];
        const float w = a.rhw > 1e-12f ? 1.0f / a.rhw : 1e12f;
        float* p = &pos_[static_cast<std::size_t>(i) * 4];
        p[0] = a.x * w;
        p[1] = a.y * w;
        p[2] = std::clamp(a.z, 0.0f, 1.0f) * w;
        p[3] = w;
        uv_[static_cast<std::size_t>(i) * 2] = a.u;
        uv_[static_cast<std::size_t>(i) * 2 + 1] = a.v;
        uint8_t* c = &col_[static_cast<std::size_t>(i) * 4];
        c[0] = static_cast<uint8_t>(a.diffuse >> 16);
        c[1] = static_cast<uint8_t>(a.diffuse >> 8);
        c[2] = static_cast<uint8_t>(a.diffuse);
        c[3] = static_cast<uint8_t>(a.diffuse >> 24);
    }
    glVertexPointer(4, GL_FLOAT, 0, pos_.data());
    glTexCoordPointer(2, GL_FLOAT, 0, uv_.data());
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, col_.data());
    if (idx)
        glDrawElements(GL_TRIANGLES, n_idx, GL_UNSIGNED_SHORT, idx);
    else
        glDrawArrays(lines_ ? GL_LINES : GL_TRIANGLES, 0, n);
}

void Device::draw_lines(const RenderState& rs, const Texture* tex, const TLVertex* v, int n)
{
    apply(rs, tex);
    lines_ = true;
    submit(v, n, nullptr, 0);
    lines_ = false;
}

void Device::draw(const RenderState& rs, const Texture* tex, const TLVertex* v, int n)
{
    apply(rs, tex);
    submit(v, n, nullptr, 0);
}

void Device::draw_indexed(const RenderState& rs, const Texture* tex, const TLVertex* v, const uint16_t* idx, int n_idx)
{
    if (n_idx <= 0)
        return;
    int n = 0;
    for (int i = 0; i < n_idx; i++)
        n = std::max(n, static_cast<int>(idx[i]) + 1);
    apply(rs, tex);
    submit(v, n, idx, n_idx);
}

} // namespace ig2::ui
