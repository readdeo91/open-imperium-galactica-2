// The 3D screens' files: textures (LoadTexture), models (.xv, LoadModelXVB) and the
// UI images (the table at 0x6ca208), read from the game's archives.
#pragma once

#include "ui/bmp.h"
#include "ui/device.h"

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace ig2 {
class DataFiles;
class Memory;
} // namespace ig2

namespace ig2::ui {

// A texture record (LoadTexture, 0x1dd bytes in the original). `frames` > 0 splits
// it into a sqrt(frames) x sqrt(frames) grid of animation frames (+0x194, +0x1c4
// frame offsets, +0x1bc/+0x1c0 frame size); 0 is one frame of the whole picture.
struct TextureRecord {
    std::string name;
    Texture tex;
    bool alpha_from_black = false; // +0x19a: the file was a .bmt (else alpha is opaque)
    int frames = 0;
    std::vector<std::array<float, 2>> frame_uv;
    float frame_w = 1, frame_h = 1;
    bool loaded = false;
};

// One .xvo mesh.
struct XvVertex {
    float x, y, z, nx, ny, nz, u, v;
};
struct XvFace {
    uint16_t a, b, c, material;
};
struct XvMesh {
    std::string name;
    float extent[3] = {1, 1, 1};
    std::vector<XvVertex> v;
    std::vector<XvFace> f;
    std::vector<TextureRecord*> materials; // by the mesh's material list
    float radius = 0; // the largest vertex distance from the origin
};

struct XvModel;

// An object of a scene (.xvb): a mesh or a nested scene, placed by pos + M * p.
struct XvNode {
    std::string name;
    float pos[3] = {0, 0, 0};
    float M[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    std::shared_ptr<XvMesh> mesh;
    std::shared_ptr<XvModel> sub;
};

// A scene (.xvb) and its chain of detail levels (`next`: the next .xvb named in the
// scene, the next finer level).
struct XvModel {
    std::string name;
    float S[3] = {1024, 1024, 1024};
    int frames = 0;
    std::vector<XvNode> nodes;
    // the keyframes after the nodes (Model_LoadXVFile, the model's +0x30): per frame,
    // per node 21 floats (0x54 bytes): a 3x3 matrix (with scale), a rotation, a
    // position; empty when the file has none
    std::shared_ptr<const std::vector<float>> keys;
    std::shared_ptr<XvModel> next;
    float radius = 0; // in model units (S x node space)
    // Model_LoadXVFile (0x50c790): the largest of the bounds' half extents about the
    // origin, each axis in S x node space (0: bounds skipped, a scene of more than
    // one object whose first is a scene, or a level with more than 2 frames)
    float fit_extent = 0;
};

class Assets {
public:
    Assets(const DataFiles& data, Device& dev) : data_(data), dev_(dev) {}

    // g_Texture_Folder ("textures\starmap\") and g_Str_VectorCopyBuffer ("vector\starmap\")
    std::string texture_folder = "textures\\starmap\\";
    std::string vector_folder = "vector\\starmap\\";

    // LoadTexture (0x50f650...): folder + name, cached by the full name (case ignored).
    // Tries name, then the name ending in 't' (.bmt: alpha from black), then 'f'.
    TextureRecord* load_texture(const std::string& name, int frames = 0);
    void clear_texture_cache(); // ClearTextureCache

    // LoadModelXVB: the model `name` (e.g. "b00.xvb") from vector_folder + its .xv file,
    // with its chain of detail levels. Textures come from texture_folder as it is now.
    std::shared_ptr<XvModel> load_model(const std::string& name);

    // The UI images (0x6ca208, 0x118 bytes each): the file named in the image's table
    // entry, under screen\ unless it starts with "..". Colour-keyed copy: black is
    // transparent (BlitSurfaceEx with the key).
    struct UIImage {
        Image img;
        Texture opaque, keyed;
        bool loaded = false;
    };
    UIImage* ui_image(const Memory& m, int id);
    // UIImage_Unload for one image: read again (its table entry may name another file)
    void unload_ui_image(int id) { ui_images_.erase(id); }
    // UI_CaptureScreenToImage (0x4f1a00)(n): the screen as drawn so far becomes UI
    // image 0x33 + n (UIImage_CreateBlank at the screen's size, the back buffer
    // copied in)
    void capture_screen_to_image(int n);

    std::vector<uint8_t> read(const std::string& path) const;

private:
    std::shared_ptr<XvModel> load_xvb(const std::vector<uint8_t>& file, const std::map<std::string, uint32_t>& dir,
                                      const std::string& stem, const std::string& entry, int depth);
    const DataFiles& data_;
    Device& dev_;
    std::map<std::string, std::unique_ptr<TextureRecord>> textures_;
    std::map<std::string, std::shared_ptr<XvModel>> models_;
    std::map<int, UIImage> ui_images_;
};

} // namespace ig2::ui
