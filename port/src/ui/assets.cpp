#include "ui/assets.h"

#include "core/archive.h"
#include "core/memory.h"

#include <algorithm>
#include <cmath>

#include <cstring>

namespace ig2::ui {

namespace {

template <class T> T rd(const std::vector<uint8_t>& b, std::size_t p)
{
    T v{};
    if (p + sizeof(T) <= b.size())
        std::memcpy(&v, b.data() + p, sizeof(T));
    return v;
}

std::string cstr(const std::vector<uint8_t>& b, std::size_t p, std::size_t n = 16)
{
    std::string s;
    for (std::size_t i = 0; i < n && p + i < b.size() && b[p + i]; i++)
        s += static_cast<char>(b[p + i]);
    return s;
}

std::string stem_of(const std::string& name)
{
    const auto dot = name.rfind('.');
    return dot == std::string::npos ? name : name.substr(0, dot);
}

// header of a scene or mesh: marker -1/-2 = three floats, else three int16
std::size_t header3(const std::vector<uint8_t>& b, std::size_t p, float out[3])
{
    const int16_t m = rd<int16_t>(b, p);
    if (m == -1 || m == -2) {
        for (int i = 0; i < 3; i++)
            out[i] = rd<float>(b, p + 2 + static_cast<std::size_t>(i) * 4);
        return p + 14;
    }
    for (int i = 0; i < 3; i++)
        out[i] = static_cast<float>(rd<int16_t>(b, p + static_cast<std::size_t>(i) * 2));
    return p + 6;
}

} // namespace

std::vector<uint8_t> Assets::read(const std::string& path) const
{
    auto r = data_.read(path);
    return r ? std::move(*r) : std::vector<uint8_t>{};
}

TextureRecord* Assets::load_texture(const std::string& name, int frames)
{
    const std::string full = texture_folder + name;
    const std::string key = lower_ascii(full);
    if (auto it = textures_.find(key); it != textures_.end())
        return it->second.get();
    auto rec = std::make_unique<TextureRecord>();
    rec->name = full;
    // TextureRecord_LoadFile: name, then name with the last letter 't' (alpha from
    // black), then 'f'
    std::vector<uint8_t> file = read(full);
    if (file.empty() && !full.empty()) {
        std::string t = full;
        t.back() = 't';
        file = read(t);
        if (!file.empty())
            rec->alpha_from_black = true;
        else {
            t.back() = 'f';
            file = read(t);
        }
    }
    if (auto im = decode_bmp(file)) {
        if (rec->alpha_from_black)
            for (std::size_t i = 0; i + 3 < im->rgba.size(); i += 4)
                if (!im->rgba[i] && !im->rgba[i + 1] && !im->rgba[i + 2])
                    im->rgba[i + 3] = 0;
        rec->tex = dev_.create_texture(*im);
        rec->loaded = true;
    }
    rec->frames = frames;
    if (frames == 0) {
        rec->frame_uv.push_back({0, 0});
        rec->frame_w = rec->frame_h = 1;
    } else {
        const int n = static_cast<int>(std::sqrt(static_cast<double>(frames)));
        const float s = 1.0f / static_cast<float>(n);
        rec->frame_w = rec->frame_h = s;
        for (int i = 0; i < frames; i++)
            rec->frame_uv.push_back({static_cast<float>(i % n) * s, static_cast<float>(i / n) * s});
    }
    TextureRecord* p = rec.get();
    textures_[key] = std::move(rec);
    return p;
}

void Assets::clear_texture_cache()
{
    for (auto& [k, t] : textures_)
        dev_.destroy_texture(t->tex);
    textures_.clear();
    // the cached models' materials point at the records just freed: they are loaded
    // again (with new records) when next asked for
    models_.clear();
}

std::shared_ptr<XvModel> Assets::load_xvb(const std::vector<uint8_t>& b, const std::map<std::string, uint32_t>& dir,
                                          const std::string& stem, const std::string& entry, int depth)
{
    auto it = dir.find(lower_ascii(entry));
    if (it == dir.end() || depth > 8)
        return nullptr;
    auto model = std::make_shared<XvModel>();
    model->name = entry;
    std::size_t p = header3(b, it->second, model->S);
    model->frames = rd<int32_t>(b, p);
    const std::string next = cstr(b, p + 8);
    const int count = rd<uint16_t>(b, p + 24);
    p += 26;
    for (int g = 0; g < count; g++, p += 0x44) {
        XvNode n;
        for (int i = 0; i < 3; i++)
            n.pos[i] = rd<float>(b, p + static_cast<std::size_t>(i) * 4);
        for (int i = 0; i < 9; i++)
            n.M[i] = rd<float>(b, p + 0x10 + static_cast<std::size_t>(i) * 4);
        n.name = cstr(b, p + 0x34);
        if (auto mo = dir.find(lower_ascii(stem + "-" + n.name + ".xvo")); mo != dir.end()) {
            auto mesh = std::make_shared<XvMesh>();
            mesh->name = n.name;
            const uint32_t off = mo->second;
            std::size_t q = header3(b, off, mesh->extent);
            const int16_t mk = rd<int16_t>(b, off);
            const int nv = rd<uint16_t>(b, q);
            int nf = 0, nm = 1;
            if (mk == -1) {
                nf = rd<uint16_t>(b, off + 0x2a);
                q = off + 0x2c;
            } else if (mk == -2) {
                nf = rd<uint16_t>(b, off + 0x2a);
                nm = static_cast<int>(rd<uint32_t>(b, off + 0x2c));
                q = off + 0x30;
            } else {
                nf = rd<uint16_t>(b, off + 0x22);
                q = off + 0x24;
            }
            nm = std::clamp(nm, 0, 64);
            for (int k = 0; k < nm; k++, q += 16) {
                const std::string mat = cstr(b, q);
                TextureRecord* tex = nullptr;
                if (auto xm = dir.find(lower_ascii(stem + "-" + mat + ".xvm")); xm != dir.end()) {
                    const std::string file = cstr(b, xm->second + 0x10);
                    if (!file.empty())
                        tex = load_texture(file);
                }
                mesh->materials.push_back(tex);
            }
            for (int k = 0; k < nv; k++, q += 32) {
                XvVertex v{};
                std::memcpy(&v, b.data() + std::min(q, b.size() - 32), 32);
                mesh->v.push_back(v);
                mesh->radius = std::max(mesh->radius, std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z));
            }
            for (int k = 0; k < nf; k++, q += 8) {
                XvFace f{rd<uint16_t>(b, q), rd<uint16_t>(b, q + 2), rd<uint16_t>(b, q + 4), rd<uint16_t>(b, q + 6)};
                if (f.a < nv && f.b < nv && f.c < nv)
                    mesh->f.push_back(f);
            }
            n.mesh = mesh;
        } else if (lower_ascii(stem + "-" + n.name + ".xvb") != lower_ascii(entry)) {
            n.sub = load_xvb(b, dir, stem, stem + "-" + n.name + ".xvb", depth + 1);
        }
        model->nodes.push_back(std::move(n));
    }
    // the keyframes: frames x nodes x 21 floats, straight after the nodes
    if (model->frames > 0 && count > 0) {
        const std::size_t nk = static_cast<std::size_t>(model->frames) * static_cast<std::size_t>(count) * 21;
        if (p + nk * 4 <= b.size()) {
            auto keys = std::make_shared<std::vector<float>>(nk);
            std::memcpy(keys->data(), b.data() + p, nk * 4);
            model->keys = keys;
        }
    }
    // the model's radius: each node's reach (position + scaled mesh or nested scene)
    for (const XvNode& n : model->nodes) {
        const float sc = std::max({std::fabs(n.M[0]) + std::fabs(n.M[1]) + std::fabs(n.M[2]),
                                   std::fabs(n.M[3]) + std::fabs(n.M[4]) + std::fabs(n.M[5]),
                                   std::fabs(n.M[6]) + std::fabs(n.M[7]) + std::fabs(n.M[8])});
        const float reach = n.mesh ? n.mesh->radius : n.sub ? n.sub->radius / 1024.0f : 0.0f;
        const float d = std::sqrt(n.pos[0] * n.pos[0] + n.pos[1] * n.pos[1] + n.pos[2] * n.pos[2]) + sc * reach;
        model->radius = std::max(model->radius, d * std::max({model->S[0], model->S[1], model->S[2]}));
    }
    if (depth == 0 && !next.empty())
        model->next = load_model(next);
    if (depth == 0) {
        bool skip = model->nodes.size() > 1 && !model->nodes[0].mesh;
        for (const XvModel* l = model.get(); l; l = l->next.get())
            if (l->frames > 2)
                skip = true;
        if (!skip) {
            float e[3] = {0, 0, 0};
            const auto walk = [&](auto&& self, const XvModel& sc, const float* pre, const float* off) -> void {
                // pre: the parent's 3x3 (row-major) times this scene's S scaling
                for (const XvNode& n : sc.nodes) {
                    float A[9], t[3];
                    for (int r = 0; r < 3; r++) {
                        t[r] = off[r];
                        for (int c = 0; c < 3; c++) {
                            t[r] += pre[r * 3 + c] * n.pos[c];
                            A[r * 3 + c] = 0;
                            for (int k = 0; k < 3; k++)
                                A[r * 3 + c] += pre[r * 3 + k] * n.M[k * 3 + c];
                        }
                    }
                    if (n.mesh) {
                        for (const XvVertex& v : n.mesh->v) {
                            const float q[3] = {v.x, v.y, v.z};
                            for (int r = 0; r < 3; r++) {
                                const float w = t[r] + A[r * 3] * q[0] + A[r * 3 + 1] * q[1] + A[r * 3 + 2] * q[2];
                                e[r] = std::max(e[r], std::fabs(w));
                            }
                        }
                    } else if (n.sub) {
                        float B[9];
                        for (int r = 0; r < 3; r++)
                            for (int c = 0; c < 3; c++)
                                B[r * 3 + c] = A[r * 3 + c] * n.sub->S[c] / 1024.0f;
                        self(self, *n.sub, B, t);
                    }
                }
            };
            const float D[9] = {model->S[0], 0, 0, 0, model->S[1], 0, 0, 0, model->S[2]};
            const float z[3] = {0, 0, 0};
            walk(walk, *model, D, z);
            model->fit_extent = std::max({e[0], e[1], e[2]});
        }
    }
    return model;
}

