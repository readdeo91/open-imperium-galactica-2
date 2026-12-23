#include "ui/scene.h"

#include <functional>
#include <limits>

#include "core/story_lib.h"
#include "core/x87vec.h"

#include "core/colony.h"
#include "core/memory.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace ig2::ui {

namespace {

// row-major 3x3 acting on column vectors: out = a * b
void mul(const float a[9], const float b[9], float out[9])
{
    float r[9];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            r[i * 3 + j] = a[i * 3] * b[j] + a[i * 3 + 1] * b[3 + j] + a[i * 3 + 2] * b[6 + j];
    std::memcpy(out, r, sizeof r);
}

void apply(const float m[9], const float v[3], float out[3])
{
    const float x = m[0] * v[0] + m[1] * v[1] + m[2] * v[2];
    const float y = m[3] * v[0] + m[4] * v[1] + m[5] * v[2];
    const float z = m[6] * v[0] + m[7] * v[1] + m[8] * v[2];
    out[0] = x;
    out[1] = y;
    out[2] = z;
}

void apply_t(const float m[9], const float v[3], float out[3]) // transpose
{
    const float x = m[0] * v[0] + m[3] * v[1] + m[6] * v[2];
    const float y = m[1] * v[0] + m[4] * v[1] + m[7] * v[2];
    const float z = m[2] * v[0] + m[5] * v[1] + m[8] * v[2];
    out[0] = x;
    out[1] = y;
    out[2] = z;
}

// Add24BitSaturated (0x401000)
uint32_t add_sat(uint32_t a, uint32_t b)
{
    uint32_t r = 0;
    for (int s = 0; s < 24; s += 8)
        r |= std::min<uint32_t>(((a >> s) & 255) + ((b >> s) & 255), 255) << s;
    return r | (a & 0xff000000);
}

uint32_t scale_rgb(uint32_t c, uint32_t k) // each channel * k >> 8
{
    uint32_t r = 0;
    for (int s = 0; s < 24; s += 8)
        r |= ((((c >> s) & 255) * k) >> 8) << s;
    return r;
}

} // namespace

void rotation_from_euler(float a, float b, float c, float m[9])
{
    const float s1 = std::sin(a), c1 = std::cos(a), s2 = std::sin(b), c2 = std::cos(b), s3 = std::sin(c), c3 = std::cos(c);
    m[6] = s2;
    m[0] = c3 * c2;
    m[1] = -(c3 * s2 * s1) - s3 * c1;
    m[2] = s3 * s1 - c3 * s2 * c1;
    m[3] = s3 * c2;
    m[4] = c3 * c1 - s3 * s2 * s1;
    m[5] = -(s3 * s2 * c1) - c3 * s1;
    m[7] = c2 * s1;
    m[8] = c2 * c1;
}

struct Scene::Node {
    float M[9];   // object space (with scale) to view space
    float Rot[9]; // rotation only
    float t[3];   // view-space position
    uint32_t flags = 0x1000f;
    float transparency = 0;
    int anim_frame = -1;
    std::vector<Light> lights; // in view space
    float cut = 0;             // +0x74: the object's +0x104, else the parent's
};

void Scene::reset()
{
    top_ = std::make_shared<Model>();
    world_model_ = std::make_shared<Model>();
    top_->name = "top";
    world_model_->name = "world";
    Object w;
    w.model = world_model_;
    w.own |= 0x10000; // (InitializeGlobalObjectPools 0x403630: the world object's +0x4c |= 0x10000)
    top_->objects.push_back(std::move(w));
    // the sprite sets' texture numbers go with the scene (the screen's set-up clears
    // the texture cache before building a new one)
    textures_.clear();
    models_.clear();
}

std::shared_ptr<Model> Scene::from_xv(const std::shared_ptr<XvModel>& xv)
{
    if (!xv)
        return nullptr;
    auto m = std::make_shared<Model>();
    m->name = xv->name;
    std::memcpy(m->S, xv->S, sizeof m->S);
    m->radius = xv->radius;
    m->fit_extent = xv->fit_extent;
    m->frames = xv->frames;
    m->keys = xv->keys;
    for (const XvNode& n : xv->nodes) {
        Object o;
        o.name = n.name;
        std::memcpy(o.pos, n.pos, sizeof o.pos);
        std::memcpy(o.scale, n.M, sizeof o.scale);
        if (n.mesh) {
            auto mm = std::make_shared<Model>();
            mm->name = n.name;
            mm->mesh = n.mesh;
            mm->radius = n.mesh->radius;
            o.model = mm;
        } else if (n.sub)
            o.model = from_xv(n.sub);
        m->objects.push_back(std::move(o));
    }
    if (xv->next)
        m->next = from_xv(xv->next);
    return m;
}

std::shared_ptr<Model> Scene::load_model(const std::string& name)
{
    auto m = from_xv(assets_.load_model(name));
    if (!m)
        m = std::make_shared<Model>(); // a missing file: an empty model (the original asserts)
    return m;
}

std::shared_ptr<Model> Scene::create_empty_model()
{
    return std::make_shared<Model>();
}

// Object_Create (0x403ef0): the parent's first free slot (an object with no model
// that is hidden: one UnregisterObject left), else a new one at the end. It sets
// every field but the drawn place (+0xc0..+0xcc): a reused slot keeps the place its
// last object was drawn at until the new object is drawn. A hidden object is never
// drawn, so it keeps that place for good: an unbuilt fortress's turret guns (hidden
// while flag 4 of +0x18c is set) are hit by the colony screen's mouse tests at the
// old object's place, all over the screen when that was near the camera. A new slot
// (realloc'd, so the original's place is whatever the heap held) starts at 0 here.
Handle Scene::add_object(Model* parent, Object&& o)
{
    for (std::size_t i = 0; i < parent->objects.size(); i++) {
        Object& slot = parent->objects[i];
        if (!slot.model && slot.hidden) {
            float kept[3];
            std::memcpy(kept, slot.drawn, sizeof kept);
            slot = std::move(o);
            std::memcpy(slot.drawn, kept, sizeof kept);
            return {parent, static_cast<int>(i)};
        }
    }
    parent->objects.push_back(std::move(o));
    return {parent, static_cast<int>(parent->objects.size()) - 1};
}

Handle Scene::create_scaled(const std::shared_ptr<Model>& model, Model* parent, float scale)
{
    // Object_CreateScaled (0x404130): scale matrix diag(S / max S) * scale, a scene's
    // scale times its size factor +0x44. Model_LoadXVFile (0x50c790) re-fits a scene
    // (unless it skips the bounds) to its bounds: the geometry divided by each axis's
    // half extent E (in S space), S set to E, the factor to max E / 1024 when the
    // largest S was 1024, else left at 1. So a re-fitted model whose largest S was
    // 1024 keeps its size, and any other is drawn at its geometry x S x scale / max E:
    // its largest half extent at `scale`. (The centring, about the last object's
    // position, is not modelled.)
    Object o;
    o.model = model;
    float s[3] = {1024, 1024, 1024};
    if (model && !model->mesh)
        std::memcpy(s, model->S, sizeof s);
    float mx = std::max({s[0], s[1], s[2], 1e-6f});
    if (model && !model->mesh && model->fit_extent > 0 && mx != 1024.0f)
        mx = model->fit_extent;
    o.scale[0] = s[0] / mx * scale;
    o.scale[4] = s[1] / mx * scale;
    o.scale[8] = s[2] / mx * scale;
    return add_object(parent, std::move(o));
}

Handle Scene::create_empty(Model* parent)
{
    // Object_CreateEmpty: identity scale, flags 0x1000f, mask all ones
    Object o;
    o.own = 0x1000f;
    o.mask = 0xffffffff;
    return add_object(parent, std::move(o));
}

int Scene::next_sub_object(const Model* model, const std::string& part, int start)
{
    const auto upper = [](std::string v) {
        for (char& c : v)
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return v;
    };
    if (!model || model->mesh)
        return -1;
    const std::string want = upper(part);
    for (int i = start; i < static_cast<int>(model->objects.size()); i++)
        if (upper(model->objects[static_cast<std::size_t>(i)].name).find(want) != std::string::npos)
            return i;
    return -1;
}

Handle Scene::create_unit(const std::shared_ptr<Model>& model, Model* parent, float scale)
{
    Object o;
    o.model = model;
    float s[3] = {1024, 1024, 1024};
    if (model && !model->mesh)
        std::memcpy(s, model->S, sizeof s);
    o.scale[0] = scale * s[0];
    o.scale[4] = scale * s[1];
    o.scale[8] = scale * s[2];
    return add_object(parent, std::move(o));
}

