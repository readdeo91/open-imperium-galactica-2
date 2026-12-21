#include "core/bolt.h"

#include <cmath>
#include <cstring>

#include "core/game.h"
#include "core/x87vec.h"

namespace ig2 {

namespace {

using x87::d;
using x87::f32;

// Vector3_CrossProduct (0x4027a0)(a, b, out)
void cross(const float* a, const float* b, float* out)
{
    out[0] = f32(d(b[2]) * a[1] - d(a[2]) * b[1]);
    out[1] = f32(d(a[2]) * b[0] - d(a[0]) * b[2]);
    out[2] = f32(d(a[0]) * b[1] - d(b[0]) * a[1]);
}

// a unit vector across the bolt's direction: three rand() draws, crossed with it
void random_across(Game& game, const float* dir, float* out)
{
    float r[3];
    for (float& v : r)
        v = static_cast<float>(game.crt.rand() % 100) - 50.0f;
    x87::vector_normalize(r);
    float o[3];
    cross(r, dir, o);
    x87::vector_normalize(o);
    std::memcpy(out, o, sizeof o);
}

void step_across(Game& game, uint32_t bolt, uint32_t at)
{
    auto& m = game.mem;
    const float len = f32(d(m.at<float>(bolt + 0x34)) / 6.0f);
    float* v = &m.at<float>(at);
    random_across(game, &m.at<float>(bolt + 0x44), v);
    for (int k = 0; k < 3; k++)
        v[k] = f32(d(len) * v[k]);
}

} // namespace

// CombatEffect_Init (0x659f30) and CreateCombatEffect (0x659fc0)(count, width, bright,
// stray, curve, flare, 3 repeats, slide -0.05, 15 % dark, no end, textures 1, start,
// end): the inner points evenly between the ends, each off its rest place by +0x34
// across the bolt, with a step of a sixth of that. 6 rand() draws an inner point.
uint32_t bolt_create(Game& game, const BoltShape& shape, uint32_t start, uint32_t end)
{
    auto& m = game.mem;
    const uint32_t b = m.alloc(0x7c);
    const uint32_t bytes = static_cast<uint32_t>(shape.points) * 0x10;
    float s[4], e[4]; // (the ends' fourth words are copied, then the colour set over them)
    std::memcpy(s, m.ptr(start, 0x10), 0x10);
    std::memcpy(e, m.ptr(end, 0x10), 0x10);
    m.at<int32_t>(b + 0x74) = shape.points;
    std::memcpy(m.ptr(b + 0x54, 0x10), s, 0x10);
    std::memcpy(m.ptr(b + 0x64, 0x10), e, 0x10);
    m.at<float>(b + 0x24) = 15.0f;
    m.at<int32_t>(b + 0x30) = 1;
    m.at<int32_t>(b + 0x2c) = -1;
    m.at<float>(b + 0x1c) = 3.0f;
    m.at<float>(b + 0x20) = -0.05f;
    m.at<uint8_t>(b + 8) = shape.flare;
    m.at<float>(b + 0xc) = shape.stray;
    m.at<float>(b + 0x10) = shape.bright;
    m.at<float>(b + 0x14) = shape.width;
    m.at<int32_t>(b + 0x18) = shape.curve;
    const uint32_t rest = m.alloc(bytes), points = m.alloc(bytes), steps = m.alloc(bytes);
    m.at<uint32_t>(b + 0x3c) = rest;
    m.at<uint32_t>(b + 0x78) = points;
    m.at<uint32_t>(b + 0x40) = steps;
    s[3] = e[3] = 0;
    for (uint32_t list : {points, rest}) {
        std::memcpy(m.ptr(list, 0x10), s, 0x10);
        std::memcpy(m.ptr(list + bytes - 0x10, 0x10), e, 0x10);
        m.at<uint32_t>(list + 0xc) = 0x80ffffff;
        m.at<uint32_t>(list + bytes - 4) = 0x80ffffff;
    }
    m.at<float>(b + 0x34) = f32(d(m.at<float>(b + 0x14)) * m.at<float>(b + 0xc));
    for (uint32_t k = 0; k < 3; k++)
        m.at<float>(b + 0x44 + k * 4) = f32(d(e[k]) - s[k]);
    for (int i = 1; i < shape.points - 1; i++) {
        const uint32_t o = static_cast<uint32_t>(i) * 0x10;
        float off[3];
        random_across(game, &m.at<float>(b + 0x44), off);
        const float t = f32(d(static_cast<float>(i)) / static_cast<float>(shape.points));
        for (uint32_t k = 0; k < 3; k++) {
            const float along = f32(d(t) * m.at<float>(b + 0x44 + k * 4));
            m.at<float>(points + o + k * 4) = f32(d(off[k]) * m.at<float>(b + 0x34) + along + s[k]);
            m.at<float>(rest + o + k * 4) = f32(d(along) + s[k]);
        }
        m.at<uint32_t>(points + o + 0xc) = 0x80ffffff;
        step_across(game, b, steps + o);
    }
    return b;
}

// CombatEffect_SetEndpoints (0x65b2b0)(start, end): the ends and the rest places moved;
// the inner points stay where they are
void bolt_set_endpoints(Game& game, uint32_t b, uint32_t start, uint32_t end)
{
    auto& m = game.mem;
    const int n = m.at<int32_t>(b + 0x74);
    const uint32_t rest = m.at<uint32_t>(b + 0x3c), points = m.at<uint32_t>(b + 0x78);
    float s[4], e[4], dir[3];
    std::memcpy(s, m.ptr(start, 0x10), 0x10);
    std::memcpy(e, m.ptr(end, 0x10), 0x10);
    std::memcpy(m.ptr(b + 0x54, 0x10), s, 0x10);
    std::memcpy(m.ptr(b + 0x64, 0x10), e, 0x10);
    for (uint32_t k = 0; k < 3; k++)
        m.at<float>(b + 0x44 + k * 4) = dir[k] = f32(d(e[k]) - s[k]);
    for (int i = 1; i < n - 1; i++) {
        const float t = f32(d(static_cast<float>(i)) / static_cast<float>(n));
        for (uint32_t k = 0; k < 3; k++)
            m.at<float>(rest + static_cast<uint32_t>(i) * 0x10 + k * 4) = f32(d(dir[k]) * t + s[k]);
    }
    const uint32_t last = static_cast<uint32_t>(n - 1) * 0x10;
    for (uint32_t list : {points, rest}) {
        std::memcpy(m.ptr(list, 0xc), s, 0xc);
        std::memcpy(m.ptr(list + last, 0xc), e, 0xc);
        m.at<uint32_t>(list + 0xc) = 0x80ffffff;
        m.at<uint32_t>(list + last + 0xc) = 0x80ffffff;
    }
}

// CombatEffect_Update (0x65a910), the objects' virtual step: the inner points take
// their step; one farther than twice +0x34 from its rest place gets a new step and
// comes 0.4 of the way back. Each point's grey is 128..255 times +0x10, or black in 15
// steps of 100. (It returns whether +0x2c ran out; the battle does not ask.)
void bolt_update(Game& game, uint32_t b)
{
    auto& m = game.mem;
    const int n = m.at<int32_t>(b + 0x74);
    if (n == 0)
        return;
    const uint32_t rest = m.at<uint32_t>(b + 0x3c), points = m.at<uint32_t>(b + 0x78), steps = m.at<uint32_t>(b + 0x40);
    const bool dark = static_cast<float>(game.crt.rand() % 100) < m.at<float>(b + 0x24);
    const auto grey = [&] {
        const float v = dark ? 0.0f : static_cast<float>(game.crt.rand() % 128 + 128);
        const uint32_t c = static_cast<uint32_t>(static_cast<int32_t>(d(v) * m.at<float>(b + 0x10)));
        return ((c | 0xffff8000u) << 8 | c) << 8 | c;
    };
    for (int i = 1; i < n - 1; i++) {
        const uint32_t o = static_cast<uint32_t>(i) * 0x10;
        float* p = &m.at<float>(points + o);
        const float* st = &m.at<float>(steps + o);
        const float* r = &m.at<float>(rest + o);
        for (int k = 0; k < 3; k++)
            p[k] = f32(d(p[k]) + st[k]);
        m.at<uint32_t>(points + o + 0xc) = grey();
        const float w = f32(d(m.at<float>(b + 0x34)) + m.at<float>(b + 0x34));
        const float far = f32(d(w) * w);
        const float d0 = r[0] - p[0], d1 = r[1] - p[1], d2 = r[2] - p[2]; // Vector3DistanceSquared
        if (f32(d(d2) * d2 + d(d1) * d1 + d(d0) * d0) > far) {
            step_across(game, b, steps + o);
            for (int k = 0; k < 3; k++)
                p[k] = f32((d(r[k]) - p[k]) * 0.4 + p[k]);
        }
    }
    const uint32_t c = grey();
    m.at<uint32_t>(points + 0xc) = c;
    m.at<uint32_t>(points + static_cast<uint32_t>(n) * 0x10 - 4) = c;
    float& slide = m.at<float>(b + 0x38);
    slide = f32(d(m.at<float>(b + 0x20)) + slide);
    while (slide > 1.0f)
        slide = f32(d(slide) - 1.0);
    while (slide < -1.0f)
        slide = f32(d(slide) + 1.0);
    const float q = static_cast<float>(game.crt.rand() % 100);
    m.at<int32_t>(b + 0x2c)--;
    m.at<float>(b + 0x28) = f32((d(q) / 100.0 * 2.0 + 4.0) * m.at<float>(b + 0x14));
}

// CombatEffect_Scale (0x65b4c0)(f)
void bolt_scale(Game& game, uint32_t b, float f)
{
    auto& m = game.mem;
    m.at<float>(b + 0x14) = f32(d(f) * m.at<float>(b + 0x14));
    m.at<float>(b + 0x28) = f32(d(f) * m.at<float>(b + 0x28));
    for (int i = 0; i < m.at<int32_t>(b + 0x74); i++)
        for (uint32_t k = 0; k < 3; k++) {
            float& v = m.at<float>(m.at<uint32_t>(b + 0x78) + static_cast<uint32_t>(i) * 0x10 + k * 4);
            v = f32(d(f) * v);
        }
}

// CombatEffect_FreePoints (0x659f60) and the object itself
void bolt_free(Game& game, uint32_t b)
{
    if (b == 0)
        return;
    for (uint32_t a : {0x78u, 0x40u, 0x3cu})
        game.mem.free(game.mem.at<uint32_t>(b + a));
    game.mem.free(b);
}

} // namespace ig2
