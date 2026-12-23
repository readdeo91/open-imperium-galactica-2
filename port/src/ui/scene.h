// The 3D scene of the original's screens: models made of object records, lights,
// sprite sets, callbacks, and the draw of one frame (Scene_RenderView 0x510fd0,
// Render_DrawObject 0x5050e0, ProcessDrawCommands).
//
// A model (the original's model record) holds object records (0x140 bytes each). An
// object refers to a model: a scene (.xvb, more objects) or a mesh (.xvo); an empty
// object refers to none and only carries callbacks, sprite sets or lights. A handle is
// (model, index), as the original's 8-byte {object, index} pairs.
//
// The flags of an object (+0x4c, mask +0x50) combine with its parent's when drawn:
// (own & ~mask) | (mask & parent). The root draws with 0x1000f. The bits read here:
//   1        light the vertices from the lights in force (else plain white)
//   2, 4     Z test, Z write
//   8        blend SRCALPHA / INVSRCALPHA, the fade in alpha (else ONE / ONE, the fade
//            scales the colour)
//   0x10     a second black pass of clipped triangles (not drawn here, see scene.cpp)
//   0x40000  do not take the parent's lights
//   0x200000 point filtering
//   0x2000000 no near clip, the depth with a near distance of 1
//   0x4000000 always the finest level of detail
// The original's SetObjectFlags clears bits (own and mask) and ClearObjectFlags sets
// them (own set, mask cleared): the names say the opposite of what they do. Here they
// are force_off and force_on.
#pragma once

#include "ui/assets.h"
#include "ui/device.h"

#include <functional>
#include <memory>
#include <vector>

namespace ig2 {
class Memory;
}

namespace ig2::ui {

struct Model;

struct Light {
    int type = -1; // 0 ambient, 1 directional, 2 point, -1 free
    uint32_t colour = 0; // 0xRRGGBB
    float v[3] = {0, 0, 0}; // direction (normalised) or position
    float range = 0;
};

struct Object {
    std::shared_ptr<Model> model; // null: an empty object
    std::string name;             // +0x34: the scene's name for it (loaded objects)
    float pos[3] = {0, 0, 0};     // +0: SetObjectPosition's value / 1024
    float scale[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; // +0x10
    float rot[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};   // +0x5c
    float euler[3] = {0, 0, 0};                   // +0xa4
    // +0xc0: the object's place in view space as last drawn (GetObjectProperties reads
    // it). Render_DrawObject (0x5050e0) writes it for each shown object it walks (node
    // +0xc0..+0xcc from the node's place); a hidden object keeps the old value, and
    // Object_Create leaves it as the slot had it (see add_object).
    float drawn[3] = {0, 0, 0};
    uint32_t own = 0xf, mask = 0xfffeffff;        // +0x4c, +0x50
    float transparency = 0; // +0x58 (0 = shown, 1 = gone)
    bool hidden = false;    // +0x48
    bool world = true;      // +0xe0: placed in its parent's space (0: in view space)
    int anim_frame = -1;    // +0xdc (frame x 256, -1 = the parent's)
    std::vector<Light> lights; // +0xe4 / +0xe8
    std::function<void()> callback; // +0xfc
    uint32_t sprite_sets = 0; // +0xf0: address of sprite set records (0x38 bytes) in the image
    int sprite_set_count = 0; // +0xec
    // +0xf8, +0xf4 (SetObjectProperties2 0x4019f0): a list of 3D lines in the image
    // (0x20 bytes each: a point, its colour, a point, its colour), drawn after the
    // sprite sets by Render_DrawLines3D
    uint32_t lines = 0;
    int line_count = 0;
    // +0x104 (ClearSubObject 0x4064a0): with flag 0x1000000, the world x below which
    // the object's triangles are cut away (0: the parent's)
    float cut = 0;
};

struct Model {
    std::string name;
    std::shared_ptr<XvMesh> mesh; // a mesh model; else a scene of objects
    float S[3] = {1024, 1024, 1024};
    float radius = 0;
    float fit_extent = 0; // XvModel::fit_extent
    int frames = 0;       // +0x24
    std::shared_ptr<const std::vector<float>> keys; // +0x30: XvModel::keys
    std::vector<Object> objects;
    std::shared_ptr<Model> next; // the next finer level of detail
};

struct Handle {
    Model* model = nullptr;
    int index = -1;
    Object* operator->() const { return &model->objects.at(static_cast<std::size_t>(index)); }
    Object& obj() const { return model->objects.at(static_cast<std::size_t>(index)); }
    explicit operator bool() const { return model && index >= 0; }
};

// CreateRotationMatrixFromEuler (0x401580)
void rotation_from_euler(float a, float b, float c, float out[9]);

// ComposeRotationMatrix (0x401ce0)(m, out, a, b): m times the turn about the axis
// (b, -a, 0) by sqrt(a² + b²); out must not be m
void compose_rotation(const float m[9], float out[9], float a, float b);

class Scene {
public:
    Scene(Device& dev, Assets& assets, Memory& mem) : dev_(dev), assets_(assets), mem_(mem) {}