std::shared_ptr<XvModel> Assets::load_model(const std::string& name)
{
    const std::string key = lower_ascii(vector_folder + name);
    if (auto it = models_.find(key); it != models_.end())
        return it->second;
    models_[key] = nullptr; // a chain that names itself ends here
    const std::string stem = stem_of(name);
    const std::vector<uint8_t> b = read(vector_folder + stem + ".xv");
    std::shared_ptr<XvModel> model;
    if (b.size() >= 4) {
        const uint32_t n = rd<uint32_t>(b, b.size() - 4);
        std::map<std::string, uint32_t> dir;
        if (static_cast<std::size_t>(n) * 68 + 4 <= b.size()) {
            const std::size_t p = b.size() - 4 - static_cast<std::size_t>(n) * 68;
            for (uint32_t k = 0; k < n; k++)
                dir[lower_ascii(cstr(b, p + k * 68 + 4, 64))] = rd<uint32_t>(b, p + k * 68);
        }
        model = load_xvb(b, dir, stem, stem + ".xvb", 0);
    }
    models_[key] = model;
    return model;
}

Assets::UIImage* Assets::ui_image(const Memory& m, int id)
{
    UIImage& u = ui_images_[id];
    if (u.loaded)
        return &u;
    u.loaded = true;
    const std::string name = mem_cstr(m, 0x6ca208 + static_cast<uint32_t>(id) * 0x118, 0x100); // g_UIImage_FileName
    std::string path = name.rfind("..", 0) == 0 ? name.substr(3) : "screen\\" + name;
    if (auto im = decode_bmp(read(path))) {
        u.img = std::move(*im);
        u.opaque = dev_.create_texture(u.img);
        Image k = u.img;
        for (std::size_t i = 0; i + 3 < k.rgba.size(); i += 4)
            if (!k.rgba[i] && !k.rgba[i + 1] && !k.rgba[i + 2])
                k.rgba[i + 3] = 0;
        u.keyed = dev_.create_texture(k);
    }
    return &u;
}

void Assets::capture_screen_to_image(int n)
{
    UIImage& u = ui_images_[n + 0x33];
    dev_.destroy_texture(u.opaque);
    dev_.destroy_texture(u.keyed);
    u.img = dev_.read_pixels();
    for (std::size_t i = 3; i < u.img.rgba.size(); i += 4)
        u.img.rgba[i] = 0xff;
    u.opaque = dev_.create_texture(u.img);
    Image k = u.img;
    for (std::size_t i = 0; i + 3 < k.rgba.size(); i += 4)
        if (!k.rgba[i] && !k.rgba[i + 1] && !k.rgba[i + 2])
            k.rgba[i + 3] = 0;
    u.keyed = dev_.create_texture(k);
    u.loaded = true;
}

} // namespace ig2::ui
