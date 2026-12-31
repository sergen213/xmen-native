// Our shapes, made up: fields, users, boxes, points, children, a sphere's mass and rays through Jolt. No original code or data is needed; the numbers
// follow from the geometry and are exact.
#include "bodies/shape.h"
#include <gtest/gtest.h>
#include <sys/mman.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

using namespace xmn;
using namespace xmn::bodies;
using guest::addr;
namespace {
std::vector<addr> g_given;                                 // blocks given back
constexpr Matrix kHere{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 0}}};
Matrix at(float x, float y, float z) {
    Matrix m = kHere;
    m.row[3] = {x, y, z, 0};
    return m;
}
class Shapes : public testing::Test {
protected:
    static void SetUpTestSuite() { ASSERT_TRUE(guest::init_memory()); }
    void SetUp() override {
        use_heap({[](uint32_t bytes, uint32_t) { return guest::alloc(bytes); }, [](addr block, uint32_t, uint32_t) { g_given.push_back(block); }});
        g_given.clear();
    }
    static bool given_back(const Shape* s) { return std::ranges::find(g_given, guest::to_guest(s)) != g_given.end(); }
    template <class T> static T* value(const T& v) {
        T* const to = guest::ptr<T>(guest::alloc(sizeof(T)));
        *to = v;
        return to;
    }
    static Shape* sphere(float radius) { return make_sphere(allocate(0x10), radius); }
    static Shape* box(float x, float y, float z, float radius = 0) { return make_box(allocate(0x20), value(Vector{x, y, z, 0}), radius); }
    static void expect_box(const Shape* s, const Matrix& place, float tolerance, const Vector& low, const Vector& high) {
        Box b;
        bounds(s, value(place), tolerance, &b);
        for (int k = 0; k < 3; ++k) {
            EXPECT_FLOAT_EQ((&b.low.x)[k], (&low.x)[k]) << "low " << k;
            EXPECT_FLOAT_EQ((&b.high.x)[k], (&high.x)[k]) << "high " << k;
        }
    }
    static float fraction(const Shape* s, const Vector& from, const Vector& to) {
        const auto hit = cast_ray(s, from, to);
        return hit ? hit->fraction : -1;
    }
};

TEST_F(Shapes, SphereBoxAndTheirBounds) {
    Shape* const s = sphere(2);
    EXPECT_EQ(s->bytes, 0x10);
    EXPECT_EQ(s->users, 1);
    EXPECT_EQ(kind_of(s), Kind::Sphere);
    EXPECT_EQ(type_of(Kind::Sphere), 4u);
    expect_box(s, at(1, 2, 3), 0.5f, {-1.5f, -0.5f, 0.5f, 0}, {3.5f, 4.5f, 5.5f, 0});

    Shape* const b = box(1, 3, 2, 0.5f);
    EXPECT_EQ(static_cast<BoxShape*>(b)->half.w, 1);       // the smallest half size
    Matrix turned = at(10, 0, 0);                          // x and y change places
    turned.row[0] = {0, 1, 0, 0};
    turned.row[1] = {-1, 0, 0, 0};
    expect_box(b, turned, 0, {6.5f, -1.5f, -2.5f, 0}, {13.5f, 1.5f, 2.5f, 0});
    EXPECT_NEAR(fraction(s, {-4, 0, 0, 0}, {4, 0, 0, 0}), 0.25f, 1e-5f);
    EXPECT_EQ(fraction(s, {0, 0, 0, 0}, {4, 0, 0, 0}), -1); // from inside nothing is hit
    EXPECT_NEAR(fraction(b, {-3, 0, 0, 0}, {3, 0, 0, 0}), 0.25f, 1e-5f);
}