std::vector<Scene::GatherVertex> Scene::gather_vertices()
{
    std::vector<GatherVertex> out;
    struct Frame {
        float M[9];
        float t[3];
        uint32_t flags;
    };
    std::function<void(Model*, const Frame&, int)> walk = [&](Model* model, const Frame& f, int depth) {
        if (!model || depth > 16)
            return;
        while (model->next)
            model = model->next.get();
        if (model->mesh) {
            if (!(f.flags & 0x400))
                return;
            const XvMesh& mesh = *model->mesh;
            for (std::size_t i = 0; i < mesh.v.size(); i++) {
                const float p[3] = {mesh.v[i].x, mesh.v[i].y, mesh.v[i].z};
                float o[3];
                apply(f.M, p, o);
                out.push_back({o[0] + f.t[0], o[1] + f.t[1], o[2] + f.t[2], &mesh, static_cast<int>(i)});
            }
            return;
        }
        for (Object& o : model->objects) {
            if (o.hidden || !o.model)
                continue;
            Frame n;
            float comb[9];
            mul(o.rot, o.scale, comb);
            mul(f.M, comb, n.M);
            apply(f.M, o.pos, n.t);
            for (int k = 0; k < 3; k++)
                n.t[k] += f.t[k];
            n.flags = (o.own & ~o.mask) | (o.mask & f.flags);
            walk(o.model.get(), n, depth + 1);
        }
    };
    Frame root{{1024, 0, 0, 0, 1024, 0, 0, 0, 1024}, {0, 0, 0}, 0xf};
    walk(top_.get(), root, 0);
    return out;
}

bool Scene::ray_pick(const float from[3], const float to[3], float hit[3])
{
    bool found = false; // g_RayPick_Found
    hit[0] = hit[1] = hit[2] = 0;
    const auto dist2 = [](const float a[3], const float b[3]) { // Vector3DistanceSquared
        return (static_cast<double>(b[0]) - a[0]) * (static_cast<double>(b[0]) - a[0]) +
               (static_cast<double>(b[1]) - a[1]) * (static_cast<double>(b[1]) - a[1]) +
               (static_cast<double>(b[2]) - a[2]) * (static_cast<double>(b[2]) - a[2]);
    };
    const auto area = [](const float a[3], const float b[3], const float c[3]) { // Triangle3D_Area (Heron)
        const auto len = [](float x, float y, float z) { return static_cast<float>(std::sqrt(static_cast<double>(x * x + y * y + z * z))); };
        const float ab = len(b[0] - a[0], b[1] - a[1], b[2] - a[2]);
        const float ac = len(c[0] - a[0], c[1] - a[1], c[2] - a[2]);
        const float bc = len(c[0] - b[0], c[1] - b[1], c[2] - b[2]);
        const float s = (bc + ac + ab) / 2.0f;
        return static_cast<float>(std::sqrt(static_cast<double>((s - ab) * (s - ac) * (s - bc) * s)));
    };
    // IsTriangleVisible (0x4023a0): the hit inside the triangle, seen along the axis
    // in which the triangle is thinnest
    const auto visible = [&](const float* a, const float* b, const float* c, const float* h) {
        const auto ext = [&](int k) {
            return static_cast<float>(std::fabs(static_cast<double>(c[k] - b[k])) +
                                      (std::fabs(static_cast<double>(b[k] - a[k])) + std::fabs(static_cast<double>(c[k] - a[k]))));
        };
        const float ex = ext(0), ey = ext(1), ez = ext(2);
        if (ex <= ey && ex <= ez)
            return point_in_triangle(a[1], a[2], b[1], b[2], c[1], c[2], h[1], h[2]);
        if (ey <= ex && ey <= ez)
            return point_in_triangle(a[0], a[2], b[0], b[2], c[0], c[2], h[0], h[2]);
        if (ez <= ex && ez <= ey)
            return point_in_triangle(a[0], a[1], b[0], b[1], c[0], c[1], h[0], h[1]);
        return false;
    };
    std::function<void(const float*, const float*, Model*, uint32_t, int)> walk = [&](const float* M, const float* off, Model* model,
                                                                                       uint32_t flags, int depth) {
        if (!model || depth > 16)
            return;
        if (!(flags & 0x10000)) {
            // the segment passes further from the object than the length of its
            // matrix's row sums: passed over (GetPointHeightOverLineSegment)
            const float r0 = M[2] + M[1] + M[0], r1 = M[5] + M[4] + M[3], r2 = M[8] + M[7] + M[6];
            const float r = static_cast<float>(std::sqrt(static_cast<double>(r0 * r0 + r1 * r1 + r2 * r2)));
            const float dx = to[0] - from[0], dy = to[1] - from[1], dz = to[2] - from[2];
            const float l = static_cast<float>(std::sqrt(static_cast<double>(dx * dx + dy * dy + dz * dz)));
            const float a = area(from, to, off);
            const float d = 0.0f < l ? (a + a) / l : 0.0f;
            if (d > r)
                return;
        }
        while (model->next)
            model = model->next.get();
        if (model->mesh) {
            if (!(flags & 0x100000))
                return;
            const XvMesh& mesh = *model->mesh;
            std::vector<std::array<float, 3>> v(mesh.v.size());
            for (std::size_t i = 0; i < mesh.v.size(); i++) {
                const XvVertex& p = mesh.v[i];
                v[i] = {p.x * M[0] + p.z * M[2] + p.y * M[1] + off[0], p.x * M[3] + p.z * M[5] + p.y * M[4] + off[1],
                        p.x * M[6] + p.z * M[8] + p.y * M[7] + off[2]};
            }
            for (const XvFace& f : mesh.f) {
                float h[3];
                if (!ray_triangle_intersection(v[f.a].data(), v[f.b].data(), v[f.c].data(), from, to, h))
                    continue;
                if (!visible(v[f.a].data(), v[f.b].data(), v[f.c].data(), h))
                    continue;
                const float dn = static_cast<float>(dist2(h, from));
                if (static_cast<double>(dn) < dist2(hit, from) || !found) {
                    std::memcpy(hit, h, sizeof h);
                    found = true;
                }
            }
            return;
        }
        for (Object& o : model->objects) {
            if (o.hidden)
                continue;
            float comb[9], nM[9], nt[3];
            mul(o.rot, o.scale, comb);
            apply(M, o.pos, nt);
            for (int k = 0; k < 3; k++)
                nt[k] += off[k];
            mul(M, comb, nM);
            const uint32_t nf = (o.own & ~o.mask) | (o.mask & flags);
            if (!o.model)
                continue;
            if (o.world)
                walk(nM, nt, o.model.get(), nf, depth + 1);
            else
                walk(comb, o.pos, o.model.get(), nf, depth + 1);
        }
    };
    const float M[9] = {1024, 0, 0, 0, 1024, 0, 0, 0, 1024}, off[3] = {0, 0, 0};
    walk(M, off, top_.get(), 0x1000f, 0);
    return found;
}

Handle Scene::sub_object(Handle h, int i)
{
    if (!h)
        return {};
    Model* m = h.obj().model.get();
    if (!m || i < 0 || i >= static_cast<int>(m->objects.size()))
        return {};
    return {m, i};
}

void Scene::set_position(Handle h, float x, float y, float z)
{
    if (!h)
        return;
    h->pos[0] = x / 1024.0f;
    h->pos[1] = y / 1024.0f;
    h->pos[2] = z / 1024.0f;
}

void Scene::set_rotation(Handle h, float a, float b, float c)
{
    if (!h)
        return;
    h->euler[0] = a;
    h->euler[1] = b;
    h->euler[2] = c;
    rotation_from_euler(a, b, c, h->rot);
}

// AddObjectRotation (0x404550): the angles added to the object's Euler angles, and
// its rotation from them.
void Scene::add_rotation(Handle h, float a, float b, float c)
{
    if (!h)
        return;
    set_rotation(h, a + h->euler[0], b + h->euler[1], c + h->euler[2]);
}

void Scene::set_rotation_matrix(Handle h, const float m[9])
{
    if (h)
        std::memcpy(h->rot, m, sizeof h->rot);
}

// Object_MultiplyScale: the scale matrix's diagonal times (x, y, z)
void Scene::multiply_scale(Handle h, float x, float y, float z)
{
    if (!h)
        return;
    h->scale[0] *= x;
    h->scale[4] *= y;
    h->scale[8] *= z;
}

void Scene::set_scale(Handle h, float x, float y, float z)
{
    if (!h)
        return;
    const float s[9] = {x, 0, 0, 0, y, 0, 0, 0, z};
    std::memcpy(h->scale, s, sizeof s);
}