    // InitializeModelCache / InitializeGlobalObjectPools: g_Scene_TopModel holding
    // g_Scene_WorldObject, an instance of g_Scene_WorldModel.
    void reset();
    Model* world_model() { return world_model_.get(); }
    Handle world_object() { return {top_.get(), 0}; }

    // LoadModelXVB: a new model from the file (each call its own copy).
    std::shared_ptr<Model> load_model(const std::string& name);
    std::shared_ptr<Model> create_empty_model(); // Model_CreateEmpty

    Handle create_scaled(const std::shared_ptr<Model>& model, Model* parent, float scale); // Object_CreateScaled
    Handle create_empty(Model* parent);                                                     // Object_CreateEmpty
    static Handle add_object(Model* parent, Object&& o); // Object_Create: a free slot or a new one
    static Handle sub_object(Handle h, int i);                                              // GetSubObject
    // LoadModel_ByName (0x405ea0): depth first through h's scene, the first object
    // whose name holds `name` (case ignored); false when none
    static bool find_by_name(Handle h, const std::string& name, Handle& out);

    // Model_GetNextSubObject (0x406120)(part, model, start): the first object of the
    // scene model from `start` whose name (upper case) holds `part` (upper case); -1
    // when none (and for a mesh model)
    static int next_sub_object(const Model* model, const std::string& part, int start);
    // Model_EndSubObjectIteration (0x406320): the model's next level of detail
    static Model* next_level(Model* model) { return model ? model->next.get() : nullptr; }
    // CreateUnitObject (0x4041f0)(model, parent, scale): an object whose matrix is
    // diag(scale x the model's S), unlike Object_CreateScaled's S / max S
    Handle create_unit(const std::shared_ptr<Model>& model, Model* parent, float scale);
    // StartObjectIteration (0x511d30) / Model_GatherWorldVertices (0x507a70): from the
    // top model (matrix diag(1024), no translation, flags 0xf), each mesh vertex
    // under an object whose flags hold 0x400, in world units, taking the last level
    // of detail of each scene; hidden objects are passed over
    struct GatherVertex {
        float x, y, z;
        const XvMesh* mesh;
        int index;
    };
    std::vector<GatherVertex> gather_vertices();
    // Scene_RayPickTopModel (0x511e80) / Model_RayPick (0x507c50): the segment from
    // `from` to `to` (world units) against the triangles of meshes whose flags hold
    // 0x100000, from the top model (matrix diag(1024), flags 0x1000f), the last level
    // of detail of each scene, hidden objects passed over. The hit nearest `from` goes
    // to `hit`; false (and hit 0) when none.
    bool ray_pick(const float from[3], const float to[3], float hit[3]);