TEST_F(Shapes, CapsuleAndCylinder) {
    const Vector from{0, 0, 0, 0}, to{0, 4, 0, 0};
    Shape* const capsule = make_capsule(allocate(0x30), value(from), value(to), 1);
    EXPECT_EQ(static_cast<CapsuleShape*>(capsule)->to.w, 1);
    expect_box(capsule, at(0, 0, 0), 0, {-1, -1, -1, 0}, {1, 5, 1, 0});
    EXPECT_NEAR(fraction(capsule, {-3, 2, 0, 0}, {1, 2, 0, 0}), 0.5f, 1e-5f);

    Shape* const made = make_cylinder(allocate(0x60), value(from), value(to), 2, 0.5f);
    const auto& c = *static_cast<CylinderShape*>(made);
    EXPECT_EQ(c.from.w, 2.5f);
    EXPECT_EQ(c.width, 2);
    EXPECT_EQ(c.side.y, 0);                                // across the axis, which is y
    EXPECT_FLOAT_EQ(c.side.x * c.side.x + c.side.z * c.side.z, 1);
    const float side = std::sqrt(1.01f), along = std::sqrt(0.01f); // the original takes 1.01 for 1
    expect_box(made, at(0, 0, 0), 0, {-0.5f - 2 * side, -0.5f - 2 * along, -0.5f - 2 * side, 0}, {0.5f + 2 * side, 4.5f + 2 * along, 0.5f + 2 * side, 0});
    EXPECT_NEAR(fraction(made, {-5, 2, 0, 0}, {0, 2, 0, 0}), 0.5f, 1e-4f);
}

TEST_F(Shapes, ConvexPointsKeepBlocksOfFour) {
    const float corners[5][3] = {{0, 0, 0}, {2, 0, 0}, {0, 2, 0}, {0, 0, 2}, {2, 2, 2}};
    const addr source = guest::alloc(sizeof corners);
    std::memcpy(guest::ptr(source), corners, sizeof corners);
    Vector* const plane = value(Vector{-1, 0, 0, 0});
    const auto planes = value(zge::PhysicsArray<Vector>{{guest::to_guest(plane)}, 1, 1u | zge::PhysicsArray<Vector>::kForeign});
    Shape* const s = make_points(allocate(0x50), source, 5, 12, planes, 0.1f);
    const auto& p = *static_cast<PointsShape*>(s);
    EXPECT_EQ(p.count, 5u);
    ASSERT_EQ(p.blocks.count, 2);
    EXPECT_EQ(p.blocks[1].x[0], 2);
    EXPECT_EQ(p.blocks[1].z[3], 2);                        // the last corner fills the block
    EXPECT_EQ(planes_of(s)->count, 1);
    EXPECT_EQ(p.half.x, 1);
    EXPECT_EQ(p.centre.z, 1);
    const auto unpacked = value(zge::PhysicsArray<Vector>{{}, 0, zge::PhysicsArray<Vector>::kForeign});
    points_of(s, unpacked);
    ASSERT_EQ(unpacked->count, 5);
    EXPECT_EQ((*unpacked)[4].y, 2);
    expect_box(s, at(0, 0, 0), 0, {-0.1f, -0.1f, -0.1f, 0}, {2.1f, 2.1f, 2.1f, 0});
    EXPECT_NEAR(fraction(s, {-1, 0.25f, 0.25f, 0}, {1, 0.25f, 0.25f, 0}), 0.5f, 1e-4f);
    destroy(s, false);
    EXPECT_EQ(g_given.size(), 2u);                         // the corners and the planes, not the shape
}

TEST_F(Shapes, WrappersCountUsersAndMoveBounds) {
    Shape* const inner = box(1, 1, 1);
    Shape* const shifted = make_shifted(allocate(0x30), inner, value(Vector{5, 0, 0, 7}));
    Matrix move = at(0, 3, 0);
    Shape* const placed = make_placed(allocate(0x60), inner, value(move));
    Shape* const transform = make_transform(allocate(0x60), inner, value(move));
    EXPECT_EQ(inner->users, 4);
    EXPECT_EQ(static_cast<ShiftedShape*>(shifted)->by.w, 0);
    EXPECT_EQ(static_cast<TransformShape*>(transform)->turn.w, 1);
    expect_box(shifted, at(0, 0, 1), 0, {4, -1, 0, 0}, {6, 1, 2, 0});
    expect_box(placed, at(1, 0, 0), 0, {0, 2, -1, 0}, {2, 4, 1, 0});
    expect_box(transform, at(1, 0, 0), 0, {0, 2, -1, 0}, {2, 4, 1, 0});
    EXPECT_NEAR(fraction(shifted, {0, 0, 0, 0}, {8, 0, 0, 0}), 0.5f, 1e-5f);
    remove_user(shifted);
    remove_user(placed);
    remove_user(transform);
    EXPECT_EQ(inner->users, 1);
    EXPECT_TRUE(given_back(shifted));
    EXPECT_FALSE(given_back(inner));
    remove_user(inner);
    EXPECT_TRUE(given_back(inner));
}