void Scene::set_uniform_scale(Handle h, float s)
{
    // Object_SetUniformScale (0x404270): diag(s x the model's S); a mesh model's S 1024
    // as in create_scaled
    if (!h)
        return;
    float S[3] = {1024, 1024, 1024};
    if (const Model* m = h->model.get(); m && !m->mesh)
        std::memcpy(S, m->S, sizeof S);
    set_scale(h, s * S[0], s * S[1], s * S[2]);
}

void Scene::rotate_local(Handle h, const float axis[3], float angle)
{
    // RotateObjectLocal (0x4045e0): the axis normalized, then rot = R(axis, angle) * rot
    if (!h)
        return;
    float a[3] = {axis[0], axis[1], axis[2]};
    x87::vector_normalize(a);
    float r[9], old[9];
    std::memcpy(old, h->rot, sizeof old);
    x87::rotation_matrix(a, angle, r);
    x87::mat_mul(old, r, h->rot);
}

void Scene::set_transparency(Handle h, float t)
{
    if (h)
        h->transparency = t;
}

void Scene::set_hidden(Handle h, bool hidden)
{
    if (h)
        h->hidden = hidden;
}

void Scene::set_world(Handle h, bool world)
{
    if (h)
        h->world = world;
}

bool Scene::find_by_name(Handle h, const std::string& name, Handle& out)
{
    // the object's model must be a scene; each of its objects: the name (upper case)
    // holds the name (upper case), else the search goes into it
    if (!h || !h->model || h->model->mesh)
        return false;
    const auto upper = [](std::string v) {
        for (char& c : v)
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return v;
    };
    const std::string want = upper(name);
    Model* m = h->model.get();
    for (int i = 0; i < static_cast<int>(m->objects.size()); i++) {
        if (upper(m->objects[static_cast<std::size_t>(i)].name).find(want) != std::string::npos) {
            out = {m, i};
            return true;
        }
        if (find_by_name({m, i}, name, out))
            return true;
    }
    return false;
}

void Scene::set_anim_frame(Handle h, float frame)
{
    // Object_SetAnimFrame (0x404960): ((f - floor f) + floor f) x 256, truncated (a
    // change marks the object dirty: nothing to do here)
    if (h)
        h->anim_frame = static_cast<int>(((static_cast<double>(frame) - std::floor(static_cast<double>(frame))) +
                                          std::floor(static_cast<double>(frame))) * 256.0);
}

void Scene::set_texture(Handle h, TextureRecord* t)
{
    // SetObjectTexture (0x404a60): a mesh object's first material. The port's meshes
    // can be shared between loads, so the object takes its own copy first.
    if (!h || !h->model || !h->model->mesh)
        return;
    auto mesh = std::make_shared<XvMesh>(*h->model->mesh);
    if (mesh->materials.empty())
        mesh->materials.push_back(t);
    else
        mesh->materials[0] = t;
    h->model->mesh = mesh;
}

void Scene::unregister(Handle& h)
{
    // UnregisterObject (0x404490): the object keeps its slot, without a model or
    // callback, hidden; the handle is cleared
    if (!h)
        return;
    h->model = nullptr;
    h->hidden = true;
    h->callback = nullptr;
    h = {};
}

void Scene::force_off(Handle h, uint32_t f)
{
    if (!h)
        return;
    h->own &= ~f;
    h->mask &= ~f;
}

void Scene::force_on(Handle h, uint32_t f)
{
    if (!h)
        return;
    h->own |= f;
    h->mask &= ~f;
}

void Scene::set_lit(Handle h, bool on)
{
    if (!h)
        return;
    if (on)
        h->own |= 1;
    else
        h->own &= ~1u;
    h->mask &= ~1u;
}

int Scene::add_light(Handle h, int type, uint32_t colour, const float v[3])
{
    if (!h)
        return -1;
    Light l;
    l.type = type;
    l.colour = colour;
    if (v) {
        std::memcpy(l.v, v, sizeof l.v);
        if (type == 1) {
            const float n = std::sqrt(l.v[0] * l.v[0] + l.v[1] * l.v[1] + l.v[2] * l.v[2]);
            if (n > 0)
                for (float& c : l.v)
                    c /= n;
        }
    }
    h->lights.push_back(l);
    return static_cast<int>(h->lights.size()) - 1;
}

void Scene::remove_light(Handle h, int light)
{
    // Light_Remove (0x405ae0): the light's slot freed (type -1)
    if (h && light >= 0 && light < static_cast<int>(h->lights.size()))
        h->lights[static_cast<std::size_t>(light)].type = -1;
}

void Scene::set_light_colour(Handle h, int light, uint32_t colour)
{
    // Light_SetColour (0x405c90): the colour's low three bytes
    if (!h || light < 0 || light >= static_cast<int>(h->lights.size()))
        return;
    h->lights[static_cast<std::size_t>(light)].colour = colour & 0xffffff;
}

void Scene::set_light_vector(Handle h, int light, const float v[3])
{
    if (!h || light < 0 || light >= static_cast<int>(h->lights.size()))
        return;
    Light& l = h->lights[static_cast<std::size_t>(light)];
    std::memcpy(l.v, v, sizeof l.v);
    if (l.type != 2) {
        const float n = std::sqrt(l.v[0] * l.v[0] + l.v[1] * l.v[1] + l.v[2] * l.v[2]);
        if (n > 0)
            for (float& c : l.v)
                c /= n;
    }
}

void Scene::to_view(const float p[3], float out[3]) const
{
    apply(view_rot, p, out);
    for (int i = 0; i < 3; i++)
        out[i] += view_origin[i];
}

bool Scene::project(const float v[3], float& sx, float& sy) const
{
    if (v[2] > -near_z)
        return false;
    const float k = -(focal / v[2]);
    sx = half_w + v[0] * k;
    sy = half_h + v[1] * k;
    return true;
}

void Scene::render(bool look_at)
{
    // Scene_RenderView (0x510fd0): Camera_SetEuler, the view origin (where the world
    // origin lands in view space), then Render_DrawObject on the top model with the
    // matrix diag(1024) x the view rotation, flags 0x1000f.
    if (!look_at) {
        rotation_from_euler(angles[0], angles[1], angles[2], view_rot);
        float np[3] = {-pivot[0], -pivot[1], -pivot[2]};
        apply(view_rot, np, view_origin);
        for (int i = 0; i < 3; i++)
            view_origin[i] -= offset[i];
    } else {
        // Camera_LookAt (0x5054c0)(eye, target, roll 0): d the way to the target, s =
        // d x (1, 0, 0) and t = d x s (CreateViewMatrixFromVectors), both normalised;
        // the view's rows are s, -t, -d, and its origin the eye
        float d[3] = {pivot[0] - offset[0], pivot[1] - offset[1], pivot[2] - offset[2]};
        {
            const float n = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); // VectorNormalize
            if (n != 0.0f)
                for (float& c : d)
                    c /= n;
        }
        const float u[3] = {1, 0, 0};
        float sv[3] = {u[2] * d[1] - d[2] * u[1], d[2] * u[0] - d[0] * u[2], d[0] * u[1] - u[0] * d[1]};
        float n = std::sqrt(sv[0] * sv[0] + sv[1] * sv[1] + sv[2] * sv[2]);
        if (n != 0.0f)
            for (float& c : sv)
                c /= n;
        float tv[3] = {sv[2] * d[1] - sv[1] * d[2], sv[0] * d[2] - sv[2] * d[0], sv[1] * d[0] - sv[0] * d[1]};
        n = std::sqrt(tv[0] * tv[0] + tv[1] * tv[1] + tv[2] * tv[2]);
        if (n != 0.0f)
            for (float& c : tv)
                c /= n;
        for (int k = 0; k < 3; k++) {
            view_rot[k] = sv[k];
            view_rot[3 + k] = -tv[k];
            view_rot[6 + k] = -d[k];
        }
        float ne[3] = {-offset[0], -offset[1], -offset[2]};
        apply(view_rot, ne, view_origin);
    }
    focal = 600.0f * static_cast<float>(dev_.width()) / 640.0f; // g_FocalLength: 600 x g_Render_ScreenScale
    dev_.clear_z();
    Node root;
    for (int i = 0; i < 9; i++) {
        root.M[i] = view_rot[i] * 1024.0f;
        root.Rot[i] = view_rot[i];
    }
    std::memcpy(root.t, view_origin, sizeof root.t);
    root.flags = 0x1000f;
    draw_model(top_.get(), root, 0);
}