    static void set_position(Handle h, float x, float y, float z); // SetObjectPosition (/1024)
    static void set_rotation(Handle h, float a, float b, float c); // SetObjectRotation
    static void set_rotation_matrix(Handle h, const float m[9]);   // Object_SetRotationMatrix
    static void multiply_scale(Handle h, float x, float y, float z); // Object_MultiplyScale
    static void add_rotation(Handle h, float a, float b, float c); // AddObjectRotation (0x404550)
    static void set_scale(Handle h, float x, float y, float z);    // SetObjectScaleNonUniform
    static void set_uniform_scale(Handle h, float s);              // Object_SetUniformScale
    static void force_off(Handle h, uint32_t f);                   // SetObjectFlags
    static void force_on(Handle h, uint32_t f);                    // ClearObjectFlags
    static void set_lit(Handle h, bool on);                        // SetObjectVisibility_Alt
    static void rotate_local(Handle h, const float axis[3], float angle); // RotateObjectLocal
    static void set_transparency(Handle h, float t);               // Object_SetTransparency
    static void set_hidden(Handle h, bool hidden);                 // SubObject_Hide / _Show
    static void set_world(Handle h, bool world);                   // SetObjectProperty_E0
    static void set_anim_frame(Handle h, float frame);             // Object_SetAnimFrame
    static void set_texture(Handle h, TextureRecord* t);           // SetObjectTexture
    static void unregister(Handle& h);                             // UnregisterObject
    static int add_light(Handle h, int type, uint32_t colour, const float v[3]); // Light_Add*
    static void set_light_vector(Handle h, int light, const float v[3]);         // Light_SetVector
    static void set_light_colour(Handle h, int light, uint32_t colour);          // Light_SetColour
    static void remove_light(Handle h, int light);                               // Light_Remove

    // The camera (Camera_SetEuler): view = R(angles) * (p - pivot) - offset.
    float pivot[3] = {0, 0, 0}, offset[3] = {0, 0, 0}, angles[3] = {0, 0, 0};
    float near_z = 0.4f; // g_Render_NearZ
    float lod_threshold = 1600.0f; // g_Render_LodThreshold (the colony: 0x15f9)
    float half_w = 320, half_h = 240; // g_ScreenWidthHalf / Height (screen pixels)

    // Scene_RenderView: draws the top model.
    // With look_at (Scene_Render's last argument, Scene_RenderView's param_3): the
    // camera is Camera_LookAt's, at `offset` looking at `pivot`, the angles unused.
    void render(bool look_at = false);
    // ClipAndDrawTriangles (0x4ff9f0): world-space triangles through the view, clipped
    // at the near plane, drawn with blend mode 1 (additive), 2 or 3 (see scene.cpp)
    void clip_and_draw_triangles(const TLVertex* in, int n, int mode, TextureRecord* tex);
    // Scene_Render's pick (g_Pick_*): with pick_active, the render finds the nearest
    // drawn triangle of an object with flag 0x80 under the screen point (pick_x,
    // pick_y); pick_world stays at 12345678 (0x4b3c614e) when nothing is hit
    bool pick_active = false;
    float pick_x = 0, pick_y = 0;
    float pick_view[3] = {0, 0, 0}, pick_world[3] = {0, 0, 0};
    const Object* pick_object = nullptr;
    // the hit object and its parents (the original walks up from the hit mesh node)
    std::vector<const Object*> pick_path;
    int pick_face = 0;
    void begin_pick(float x, float y)
    {
        pick_active = true;
        pick_x = x;
        pick_y = y;
        pick_view[0] = pick_view[1] = 0;
        pick_view[2] = -1e13f; // 0xd51184e7
        pick_world[0] = 12345678.0f;
        pick_world[1] = pick_world[2] = 0;
        pick_object = nullptr;
        pick_path.clear();
        pick_face = 0;
    }

