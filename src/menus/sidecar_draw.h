#pragma once
// How the front end draws ("SidecarSDK::CRenderContext"): rectangles in units of 640x480 with a stack of matrices, of colours and of areas.
#include "menus/sidecar.h"
#include "menus/slot.h"
#include "sidecar/element.h"
#include <cstddef>

namespace xmn::menus::sidecar {
struct Tint { float red, green, blue, alpha; };             // 0 to 1
using xmn::sidecar::Area;
struct Placement { float x, y, width, height; };
Placement placement();                                     // the 4:3 part of the window where the front end is, in pixels
struct Matrix { float m[4][4]; };                           // moves with its last column

// A resource of the library: a font, a text table, a picture or a part of one.
struct Resource {
    enum Function : uint32_t { AddUser = 0, RemoveUser = 1, Part = 2, Kind = 5, Data = 6 };
    static constexpr uint16_t kPart = 0x299, kPicture = 0x29a;
    addr table;
    template <class R, class... A> R call(Function f, A... args) { return port::virtual_call<R>(this, f, args...); }
    uint16_t kind() { return uint16_t(call<uint32_t>(Kind)); }
};
// The data of a resource begins with a table of places, counted from the end of that table.
template <uint32_t Places> struct ResourceData {
    uint32_t places[Places];
    addr at(uint32_t i) const { return guest::to_guest(this + 1) + places[i]; }
    uint32_t number(uint32_t i) const { return guest::ref<uint32_t>(at(i)); }
};
struct PictureData : ResourceData<6> { enum : uint32_t { Width, Height, Bits, Pixels, unknown_4, Palette }; };
struct PartData : ResourceData<5> { enum : uint32_t { Left, Top, Right, Bottom, IsTurned }; };

struct Texture { addr texture, material; uint32_t width, height; };
struct Textures : Map<uint32_t, Texture> {                  // by the address of the resource
    void link(Node*);
    Node* insert(uint32_t key, const Texture&);
    void remove(Node*);
    void clear();
    static Node* first(Node* root);                         // in order
    static Node* after(Node*);
};
static_assert(sizeof(Textures::Node) == 0x20);
struct TextureNodes {                                       // where all of these nodes come from
    Ptr<Textures::Node> begin, end;
    uint32_t used;
    Ptr<Textures::Node> unused;                             // the first word leads to the next one
    void fill();
    Textures::Node* take();
    void give_back(Textures::Node*);
};

struct Picture {                                            // the frame that the library draws, see RenderContext::begin
    enum Function : uint32_t { Root = 0, Values = 2, Draw = 0, Release = 11, End = 12 };
};

struct RenderContext {
    static constexpr uint32_t kDeepest = 32;
    template <class T> struct Stack {
        T all[kDeepest];
        uint32_t count;
        void push(const T& t) { all[count++] = t; }
        const T& pop() { return all[--count]; }
    };
    addr table, loader_table;                               // the second one hears of pictures that come and go
    Stack<Matrix> matrices;
    Matrix matrix;
    Stack<Tint> tints;
    Tint tint;
    Stack<Area> areas;
    Area area;                                              // nothing is drawn outside
    Textures textures, used;                                // used: in this picture
    uint32_t bytes_used;
    Texture texture;                                        // the one that is drawn

    RenderContext* construct();
    void destruct();
    bool attach();
    bool detach();
    bool begin(void* picture);                              // draws all of it
    bool load(Resource*);
    void unload(Resource*);

    void push_matrix() { matrices.push(matrix); }
    void pop_matrix() { matrix = matrices.pop(); }
    void move(float x, float y, float z);
    void scale(float x, float y, float z);
    void push_tint() { tints.push(tint); }
    void pop_tint() { tint = tints.pop(); }
    void multiply_tint(const Tint&);
    void push_area(float width, float height);
    void pop_area();

    void use(Resource*);
    void fill(float left, float top, float right, float bottom);
    void draw_part(const Area& to, const Area& of_texture, bool is_turned); // of_texture: in pixels
    void draw(Resource*);
private:
    Colour colour() const;
    Area on_screen(const Area&) const;
    void draw_quad(const Area&, const float (*places)[2], addr material);
};
static_assert(offsetof(RenderContext, matrix) == 0x80c && offsetof(RenderContext, tint) == 0xa50 && offsetof(RenderContext, area) == 0xc64 && offsetof(RenderContext, bytes_used) == 0xc84
    && sizeof(RenderContext) == 0xc98);
Matrix product(const Matrix&, const Matrix&);
} // namespace xmn::menus::sidecar