void Scene::draw_model(Model* model, const Node& parent, int depth)
{
    if (!model || depth > 16)
        return;
    // pick the level of detail: walk the chain while the model's size, seen from here,
    // is above g_Render_LodThreshold (x30 a level); starmap 1600
    for (std::size_t i = 0; i < model->objects.size(); i++) {
        Object& o = model->objects[i];
        if (o.hidden)
            continue;
        Node n;
        n.flags = (o.own & ~o.mask) | (o.mask & parent.flags);
        n.anim_frame = o.anim_frame < 0 ? parent.anim_frame : o.anim_frame;
        // the object's matrix (+0x80): Matrix3x3Multiply(scale +0x10, rotation +0x5c),
        // which is rotation x scale, so the scale works in the object's own axes
        float comb[9];
        mul(o.rot, o.scale, comb);
        if (o.world && n.anim_frame >= 0 && model->frames != 0 && model->keys) {
            // Render_DrawObject (0x5050e0), a keyframed scene: frame >> 8 and the next
            // (the last frame held), mixed by (frame & 0xff) / 256; the object's own
            // matrix (+0x10) gives way to the key's; its position moves by the key's
            // less the first frame's
            const std::vector<float>& K = *model->keys;
            const int count = static_cast<int>(model->objects.size());
            const int f = n.anim_frame >> 8;
            float w = static_cast<float>(n.anim_frame & 0xff) / 256.0f;
            const float *k0, *k1;
            if (f < model->frames - 1) {
                k0 = &K[(static_cast<std::size_t>(f) * static_cast<std::size_t>(count) + i) * 21];
                k1 = &K[(static_cast<std::size_t>(f + 1) * static_cast<std::size_t>(count) + i) * 21];
            } else {
                w = 0;
                k0 = k1 = &K[(static_cast<std::size_t>(model->frames - 1) * static_cast<std::size_t>(count) + i) * 21];
            }
            float kv[21];
            for (int j = 0; j < 21; j++)
                kv[j] = (k1[j] - k0[j]) * w + k0[j];
            const float* first = &K[i * 21];
            float lp[3];
            for (int j = 0; j < 3; j++)
                lp[j] = (kv[0x12 + j] + o.pos[j]) - first[0x12 + j];
            apply(parent.M, lp, n.t);
            for (int k = 0; k < 3; k++)
                n.t[k] += parent.t[k];
            float a[9];
            mul(parent.Rot, kv + 9, a);
            mul(a, o.rot, n.Rot);
            mul(parent.M, kv, a);
            mul(a, o.rot, n.M);
        } else if (o.world) {
            mul(parent.M, comb, n.M);
            mul(parent.Rot, o.rot, n.Rot);
            apply(parent.M, o.pos, n.t);
            for (int k = 0; k < 3; k++)
                n.t[k] += parent.t[k];
        } else {
            std::memcpy(n.M, comb, sizeof n.M);
            std::memcpy(n.Rot, o.rot, sizeof n.Rot);
            std::memcpy(n.t, o.pos, sizeof n.t);
        }
        n.transparency = 1.0f - (1.0f - parent.transparency) * (1.0f - o.transparency);
        n.cut = o.cut != 0.0f ? o.cut : parent.cut; // (Render_DrawObject 0x5073e8)
        std::memcpy(o.drawn, n.t, sizeof o.drawn); // (a view-space object's own units: SetObjectPosition's / 1024)
        if (!(n.flags & 0x40000))
            n.lights = parent.lights;
        for (const Light& l : o.lights) {
            if (l.type < 0 || n.lights.size() >= 15)
                continue;
            Light v = l;
            if (l.type == 1)
                apply(parent.Rot, l.v, v.v); // the parent's rotation (Render_DrawObject)
            n.lights.push_back(v);
        }
        path_.push_back(&o);
        if (Model* m = o.model.get()) {
            if (m->mesh) {
                pick_current_ = &o;
                draw_mesh(*m->mesh, n);
            }
            else {
                // level of detail: the projected size against 1600, 6.25e4.. (x30 a level)
                Model* use = m;
                const float z = std::min(n.t[2], -0.001f);
                const float px = std::sqrt(n.M[0] * n.M[0] + n.M[3] * n.M[3] + n.M[6] * n.M[6]) * focal / -z;
                float thr = lod_threshold;
                while (use->next && ((n.flags & 0x4000000) || px * px * 4.0f > thr)) {
                    use = use->next.get();
                    thr *= 30.0f;
                }
                draw_model(use, n, depth + 1);
            }
        }
        if (o.sprite_set_count > 0)
            draw_sprite_sets(o.sprite_sets, o.sprite_set_count, n);
        if (o.line_count != 0)
            draw_lines_3d(o.lines, o.line_count);
        if (o.callback)
            o.callback();
        path_.pop_back();
    }
}