TEST_F(Shapes, ListChildrenAndTrigger) {
    Shape* const a = sphere(1);
    Shape* const b = box(1, 1, 1);
    const auto children = guest::ptr<guest::Ptr<Shape>>(guest::alloc(8));
    children[0] = {guest::to_guest(a)}, children[1] = {guest::to_guest(b)};
    Shape* const list = make_list(allocate(0x1c), children, 2);
    remove_user(a);
    remove_user(b);
    EXPECT_EQ(child_count(list), 2);
    EXPECT_EQ(first_key(list), 0u);
    EXPECT_EQ(next_key(list, 0), 1u);
    EXPECT_EQ(next_key(list, 1), kNoKey);
    EXPECT_EQ(child(list, 1, nullptr), b);
    expect_box(list, at(0, 0, 0), 0, {-1, -1, -1, 0}, {1, 1, 1, 0});
    Shape* const trigger = make_trigger(allocate(0x14), list, 0);
    remove_user(list);
    expect_box(trigger, at(0, 0, 0), 0, {-1, -1, -1, 0}, {1, 1, 1, 0});
    EXPECT_FALSE(cast_ray(trigger, {-5, 0, 0, 0}, {5, 0, 0, 0})); // nothing hits it
    remove_user(trigger);
    EXPECT_TRUE(given_back(trigger));
    EXPECT_TRUE(given_back(list));
    EXPECT_TRUE(given_back(a));
    EXPECT_TRUE(given_back(b));
}

TEST_F(Shapes, MeshTreeAndItsTriangles) {
    // Two triangles of a square in the plane y = 0, one flat one between them, which the original skips.
    const float corners[4][4] = {{0, 0, 0, 0}, {1, 0, 0, 0}, {1, 0, 1, 0}, {0, 0, 1, 0}};
    const uint16_t numbers[9] = {0, 1, 2, 1, 1, 1, 0, 2, 3};
    const addr points = guest::alloc(sizeof corners), indices = guest::alloc(sizeof numbers);
    std::memcpy(guest::ptr(points), corners, sizeof corners);
    std::memcpy(guest::ptr(indices), numbers, sizeof numbers);
    Shape* const mesh = make_mesh(allocate(0x40), 0.05f, 12);
    static_cast<MeshShape*>(mesh)->scale = {2, 2, 2, 1};
    add_part(mesh, value(MeshPart{points, 16, 4, indices, 1, 1, 0, 6, 3, 0, 0, 0, 0, 0}));
    const MeshPart& part = static_cast<MeshShape*>(mesh)->parts[0];
    EXPECT_EQ(part.material_count, 1u);
    EXPECT_EQ(part.materials, 0x9b1710u);
    EXPECT_EQ(child_count(mesh), 2);
    EXPECT_EQ(first_key(mesh), 0u);
    EXPECT_EQ(next_key(mesh, 0), 2u);
    TriangleShape triangle;
    child(mesh, 2, &triangle);
    EXPECT_EQ(triangle.corners[2].z, 2);
    EXPECT_EQ(triangle.radius, 0.05f);
    expect_box(mesh, at(0, 0, 0), 0, {-0.05f, -0.05f, -0.05f, 0}, {2.05f, 0.05f, 2.05f, 0});
    expect_box(&triangle, at(0, 0, 0), 0, {-0.05f, -0.05f, -0.05f, 0}, {2.05f, 0.05f, 2.05f, 0});

    Shape* const tree = make_tree(allocate(0x14), mesh, 0);
    remove_user(mesh);
    const RayHit hit = cast_ray(tree, {0.5f, -1, 1.5f, 0}, {0.5f, 1, 1.5f, 0}).value_or(RayHit{-1, {}, 0});
    EXPECT_NEAR(hit.fraction, 0.5f, 1e-5f);
    EXPECT_EQ(hit.part, 2u);
    EXPECT_TRUE(cast_ray(tree, {0.5f, 1, 1.5f, 0}, {0.5f, -1, 1.5f, 0})); // from either side
    const auto keys = value(zge::PhysicsArray<uint32_t>{{}, 0, zge::PhysicsArray<uint32_t>::kForeign});
    keys_in(tree, value(Box{{1.6f, -1, 0.1f, 0}, {1.9f, 1, 0.3f, 0}}), keys);
    ASSERT_EQ(keys->count, 1);                             // the boxes of both triangles hold it, only one triangle meets it
    EXPECT_EQ((*keys)[0], 0u);
    keys->count = 0;
    keys_in(tree, value(Box{{3, -1, 3, 0}, {4, 1, 4, 0}}), keys);
    EXPECT_EQ(keys->count, 0);
    remove_user(tree);
    EXPECT_TRUE(given_back(mesh));
}