    // the view of the frame being drawn (for callbacks and the 2D screens)
    float view_rot[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; // g_ViewRotation_M00..
    float view_origin[3] = {0, 0, 0};                // g_View_OriginX..
    float focal = 600;                                // g_FocalLength
    // view-space point to screen; false when behind the near plane
    bool project(const float v[3], float& sx, float& sy) const;
    void to_view(const float p[3], float out[3]) const;

    Device& dev() { return dev_; }
    Assets& assets() { return assets_; }

    // Sprite set records in the image hold a texture record pointer (+4); the port
    // writes a number for it instead (0 = none).
    uint32_t texture_id(TextureRecord* t)
    {
        if (!t)
            return 0;
        for (std::size_t i = 0; i < textures_.size(); i++)
            if (textures_[i] == t)
                return static_cast<uint32_t>(i + 1);
        textures_.push_back(t);
        return static_cast<uint32_t>(textures_.size());
    }
    TextureRecord* texture_by_id(uint32_t id) const
    {
        return id >= 1 && id <= textures_.size() ? textures_[id - 1] : nullptr;
    }
    // The same for a model in a sprite set record's +8 (the record's +0xc set: each
    // point drawn as the model, see draw_sprite_sets)
    uint32_t model_id(const std::shared_ptr<Model>& m)
    {
        if (!m)
            return 0;
        for (std::size_t i = 0; i < models_.size(); i++)
            if (models_[i] == m)
                return static_cast<uint32_t>(i + 1);
        models_.push_back(m);
        return static_cast<uint32_t>(models_.size());
    }
    // Render_DrawLines3D (0x503910)(lines, n): world-space lines (0x20 bytes each in
    // the image) through the frame's view, see scene.cpp
    void draw_lines_3d(uint32_t lines, int n);
    // An effect list's particle (CreateVisualEffect 0x428f70's 0x40 bytes): +0 the
    // velocity, +0xc the place, +0x18 red, green, blue, +0x24 how faded (0..255),
    // +0x28, +0x2c the size, +0x30 the kind (4: not drawn), +0x34, +0x38 the frame
    struct Particle {
        float vx = 0, vy = 0, vz = 0, x = 0, y = 0, z = 0;
        int red = 0, green = 0, blue = 0, fade = 0, f28 = 0;
        float size = 0;
        int kind = 0, f34 = 0, frame = 0, f3c = 0;
    };
    // DrawParticleSystem (0x501af0)(list): each particle (kind 4 and sizes <= 0 left
    // out) as a square of size x 2 facing the screen (not cut at the near plane), its
    // colour darkened by the fade (modes 0 and 1), its texture frame clamped to the
    // texture's; mode 0 adds (ONE, ONE), 1 darkens (ZERO, INVSRCCOLOR), 2 blends
    // by alpha and writes Z
    void draw_particle_system(const std::vector<Particle>& ps, int mode, TextureRecord* tex);
    // Draw3DLine (0x4fe6b0)(a, b, colour): a line between two view-space points, cut at
    // the near plane, alpha blended, Z tested and written (g_Render_LineZOffset is
    // never set: 0)
    void draw_line_3d(const float a[3], const float b[3], uint32_t colour);
    // Draw3DLine_Gradient (0x4fe920)(a, b): the same with a colour at each end (the
    // fourth float of each), Z not written
    void draw_line_3d_gradient(const float a[3], uint32_t ca, const float b[3], uint32_t cb);

private:
    struct Node;
    void draw_model(Model* model, const Node& parent, int depth);
    void draw_mesh(const XvMesh& mesh, const Node& node);
    void draw_sprite_sets(uint32_t sets, int count, const Node& node);
    void pick_triangle(float ax, float ay, float az, float bx, float by, float bz, float cx, float cy, float cz, int face);
    const Object* pick_current_ = nullptr;
    std::vector<const Object*> path_;
    std::shared_ptr<Model> from_xv(const std::shared_ptr<XvModel>& xv);

    void line_3d(const float a[3], uint32_t ca, const float b[3], uint32_t cb, bool z_write);
    Device& dev_;
    Assets& assets_;
    Memory& mem_;
    std::shared_ptr<Model> top_, world_model_;
    std::vector<TLVertex> verts_;
    std::vector<TLVertex> pass_verts_; // flag 0x10's depth pass: the mesh's points of this draw
    std::vector<TextureRecord*> textures_;
    std::vector<std::shared_ptr<Model>> models_;
};

} // namespace ig2::ui