void Scene::draw_mesh(const XvMesh& mesh, const Node& n)
{
    // vertex colours: lights in force (flag 1), else white; then the fade
    const int fade = std::clamp(static_cast<int>(255.0f - 255.0f * n.transparency), 0, 255);
    std::vector<uint32_t> col(mesh.v.size(), 0xffffff);
    if (n.flags & 1) {
        float inv[9];
        // lights into object space: the transposed rotation of the node
        std::fill(col.begin(), col.end(), 0u);
        for (const Light& l : n.lights) {
            if (l.type == 0) {
                for (auto& c : col)
                    c = add_sat(c, l.colour);
            } else if (l.type == 1) {
                float L[3];
                apply_t(n.Rot, l.v, L);
                (void)inv;
                for (std::size_t i = 0; i < mesh.v.size(); i++) {
                    const XvVertex& v = mesh.v[i];
                    // the original compares (nx, ny, -nz) with the light (its z flip)
                    const float dx = v.nx - L[0], dy = v.ny - L[1], dz = -v.nz - L[2];
                    const float d2 = dx * dx + dy * dy + dz * dz;
                    const float k = std::clamp(1.0f - d2 / 2.0f, 0.0f, 1.0f);
                    col[i] = add_sat(col[i], scale_rgb(l.colour, static_cast<uint32_t>(k * 256.0f)));
                }
            }
        }
    }
    for (auto& c : col) {
        if (!(n.flags & 8))
            c = scale_rgb(c, static_cast<uint32_t>(fade)) | 0xff000000u;
        else
            c = (c & 0xffffff) | (static_cast<uint32_t>(fade) << 24);
    }
    // transform
    // flag 0x2000000 (RenderClippedTriangles_Internal 0x514770 and the others: local_54
    // loses 0x20, the near distance 1.0): no near clip, and the depth taken with a near
    // distance of 1 (the space battle's buttons and minimap, in view space before a
    // near plane of the camera's distance / 6)
    const bool no_near = (n.flags & 0x2000000) != 0;
    const float near = no_near ? -std::numeric_limits<float>::infinity() : near_z * 1.05f; // g_Render_NearClipDist
    const float depth_near = no_near ? 1.0f : near_z;
    struct VV {
        float x, y, z;
    };
    std::vector<VV> vv(mesh.v.size());
    for (std::size_t i = 0; i < mesh.v.size(); i++) {
        const float p[3] = {mesh.v[i].x, mesh.v[i].y, mesh.v[i].z};
        float o[3];
        apply(n.M, p, o);
        vv[i] = {o[0] + n.t[0], o[1] + n.t[1], o[2] + n.t[2]};
    }
    RenderState rs;
    rs.blend = true;
    rs.src = (n.flags & 8) ? kSrcAlpha : kOne;
    rs.dst = (n.flags & 8) ? kInvSrcAlpha : kOne;
    rs.z_enable = (n.flags & 2) != 0;
    rs.z_write = (n.flags & 4) != 0;
    rs.linear = !(n.flags & 0x200000);
    auto out = [&](const VV& p, uint32_t c, float u, float v) {
        TLVertex t;
        const float k = focal / -p.z;
        t.x = half_w + p.x * k;
        t.y = half_h + p.y * k;
        t.rhw = depth_near / -p.z;
        t.z = 1.0f - t.rhw;
        t.diffuse = c;
        t.u = u;
        t.v = v;
        verts_.push_back(t);
    };
    // faces by material, clipped at the near plane
    std::size_t start = 0;
    pass_verts_.clear();
    while (start < mesh.f.size()) {
        const int mat = mesh.f[start].material;
        std::size_t end = start;
        verts_.clear();
        for (; end < mesh.f.size() && mesh.f[end].material == mat; end++) {
            const XvFace& f = mesh.f[end];
            const uint16_t id[3] = {f.a, f.b, f.c};
            struct CV {
                VV p;
                float r, g, b, a, u, v;
            };
            CV poly[10];
            int np = 0;
            CV tri[3];
            for (int k = 0; k < 3; k++) {
                const uint32_t c = col[id[k]];
                tri[k] = {vv[id[k]], static_cast<float>((c >> 16) & 255), static_cast<float>((c >> 8) & 255),
                          static_cast<float>(c & 255), static_cast<float>(c >> 24), mesh.v[id[k]].u, mesh.v[id[k]].v};
            }
            for (int k = 0; k < 3; k++) {
                const CV& a = tri[k];
                const CV& b = tri[(k + 1) % 3];
                const bool ain = a.p.z <= -near, bin = b.p.z <= -near;
                if (ain)
                    poly[np++] = a;
                if (ain != bin) {
                    const float s = (-near - a.p.z) / (b.p.z - a.p.z);
                    CV c;
                    c.p = {a.p.x + (b.p.x - a.p.x) * s, a.p.y + (b.p.y - a.p.y) * s, -near};
                    c.r = a.r + (b.r - a.r) * s;
                    c.g = a.g + (b.g - a.g) * s;
                    c.b = a.b + (b.b - a.b) * s;
                    c.a = a.a + (b.a - a.a) * s;
                    c.u = a.u + (b.u - a.u) * s;
                    c.v = a.v + (b.v - a.v) * s;
                    poly[np++] = c;
                }
            }
            if (pick_active && (n.flags & 0x80))
                for (int k = 1; k + 1 < np; k++)
                    pick_triangle(poly[0].p.x, poly[0].p.y, poly[0].p.z, poly[k].p.x, poly[k].p.y, poly[k].p.z,
                                  poly[k + 1].p.x, poly[k + 1].p.y, poly[k + 1].p.z, static_cast<int>(end));
            if (n.flags & 0x1000000) {
                // Triangle_CutAtWorldX (0x5138b0): the parts of the triangle whose world
                // x (the view point turned back: R^T (p - origin)) is below the node's
                // cut are cut away, the colours and texture places lerped to the cut
                // (the pick above saw the whole triangle, as in the original)
                const auto wx = [&](const VV& p) {
                    return view_rot[0] * (p.x - view_origin[0]) + view_rot[3] * (p.y - view_origin[1]) +
                           view_rot[6] * (p.z - view_origin[2]);
                };
                CV cut_poly[10];
                int nc = 0;
                for (int k = 0; k < np; k++) {
                    const CV& a = poly[k];
                    const CV& b = poly[(k + 1) % np];
                    const float xa = wx(a.p), xb = wx(b.p);
                    const bool ain = n.cut <= xa, bin = n.cut <= xb;
                    if (ain)
                        cut_poly[nc++] = a;
                    if (ain != bin) {
                        const float s = (n.cut - xa) / (xb - xa);
                        CV c;
                        c.p = {a.p.x + (b.p.x - a.p.x) * s, a.p.y + (b.p.y - a.p.y) * s, a.p.z + (b.p.z - a.p.z) * s};
                        c.r = a.r + (b.r - a.r) * s;
                        c.g = a.g + (b.g - a.g) * s;
                        c.b = a.b + (b.b - a.b) * s;
                        c.a = a.a + (b.a - a.a) * s;
                        c.u = a.u + (b.u - a.u) * s;
                        c.v = a.v + (b.v - a.v) * s;
                        cut_poly[nc++] = c;
                    }
                }
                np = nc;
                std::copy(cut_poly, cut_poly + nc, poly);
            }
            for (int k = 1; k + 1 < np; k++)
                for (const CV* c : {&poly[0], &poly[k], &poly[k + 1]}) {
                    const uint32_t cc = (static_cast<uint32_t>(c->a) << 24) | (static_cast<uint32_t>(c->r) << 16) |
                                        (static_cast<uint32_t>(c->g) << 8) | static_cast<uint32_t>(c->b);
                    out(c->p, cc, c->u, c->v);
                }
        }
        const TextureRecord* tr = mat < static_cast<int>(mesh.materials.size()) ? mesh.materials[static_cast<std::size_t>(mat)]
                                  : mesh.materials.empty()                      ? nullptr
                                                                                : mesh.materials[0];
        if (!verts_.empty())
            dev_.draw(rs, tr ? &tr->tex : nullptr, verts_.data(), static_cast<int>(verts_.size()));
        if (n.flags & 0x10)
            pass_verts_.insert(pass_verts_.end(), verts_.begin(), verts_.end());
        start = end;
    }
    // flag 0x10 (Render_DrawObject 0x506cdb): the mesh's points (all its batches, as the
    // clipped draw left them in g_RenderVertexBuffer) drawn once more, untextured,
    // in 0xff000000, with Z written, each point's depth x 0.95 and its rhw 1 less that:
    // the object's own place in the Z buffer, a little nearer. Additive, it adds
    // nothing, but what comes after at the same depth is hidden: the starmap's
    // overlapping radar rings make one even field.
    if ((n.flags & 0x10) && !pass_verts_.empty()) {
        for (TLVertex& t : pass_verts_) {
            t.z = static_cast<float>(static_cast<double>(t.z) * 0.95);
            t.rhw = 1.0f - t.z;
            t.diffuse = 0xff000000u;
        }
        RenderState zs = rs;
        zs.z_write = true;
        dev_.draw(zs, nullptr, pass_verts_.data(), static_cast<int>(pass_verts_.size()));
    }
}

void Scene::pick_triangle(float ax, float ay, float az, float bx, float by, float bz, float cx, float cy, float cz, int face)
{
    // Pick_TestTriangles32 (0x...100430): a drawn triangle holding the pick point on
    // the screen (IsPointInTriangle2D) is hit by the view ray through it
    // (RayTriangleIntersection); the nearest hit (largest view z) is kept, and its
    // world point is R^T (hit + offset) + pivot
    const auto sx = [&](float x, float z) { return half_w + x * (focal / -z); };
    const auto sy = [&](float y, float z) { return half_h + y * (focal / -z); };
    const float x0 = sx(ax, az), y0 = sy(ay, az), x1 = sx(bx, bz), y1 = sy(by, bz), x2 = sx(cx, cz), y2 = sy(cy, cz);
    const auto side = [](float px, float py, float qx, float qy, float rx, float ry) {
        return (qx - px) * (ry - py) - (qy - py) * (rx - px);
    };
    const float d0 = side(x0, y0, x1, y1, pick_x, pick_y), d1 = side(x1, y1, x2, y2, pick_x, pick_y),
                d2 = side(x2, y2, x0, y0, pick_x, pick_y);
    if (!((d0 >= 0 && d1 >= 0 && d2 >= 0) || (d0 <= 0 && d1 <= 0 && d2 <= 0)))
        return;
    const float dx = (pick_x - half_w) / focal, dy = (pick_y - half_h) / focal, dz = -1.0f;
    const float ux = bx - ax, uy = by - ay, uz = bz - az, vx = cx - ax, vy = cy - ay, vz = cz - az;
    const float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
    const float den = nx * dx + ny * dy + nz * dz;
    if (den == 0.0f)
        return;
    const float t = (nx * ax + ny * ay + nz * az) / den;
    const float h[3] = {t * dx, t * dy, t * dz};
    if (!(pick_view[2] < h[2]))
        return;
    std::memcpy(pick_view, h, sizeof pick_view);
    // (the camera's position plus the hit turned back by the view's rotation)
    const float hv[3] = {h[0] - view_origin[0], h[1] - view_origin[1], h[2] - view_origin[2]};
    for (int i = 0; i < 3; i++)
        pick_world[i] = view_rot[i] * hv[0] + view_rot[3 + i] * hv[1] + view_rot[6 + i] * hv[2];
    pick_object = pick_current_;
    pick_path = path_;
    pick_face = face;
}