TEST_F(Shapes, TablesForTheGamesClassesKeepTheirOwnFunctions) {
    // The original's class of capsules and the game's mirrored one, made up at their places: they differ in the ray alone.
    for (const uintptr_t page : {0x7f1000, 0x7fe000})       // where the program lies; its place is empty without it
        ASSERT_EQ(mmap(reinterpret_cast<void*>(page), 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0), reinterpret_cast<void*>(page));
    for (uint32_t i = 0; i < 13; ++i) guest::ref<addr>(0x7f1230 + 4 * i) = guest::ref<addr>(0x7fe744 + 4 * i) = 0x6d0000 + 16 * i;
    guest::ref<addr>(0x7fe744 + 4 * 5) = 0x4c1c80;
    const addr ours = table_of(Kind::Capsule), table = derived_table(0x7fe744);
    ASSERT_NE(table, 0u);
    EXPECT_EQ(derived_table(0x7fe744), table);
    for (uint32_t i = 0; i < 13; ++i) EXPECT_EQ(guest::ref<addr>(table + 4 * i), i == 5 ? 0x4c1c80u : guest::ref<addr>(ours + 4 * i)) << i;
    Shape* const s = sphere(1);
    s->table = table;
    EXPECT_EQ(kind_of(s), Kind::Capsule);
    EXPECT_TRUE(mirrored(s));
    EXPECT_EQ(derived_table(0x7f1230), 0u);                // not a class of the game
}

TEST_F(Shapes, MirroredOnesTurnRoundInX) {
    Shape* const s = make_capsule(allocate(0x30), value(Vector{1, 0, 0, 0}), value(Vector{3, 0, 0, 0}), 0.5f);
    s->table = 0x7fe744;                                   // the game's class for a capsule in a mirrored tree: its data is turned already
    EXPECT_EQ(kind_of(s), Kind::Capsule);
    EXPECT_TRUE(mirrored(s));
    EXPECT_NEAR(fraction(s, {0, 0, 0, 0}, {5, 0, 0, 0}), 0.1f, 1e-5f);
    Shape* const inner = box(1, 1, 1);
    Shape* const shifted = make_shifted(allocate(0x30), inner, value(Vector{4, 0, 0, 0}));
    const auto children = guest::ptr<guest::Ptr<Shape>>(guest::alloc(4));
    children[0] = {guest::to_guest(shifted)};
    Shape* const list = make_list(allocate(0x1c), children, 1);
    list->table = 0x800348;                                // a mirrored list keeps what it had and turns it for each question
    EXPECT_EQ(fraction(list, {0, 0, 0, 0}, {8, 0, 0, 0}), -1);
    EXPECT_NEAR(fraction(list, {0, 0, 0, 0}, {-8, 0, 0, 0}), 0.375f, 1e-5f);
}
} // namespace
