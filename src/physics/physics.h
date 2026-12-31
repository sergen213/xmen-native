#pragma once
// The physics of the game: bodies, shapes, rays, casts and movement. The rest of the program knows only this header; behind it is Jolt Physics.
// Lengths are metres, times seconds, angles radians, axes right-handed. No axis is up here: in the game y points down (docs/formats.md).
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace xmn::physics {
struct Vec3 { float x = 0, y = 0, z = 0; };
struct Quat { float x = 0, y = 0, z = 0, w = 1; };
struct Place { Vec3 position; Quat turn; };

// Which things touch. Between groups, and without one (0), a table for 32 layers decides. Inside a group, for example the parts of one
// character, two things touch unless one of them avoids the part number of the other; so without numbers they never do.
// all: a question for everything, so that only its Accept decides.
struct Filter { uint8_t layer = 0; uint16_t group = 0; uint8_t part = 0, avoids = 0; bool all = false; };
// The rule itself; row n of the table has a bit for every layer that layer n touches. `all` plays no part.
inline bool touches(const std::array<uint32_t, 32>& table, const Filter& a, const Filter& b) {
    if (a.group && a.group == b.group) return a.part != b.avoids && b.part != a.avoids;
    return table[a.layer & 31] >> (b.layer & 31) & 1;
}

class Shape;                                               // shared and unchangeable
using ShapeRef = std::shared_ptr<const Shape>;
ShapeRef sphere(float radius);
ShapeRef capsule(Vec3 from, Vec3 to, float radius);
ShapeRef cylinder(Vec3 from, Vec3 to, float radius);
ShapeRef box(Vec3 half_size);
ShapeRef convex(std::span<const Vec3> points);             // null when the points span no volume
struct Triangle { uint32_t a, b, c, part; };               // part comes back in hits, for example the material
ShapeRef mesh(std::span<const Vec3> points, std::span<const Triangle> triangles); // for bodies that do not fall. Null without triangles
ShapeRef placed(ShapeRef, Place);
ShapeRef together(std::span<const ShapeRef>);              // the place in this list, missing shapes counted, comes back in hits
ShapeRef grown(ShapeRef, float by);                       // spheres, capsules and boxes, also placed ones; others stay as they are

// ---- one shape alone (src/bodies) -----------------------------------------------------------------------------------------------------------
struct ShapeHit { float fraction = 1; Vec3 normal; uint32_t part = 0xffffffff; }; // part as in Hit
// The first surface that the way meets, in the shape's own space. A way that begins inside a closed shape does not hit it, as in the original;
// triangles are hit from both sides.
std::optional<ShapeHit> cast_ray(const ShapeRef&, Vec3 from, Vec3 to);

enum class Motion : uint8_t { Fixed, Moved, Free };        // Moved: goes where the game puts it and pushes others; Free: falls
using BodyId = uint32_t;
constexpr BodyId kNoBody = 0xffffffff;
// Mass that does not follow from the shape. inertia: around the axes of the body through its centre.
struct Weight { float mass = 1; Vec3 inertia{1, 1, 1}, centre; float most_speed = 500, most_spin = 50; };
constexpr uint32_t kNoPart = 0xffffffff;
struct BodySettings {
    ShapeRef shape = {};
    Place place = {};
    Motion motion = Motion::Fixed;
    Filter filter = {};
    float mass = 1, friction = 0.5f, bounce = 0, linear_damping = 0, angular_damping = 0.05f, gravity = 1; // gravity: a factor
    float skin = 0;                                        // this much thicker for shapes, near() and other bodies, at most 0.06; rays do not see it
    std::optional<Weight> weight = {};                     // else mass, spread evenly over the shape
    bool ghost = false;                                    // rays and shapes hit it, other bodies pass through
    bool area = false;                                     // notices what is inside, but stops nothing
    uint64_t owner = 0;                                    // for the game
    uint64_t order = 0;                                    // place among the bodies for the order of touches; 0: of adding. Give it to all or none
};

// Two bodies held together at one point. Each end is seen from its body: the point, an axis, and a side at right angles to the axis.
struct JointEnd { BodyId body = kNoBody; Vec3 at = {}, axis = {1, 0, 0}, side = {0, 1, 0}; };
struct Range { float from = -3.1415926f, to = 3.1415926f; };
struct Joint {
    JointEnd first = {}, second = {};
    bool hinge = false;                                    // turns round the axis and in no other way; else cone and tilt hold it
    Range turn = {};                                       // of the second round the axis against the first; 0 where the sides agree
    float cone = 3.1415926f;                               // most angle between the two axes
    Range tilt = {-1.5707963f, 1.5707963f};                // of the axis of the second towards the side of the first
    float friction = 0;                                    // torque that a movement of the joint has to overcome
};
using JointId = uint32_t;
constexpr JointId kNoJoint = 0;

struct Hit {
    BodyId body = kNoBody;
    float fraction = 1;                                    // of the way
    Vec3 place, normal;                                    // of the surface that was hit
    uint32_t part = kNoPart;                               // of the triangle, else the place in the innermost together(); kNoPart when it is neither
    Vec3 own = {};                                         // casts only: the place on the shape that asks. Differs from `place` when the two overlap at the start
};
// The nearest points of two surfaces. The normal points from the other body to the shape that asks; distance is negative inside of it.
struct Near { BodyId body = kNoBody; Vec3 place, normal; float distance = 0; uint32_t part = kNoPart; };
struct Contact { BodyId first, second; Vec3 place, normal; float speed = 0; bool begins = false; }; // normal: from the first to the second
// ---- slice 3: what the game's bodies need -------------------------------------------------------------------------------------------------
struct Bounds { Vec3 least, most; };
// Two parts of two bodies that touch. first came into the world before second; normal goes from the first to the second.
// The surfaces meet in up to four points, the deepest first: `points` of them now and `before` of them a step ago (0 when the touch begins, and
// `points` is 0 when it ends). speed: towards each other at the point, without what gravity added in this step.
struct Touch {
    BodyId first, second;
    uint32_t first_part = kNoPart, second_part = kNoPart;
    Vec3 place, normal;                                    // of the first point
    float speed = 0;                                       // of the first point
    uint8_t points = 1, before = 0;
    std::array<Vec3, 4> places = {};
    std::array<float, 4> speeds = {};
};
enum class TouchPhase : uint8_t { Begins, Lasts, Ends };
// ---- end of slice 3 -----------------------------------------------------------------------------------------------------------------------

// One thread at a time. Areas are not hit by rays, casts and overlaps. A shape that touches a surface at the start of its way hits it only when
// it goes more than `deeper` metres against it: away from it and along it the way is free.
class World {
public:
    // look_ahead: bodies closer than this at the start of a step are held apart, or bounce, in it. Others move on freely, however fast they are.
    // as_original: falling bodies go to sleep by the rule of the original (0x709910, 0x709a10) instead of Jolt's: every 0.1 s it looks whether a body is still within 1 cm and 5 mm of turn (at its rim) of where it was when it last was not, and every 1 s
    // with 10 cm and 20 cm; a group of touching or joined bodies sleeps when all of it passed five looks of one kind.
    struct Settings { Vec3 gravity{0, -9.8f, 0}; uint32_t most_bodies = 8192; float look_ahead = 0.02f; bool as_original = false; };
    explicit World(const Settings&);
    ~World();
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    void set_touching(uint8_t layer, uint8_t other, bool touch); // all pairs touch at the start
    BodyId add(const BodySettings&);                       // kNoBody: the world is full, no shape, or a mesh that shall fall
    void remove(BodyId);
    uint64_t owner(BodyId) const;

    Place place(BodyId) const;
    void set_place(BodyId, Place);                         // at once, without a way in between
    void move_to(BodyId, Place, float seconds);            // Moved bodies: arrives after the time, and pushes on its way
    Vec3 velocity(BodyId) const;
    Vec3 angular_velocity(BodyId) const;
    void set_velocity(BodyId, Vec3 linear, Vec3 angular);
    void push(BodyId, Vec3 impulse, Vec3 at);              // both in the world
    JointId join(const Joint&);                            // kNoJoint: a body is missing. The joint goes with either of its bodies
    void part(JointId);                                    // also of one that has gone already
    void set_motion(BodyId, Motion);
    void set_filter(BodyId, Filter);
    void wake(BodyId);
    void tidy();                                           // after many changes without a step: makes the queries fast again

    bool step(float seconds);                              // false: a limit was reached and some contacts were left out
    void on_contact(std::function<void(const Contact&)>);  // called after a step, in a fixed order

    // ---- slice 3: what the game's bodies need ----
    bool sleeping(BodyId) const;                           // a falling body that lies still and is not worked out any more; else false
    void put_to_sleep(BodyId);                             // it stays until it is woken, pushed or touched
    Bounds bounds(BodyId) const;                           // of the shape where it is now
    Vec3 centre_of_mass(BodyId) const;                     // in the world
    float mass(BodyId) const;                              // 0: fixed or led
    // Told after a step, in the order in which the bodies came into the world, then by part: a touch begins once, lasts in every step after it and
    // ends once. Sleep ends nothing; removing a body ends its touches at once, inside remove().
    void on_touch(std::function<void(TouchPhase, const Touch&)>);
    // Asked inside the step, on the thread of the step, before a new touch: false lets the two pass through each other in this step; then it is
    // asked again in the next one, and nothing else is told. It must not change the world.
    void on_ask(std::function<bool(const Touch&)>);
    // ---- end of slice 3 ----

    using Accept = std::function<bool(BodyId)>;            // empty: all. Asked in addition to the filter
    std::optional<Hit> cast_ray(Vec3 from, Vec3 to, Filter = {}, const Accept& = {}) const;
    std::vector<Hit> cast_ray_all(Vec3 from, Vec3 to, Filter = {}, const Accept& = {}) const;        // one for each body, nearest first
    std::vector<Hit> cast_ray_surfaces(Vec3 from, Vec3 to, Filter = {}, const Accept& = {}) const;   // the same with every triangle and part
    std::optional<Hit> cast_shape(const ShapeRef&, Place from, Vec3 to, Filter = {}, const Accept& = {}, float deeper = 0) const;
    std::vector<Hit> cast_shape_surfaces(const ShapeRef&, Place from, Vec3 to, Filter = {}, const Accept& = {}, float deeper = 0) const; // every triangle and part, nearest first
    std::vector<Near> near(const ShapeRef&, Place, float within, Filter = {}, const Accept& = {}) const; // one for each triangle and part, nearest first
    std::vector<BodyId> overlaps(const ShapeRef&, Place, Filter = {}, const Accept& = {}) const;     // sorted

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace xmn::physics