void Scene::draw_sprite_sets(uint32_t sets, int count, const Node& n)
{
    // ProcessDrawCommands (rotate.c): each set record (0x38 bytes) +0 points (0x4c
    // bytes each), +4 texture, +0xc skip flag, +0x10 count, +0x14 size. Points move by
    // the node's rotation (not its scale) and position. Untextured: one dot each (a
    // triangle of g_Render_DotSize), additive. Textured: a square of half size
    // focal / -z x the point's size (+0x14), additive without Z writes, or (set size
    // 99.0) alpha-blended with Z writes. Colours are darkened by their alpha byte.
    const float near_plane = -(near_z * 1.05f);
    for (int s = 0; s < count; s++) {
        const uint32_t rec = sets + static_cast<uint32_t>(s) * 0x38;
        const uint32_t pts = mem_.at<uint32_t>(rec);
        const uint32_t tex_id = mem_.at<uint32_t>(rec + 4);
        const int n_pts = mem_.at<int32_t>(rec + 0x10);
        if (!pts || n_pts <= 0)
            continue;
        if (mem_.at<uint8_t>(rec + 0xc) != 0) {
            // the set's +0xc: each point (its size +0x14 not 0) is the model at +8
            // (none: nothing). Seen at most 2 pixels wide (focal / -z x size): a dot of
            // its colour darkened by its alpha, added. Else, inside the frustum, the model
            // turned by CreateViewMatrix(the point's +0x18 direction, +0x28 roll) times
            // the view, scaled by the size, faded by alpha / 256, at frame +0x2c x 256,
            // with the node's flags and 0x1000 (Render_DrawObject).
            const uint32_t mid = mem_.at<uint32_t>(rec + 8);
            Model* model = mid >= 1 && mid <= models_.size() ? models_[mid - 1].get() : nullptr;
            if (!model)
                continue;
            verts_.clear();
            for (int i = 0; i < n_pts; i++) {
                const uint32_t p = pts + static_cast<uint32_t>(i) * 0x4c;
                const float size = mem_.at<float>(p + 0x14);
                if (size == 0.0f)
                    continue;
                const float w[3] = {mem_.at<float>(p), mem_.at<float>(p + 4), mem_.at<float>(p + 8)};
                float v[3];
                apply(n.Rot, w, v);
                for (int k = 0; k < 3; k++)
                    v[k] += n.t[k];
                const float z = v[2] + -9.9999997e-05f; // g_Render_DepthEpsilon
                const float k = -(focal / z);
                const uint32_t colour = mem_.at<uint32_t>(p + 0xc);
                if (k * size <= 2.0f) {
                    if (!(v[2] < near_plane))
                        continue;
                    TLVertex t;
                    t.x = k * v[0] + half_w;
                    t.y = k * v[1] + half_h;
                    t.z = 1.0f - -(near_z / z);
                    t.rhw = 1.0f - t.z;
                    const uint32_t keep = 0xff - (colour >> 24);
                    t.diffuse = scale_rgb(colour, keep) | 0xff000000u;
                    verts_.push_back(t);
                    continue;
                }
                // the frustum (g_Frustum_*): the point's sphere of radius size against the
                // four side planes of the view
                const float hx = half_w / focal, hy = half_h / focal;
                if (std::fabs(v[0]) > -v[2] * hx + size * std::sqrt(1 + hx * hx) ||
                    std::fabs(v[1]) > -v[2] * hy + size * std::sqrt(1 + hy * hy))
                    continue;
                const float* dir = &mem_.at<float>(p + 0x18);
                const float roll = mem_.at<float>(p + 0x28);
                // CreateViewMatrix (0x4027a0)(dir, roll)
                const float sr = std::sin(roll), cr = std::cos(roll);
                float a[3] = {-(cr * dir[2]), sr * dir[2], cr * dir[0] - sr * dir[1]};
                float l = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
                if (l != 0.0f)
                    for (float& c : a)
                        c /= l;
                float b[3] = {a[2] * dir[1] - a[1] * dir[2], a[0] * dir[2] - a[2] * dir[0], a[1] * dir[0] - a[0] * dir[1]};
                l = std::sqrt(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
                if (l != 0.0f)
                    for (float& c : b)
                        c /= l;
                const float cv[9] = {-dir[0], -b[0], -a[0], -dir[1], -b[1], -a[1], -dir[2], -b[2], -a[2]};
                Node pn;
                float r[9];
                mul(view_rot, cv, r); // Matrix3x3Multiply(cv, view)
                for (int j = 0; j < 9; j++) {
                    pn.Rot[j] = r[j];
                    pn.M[j] = r[j] * size;
                }
                std::memcpy(pn.t, v, sizeof pn.t);
                pn.flags = n.flags | 0x1000;
                pn.transparency = static_cast<float>(colour >> 24) / 256.0f;
                pn.anim_frame = static_cast<int>(mem_.at<float>(p + 0x2c) * 256.0f);
                pn.lights = n.lights;
                if (model->mesh)
                    draw_mesh(*model->mesh, pn);
                else
                    draw_model(model, pn, 1);
            }
            if (!verts_.empty()) {
                // the dots: a point list, added, Z tested, not written
                RenderState rs;
                rs.blend = true;
                rs.src = kOne;
                rs.dst = kOne;
                rs.z_enable = true;
                rs.z_write = false;
                std::vector<TLVertex> tri;
                for (const TLVertex& t : verts_) {
                    TLVertex q = t;
                    const float fx = std::floor(t.x), fy = std::floor(t.y);
                    q.x = fx, q.y = fy;
                    tri.push_back(q);
                    q.x = fx + 2;
                    tri.push_back(q);
                    q.x = fx, q.y = fy + 2;
                    tri.push_back(q);
                }
                dev_.draw(rs, nullptr, tri.data(), static_cast<int>(tri.size()));
            }
            continue;
        }
        const TextureRecord* tr = tex_id ? texture_by_id(tex_id) : nullptr;
        verts_.clear();
        for (int i = 0; i < n_pts; i++) {
            const uint32_t p = pts + static_cast<uint32_t>(i) * 0x4c;
            const float w[3] = {mem_.at<float>(p), mem_.at<float>(p + 4), mem_.at<float>(p + 8)};
            uint32_t colour = mem_.at<uint32_t>(p + 0xc);
            const float size = mem_.at<float>(p + 0x14);
            float v[3];
            apply(n.Rot, w, v);
            for (int k = 0; k < 3; k++)
                v[k] += n.t[k];
            if (!(v[2] < near_plane))
                continue;
            const float k = -(focal / v[2]);
            const float sx = half_w + v[0] * k, sy = half_h + v[1] * k;
            const uint32_t keep = 255 - (colour >> 24);
            colour = scale_rgb(colour, keep) | 0xff000000u;
            TLVertex t;
            t.rhw = near_z / -v[2];
            t.z = 1.0f - t.rhw;
            t.diffuse = colour;
            if (!tr) {
                if (sx < 0 || sy < 0 || sx >= static_cast<float>(dev_.width()) || sy >= static_cast<float>(dev_.height()))
                    continue;
                const float d = 1.0f; // g_Render_DotSize (the card test's result; 1.0 on a usual card)
                const float fx = std::floor(sx), fy = std::floor(sy);
                t.x = fx;
                t.y = fy;
                verts_.push_back(t);
                t.x = fx + d + d;
                verts_.push_back(t);
                t.x = fx;
                t.y = fy + d + d;
                verts_.push_back(t);
                continue;
            }
            if (!(colour & 0xffffff) && !mem_.at<uint32_t>(p + 0xc))
                continue;
            if (!(size > 0))
                continue;
            const float h = k * size;
            if (sx + h < 0 || sx - h >= static_cast<float>(dev_.width()) || sy + h < 0 || sy - h >= static_cast<float>(dev_.height()))
                continue;
            int frame = static_cast<int>(mem_.at<float>(p + 0x18));
            frame = std::clamp(frame, 0, std::max(0, static_cast<int>(tr->frame_uv.size()) - 1));
            const float u0 = tr->frame_uv.empty() ? 0 : tr->frame_uv[static_cast<std::size_t>(frame)][0];
            const float v0 = tr->frame_uv.empty() ? 0 : tr->frame_uv[static_cast<std::size_t>(frame)][1];
            TLVertex q[4];
            for (auto& e : q)
                e = t;
            q[0].x = sx - h, q[0].y = sy - h, q[0].u = u0, q[0].v = v0;
            q[1].x = sx + h, q[1].y = sy - h, q[1].u = u0 + tr->frame_w, q[1].v = v0;
            q[2].x = sx + h, q[2].y = sy + h, q[2].u = u0 + tr->frame_w, q[2].v = v0 + tr->frame_h;
            q[3].x = sx - h, q[3].y = sy + h, q[3].u = u0, q[3].v = v0 + tr->frame_h;
            for (int k2 : {0, 2, 3, 0, 1, 2})
                verts_.push_back(q[k2]);
        }
        if (verts_.empty())
            continue;
        RenderState rs;
        rs.blend = true;
        rs.z_enable = true;
        if (tr && mem_.at<float>(rec + 0x14) == 99.0f) {
            rs.src = kSrcAlpha;
            rs.dst = kInvSrcAlpha;
            rs.z_write = true;
        } else {
            rs.src = kOne;
            rs.dst = kOne;
            rs.z_write = false;
        }
        rs.linear = tr != nullptr;
        dev_.draw(rs, tr ? &tr->tex : nullptr, verts_.data(), static_cast<int>(verts_.size()));
    }
}

// ClipAndDrawTriangles (0x4ff9f0): each point into view space; each triangle (n / 3)
// against the near plane (behind: z above g_NearClipPlane): none behind, kept; one,
// cut into two with two points on the plane (Vertex_LerpToNearPlane: position, uv and
// each colour byte by t x 65536 / 65536); two, the two moved onto the plane; three,
// dropped. A bug kept: the kept and cut triangles take the first triangle's indices,
// so only a single triangle comes out right. Then to the screen (x, y by
// -focal / (z + g_Render_DepthEpsilon), depth 1 + near / (z + eps), rhw 1 - depth)
// and drawn unculled, Z tested, not written: mode 1 adds (alpha forced to 255), mode
// 2 multiplies the background by one less the colour, mode 3 adds the colour times
// its alpha.
void Scene::clip_and_draw_triangles(const TLVertex* in, int n, int mode, TextureRecord* tex)
{
    std::vector<TLVertex> v(in, in + n);
    for (TLVertex& p : v) {
        const float w[3] = {p.x, p.y, p.z};
        float o[3];
        to_view(w, o);
        p.x = o[0], p.y = o[1], p.z = o[2];
    }
    const float near = -(near_z * 1.05f); // g_NearClipPlane
    const auto lerp = [&](const TLVertex& a, const TLVertex& b) {
        TLVertex o;
        const float t = (near - a.z) / (b.z - a.z);
        const int k = static_cast<int>(t * 65536.0f);
        const auto byte = [&](int sh) {
            const int ca = static_cast<int>((a.diffuse >> sh) & 0xff), cb = static_cast<int>((b.diffuse >> sh) & 0xff);
            const int d = (cb - ca) * k;
            return static_cast<uint32_t>(static_cast<uint8_t>(((d + ((d >> 31) & 0xffff)) >> 16) + ca)) << sh;
        };
        o.diffuse = byte(0) | byte(8) | byte(16) | byte(24);
        o.x = (b.x - a.x) * t + a.x;
        o.y = (b.y - a.y) * t + a.y;
        o.u = (b.u - a.u) * t + a.u;
        o.v = (b.v - a.v) * t + a.v;
        o.rhw = a.rhw;
        o.specular = a.specular;
        o.z = near;
        return o;
    };
    std::vector<uint16_t> idx;
    const int tris = n / 3;
    for (int t = 0; t < tris; t++) {
        int behind[3], nb = 0;
        for (int k = 0; k < 3; k++)
            if (near < v[static_cast<std::size_t>(t * 3 + k)].z)
                behind[nb++] = k;
        const auto first = [&](int k) { return static_cast<uint16_t>(k); }; // the first triangle's index k
        const uint16_t base = static_cast<uint16_t>(v.size());
        if (nb == 0) {
            idx.insert(idx.end(), {first(0), first(1), first(2)});
        } else if (nb == 1) {
            const int a = behind[0], b = a + 1 > 2 ? 0 : a + 1, c = b + 1 > 2 ? 0 : b + 1;
            const TLVertex n1 = lerp(v[first(a)], v[first(b)]), n2 = lerp(v[first(a)], v[first(c)]);
            v.push_back(n1);
            v.push_back(n2);
            idx.insert(idx.end(), {base, first(b), first(c), first(c), static_cast<uint16_t>(base + 1), base});
        } else if (nb == 2) {
            int k = 0;
            while (k == behind[0] || k == behind[1])
                k++;
            const TLVertex n1 = lerp(v[first(k)], v[first(behind[0])]), n2 = lerp(v[first(k)], v[first(behind[1])]);
            v.push_back(n1);
            v.push_back(n2);
            uint16_t tri[3];
            tri[k] = first(k);
            tri[behind[0]] = base;
            tri[behind[1]] = static_cast<uint16_t>(base + 1);
            idx.insert(idx.end(), {tri[0], tri[1], tri[2]});
        }
    }
    const float eps = -9.9999997e-05f; // g_Render_DepthEpsilon
    for (TLVertex& p : v) {
        const float f = -(focal / (eps + p.z));
        p.x = f * p.x + half_w;
        p.y = f * p.y + half_h;
        const float d = 1.0f - -(near_z / (eps + p.z));
        p.z = d;
        p.rhw = 1.0f - d;
    }
    RenderState rs;
    rs.blend = true;
    rs.z_enable = true;
    rs.z_write = false;
    if (mode == 1 || mode == 3) {
        rs.src = kOne;
        rs.dst = kOne;
    } else if (mode == 2) {
        rs.src = kZero;
        rs.dst = kInvSrcColor;
    }
    for (TLVertex& p : v) {
        if (mode == 1 || mode == 2)
            p.diffuse |= 0xff000000u;
        else if (mode == 3) {
            const uint32_t a = p.diffuse >> 24;
            p.diffuse = 0xff000000u | ((((p.diffuse >> 16) & 0xff) * a >> 8) << 16) | ((((p.diffuse >> 8) & 0xff) * a >> 8) << 8) |
                        ((p.diffuse & 0xff) * a >> 8);
        }
    }
    std::vector<TLVertex> out;
    for (uint16_t i : idx)
        out.push_back(v[i]);
    if (!out.empty())
        dev_.draw(rs, tex && tex->loaded ? &tex->tex : nullptr, out.data(), static_cast<int>(out.size()));
}

// Render_DrawLines3D (0x503910)(lines, n): each line (0x20 bytes: x, y, z, colour,
// x, y, z, colour) whose first colour is not 0, through the frame's view (the view
// rotation and origin, not the object's); the colours darkened by their alpha (c x
// (255 - a) >> 8, alpha then 255); one end in front of the near plane is enough, the
// other is cut at the plane (Vertex_LerpToNearPlane); then clipped to the screen
// (Line2D_Clip*) and drawn as a line list, added (ONE, ONE), Z tested and written,
// untextured.
void Scene::draw_lines_3d(uint32_t lines, int n)
{
    if (!lines || n <= 0)
        return;
    const float near = -(near_z * 1.05f); // g_NearClipPlane
    const float eps = -9.9999997e-05f;    // g_Render_DepthEpsilon
    std::vector<TLVertex> out;
    for (int i = 0; i < n; i++) {
        const uint32_t l = lines + static_cast<uint32_t>(i) * 0x20;
        if (mem_.at<uint32_t>(l + 0xc) == 0)
            continue;
        TLVertex e[2];
        for (int k = 0; k < 2; k++) {
            const uint32_t q = l + static_cast<uint32_t>(k) * 0x10;
            const float w[3] = {mem_.at<float>(q), mem_.at<float>(q + 4), mem_.at<float>(q + 8)};
            float v[3];
            apply(view_rot, w, v);
            e[k].x = v[0] + view_origin[0];
            e[k].y = v[1] + view_origin[1];
            e[k].z = v[2] + view_origin[2];
            const uint32_t c = mem_.at<uint32_t>(q + 0xc);
            const uint32_t keep = 0xff - (c >> 24);
            uint32_t d = 0xff000000u;
            for (int s = 0; s < 24; s += 8) {
                const int x = static_cast<int>((c >> s) & 0xff) * static_cast<int>(keep);
                d |= static_cast<uint32_t>(static_cast<uint8_t>((x + ((x >> 31) & 0xff)) >> 8)) << s;
            }
            e[k].diffuse = d;
            e[k].u = e[k].v = 0;
        }
        const bool in0 = e[0].z < near, in1 = e[1].z < near;
        if (!in0 && !in1)
            continue;
        const auto lerp = [&](const TLVertex& a, const TLVertex& b) {
            TLVertex o = a;
            const float t = (near - a.z) / (b.z - a.z);
            const int k = static_cast<int>(t * 65536.0f);
            uint32_t d = 0;
            for (int s = 0; s < 32; s += 8) {
                const int ca = static_cast<int>((a.diffuse >> s) & 0xff), cb = static_cast<int>((b.diffuse >> s) & 0xff);
                const int x = (cb - ca) * k;
                d |= static_cast<uint32_t>(static_cast<uint8_t>(((x + ((x >> 31) & 0xffff)) >> 16) + ca)) << s;
            }
            o.diffuse = d;
            o.x = (b.x - a.x) * t + a.x;
            o.y = (b.y - a.y) * t + a.y;
            o.z = near;
            return o;
        };
        if (e[0].z <= near) {
            if (near < e[1].z)
                e[1] = lerp(e[0], e[1]);
        } else
            e[0] = lerp(e[1], e[0]);
        bool ok = true;
        for (TLVertex& p : e) {
            const float zz = eps + p.z;
            const float f = -(focal / zz);
            p.x = f * p.x + half_w;
            p.y = f * p.y + half_h;
            const float d = 1.0f - -(near_z / zz);
            p.z = d;
            p.rhw = 1.0f - d;
        }
        // Line2D_ClipLeft/Right/Top/Bottom: the ends moved along the line onto the
        // screen's edges
        const float W = static_cast<float>(dev_.width()), H = static_cast<float>(dev_.height());
        const auto clip = [&](int axis, float lim, bool lower) {
            float a = axis == 0 ? e[0].x : e[0].y, b = axis == 0 ? e[1].x : e[1].y;
            const bool oa = lower ? a < lim : a > lim, ob = lower ? b < lim : b > lim;
            if (oa && ob) {
                ok = false;
                return;
            }
            if (!oa && !ob)
                return;
            TLVertex& o = oa ? e[0] : e[1];
            const TLVertex& in = oa ? e[1] : e[0];
            const float ov = axis == 0 ? o.x : o.y, iv = axis == 0 ? in.x : in.y;
            const float t = (lim - iv) / (ov - iv);
            o.x = (o.x - in.x) * t + in.x;
            o.y = (o.y - in.y) * t + in.y;
            o.z = (o.z - in.z) * t + in.z;
            o.rhw = 1.0f - o.z;
            (axis == 0 ? o.x : o.y) = lim;
            (void)a;
            (void)b;
        };
        clip(0, 0, true);
        if (ok)
            clip(0, W - 1, false);
        if (ok)
            clip(1, 0, true);
        if (ok)
            clip(1, H - 1, false);
        if (!ok)
            continue;
        out.push_back(e[0]);
        out.push_back(e[1]);
    }
    if (out.empty())
        return;
    RenderState rs;
    rs.blend = true;
    rs.src = kOne;
    rs.dst = kOne;
    rs.z_enable = true;
    rs.z_write = true;
    dev_.draw_lines(rs, nullptr, out.data(), static_cast<int>(out.size()));
}

void Scene::draw_particle_system(const std::vector<Particle>& ps, int mode, TextureRecord* tex)
{
    const float eps = -9.9999997e-05f; // g_Render_DepthEpsilon
    const int last = std::max(0, (tex ? tex->frames : 0) - 1);
    const float fw = tex ? tex->frame_w : 1.0f, fh = tex ? tex->frame_h : 1.0f;
    const float W = static_cast<float>(dev_.width()), H = static_cast<float>(dev_.height()); // g_Render_Clip*
    std::vector<TLVertex> out;
    for (const Particle& p : ps) {
        if (p.kind == 4 || !(0.0f < p.size))
            continue;
        const float w[3] = {p.x, p.y, p.z};
        float v[3];
        apply(view_rot, w, v);
        TLVertex t{};
        t.x = v[0] + view_origin[0];
        t.y = v[1] + view_origin[1];
        const float zv = v[2] + view_origin[2];
        if (0 <= mode && mode < 2) {
            const int k = 0xff - p.fade;
            t.diffuse = 0xff000000u | static_cast<uint32_t>(((p.red * k) & 0xff00) << 8) |
                        static_cast<uint32_t>((p.green * k) & 0xff00) | static_cast<uint32_t>((p.blue * k) >> 8);
        }
        const float zz = zv + eps;
        const float f = -(focal / zz);
        t.x = t.x * f + half_w;
        t.y = t.y * f + half_h;
        const float d = 1.0f - -(near_z / zz);
        t.z = d;
        t.rhw = 1.0f - d;
        const float h = f * p.size;
        if (!(0.0f <= t.x + h && t.x - h < W && 0.0f <= t.y + h && t.y - h < H))
            continue;
        const int frame = std::min(std::max(p.frame, 0), last);
        const float u0 = tex && !tex->frame_uv.empty() ? tex->frame_uv[static_cast<std::size_t>(frame)][0] : 0.0f;
        const float v0 = tex && !tex->frame_uv.empty() ? tex->frame_uv[static_cast<std::size_t>(frame)][1] : 0.0f;
        TLVertex q[4] = {t, t, t, t};
        q[0].x -= h, q[0].y -= h, q[0].u = u0, q[0].v = v0;
        q[1].x -= h, q[1].y += h, q[1].u = u0, q[1].v = fh + v0;
        q[2].x += h, q[2].y += h, q[2].u = fw + u0, q[2].v = fh + v0;
        q[3].x += h, q[3].y -= h, q[3].u = fw + u0, q[3].v = v0;
        for (int k : {0, 2, 3, 0, 2, 1})
            out.push_back(q[k]);
    }
    if (out.empty())
        return;
    RenderState rs;
    rs.blend = true;
    rs.z_enable = true;
    rs.linear = true;
    if (mode == 0) {
        rs.src = kOne;
        rs.dst = kOne;
        rs.z_write = false;
    } else if (mode == 1) {
        rs.src = kZero;
        rs.dst = kInvSrcColor;
        rs.z_write = false;
    } else {
        rs.src = kSrcAlpha;
        rs.dst = kInvSrcAlpha;
        rs.z_write = true;
    }
    dev_.draw(rs, tex && tex->loaded ? &tex->tex : nullptr, out.data(), static_cast<int>(out.size()));
}

void Scene::draw_line_3d(const float a[3], const float b[3], uint32_t colour)
{
    line_3d(a, colour, b, colour, true);
}

void Scene::draw_line_3d_gradient(const float a[3], uint32_t ca, const float b[3], uint32_t cb)
{
    line_3d(a, ca, b, cb, false);
}

void Scene::line_3d(const float a[3], uint32_t ca, const float b[3], uint32_t cb, bool z_write)
{
    const float near = -(near_z * 1.05f); // g_NearClipPlane
    const float eps = -9.9999997e-05f;    // g_Render_DepthEpsilon
    if (near < a[2] && near < b[2])
        return;
    TLVertex e[2]{};
    for (int k = 0; k < 2; k++) {
        const float* p = k ? b : a;
        e[k].x = p[0];
        e[k].y = p[1];
        e[k].z = p[2];
        e[k].diffuse = k ? cb : ca;
    }
    // Vertex_LerpToNearPlane, from the first end toward the second either way: the
    // place, and each colour byte by t x 65536 / 65536
    const auto lerp = [&](const TLVertex& p, const TLVertex& q) {
        TLVertex o = p;
        const float t = (near - p.z) / (q.z - p.z);
        const int k = static_cast<int>(t * 65536.0f);
        const auto byte = [&](int sh) {
            const int c0 = static_cast<int>((p.diffuse >> sh) & 0xff), c1 = static_cast<int>((q.diffuse >> sh) & 0xff);
            const int d = (c1 - c0) * k;
            return static_cast<uint32_t>(static_cast<uint8_t>(((d + ((d >> 31) & 0xffff)) >> 16) + c0)) << sh;
        };
        o.diffuse = byte(0) | byte(8) | byte(16) | byte(24);
        o.x = (q.x - p.x) * t + p.x;
        o.y = (q.y - p.y) * t + p.y;
        o.z = near;
        return o;
    };
    if (e[0].z <= near) {
        if (near < e[1].z)
            e[1] = lerp(e[0], e[1]);
    } else {
        e[0] = lerp(e[0], e[1]);
    }
    for (TLVertex& p : e) {
        const float zz = eps + p.z;
        const float f = -(focal / zz);
        p.x = f * p.x + half_w;
        p.y = f * p.y + half_h;
        const float d = 1.0f - -(near_z / zz);
        p.z = d;
        p.rhw = 1.0f - d;
    }
    RenderState rs;
    rs.blend = true;
    rs.src = kSrcAlpha;
    rs.dst = kInvSrcAlpha;
    rs.z_enable = true;
    rs.z_write = z_write;
    dev_.draw_lines(rs, nullptr, e, 2);
}

void compose_rotation(const float m[9], float out[9], float a, float b)
{
    float axis[3] = {b, -a, 0.0f};
    const float angle = static_cast<float>(std::sqrt(static_cast<double>(b * b + axis[1] * axis[1])));
    const float len =
        static_cast<float>(std::sqrt(static_cast<double>(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2])));
    if (len == 0.0f) {
        axis[0] = 1.0f;
    } else {
        axis[0] /= len;
        axis[1] /= len;
        axis[2] /= len;
    }
    float r[9];
    x87::rotation_matrix(axis, angle, r);
    x87::mat_mul(m, r, out);
}

} // namespace ig2::ui
