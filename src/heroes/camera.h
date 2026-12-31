#pragma once
// The camera of the game. It follows one or two objects, and a stack of behaviours decides from where; the one on top moves it. Things that
// change what a behaviour has found, like shaking, belong to a behaviour.
#include "heroes/hero.h"
#include "zge/paths.h"
#include "zge/containers.h"

namespace xmn::heroes {
struct GameCamera;
struct CameraBehaviour;
struct Caster;

struct CameraModifier;
void add_modifier(CameraBehaviour*, CameraModifier*);
struct CameraModifier {
    uint32_t table;
    void change(GameCamera* c, CameraBehaviour* b, float seconds, Vector* place, Matrix* axes, int16_t* angle) { port::virtual_call<void>(this, 1, c, b, seconds, place, axes, angle); }
    void begin(GameCamera* c, CameraBehaviour* b) { port::virtual_call<void>(this, 2, c, b); }
    void end(GameCamera* c, CameraBehaviour* b) { port::virtual_call<void>(this, 3, c, b); }
    CameraModifier* release(uint32_t how);
};
struct CameraBehaviour {
    uint32_t table;
    Ptr<GameCamera> camera;
    PhysicsArray<Ptr<CameraModifier>> modifiers;   // 8
    uint8_t priority, unknown_15[3];               // the highest one is on top
    void start_as(GameCamera* c, uint8_t priority_) {
        camera = keep(c);
        modifiers = {{}, 0, PhysicsArray<Ptr<CameraModifier>>::kBorrowed};
        priority = priority_;
    }
    void release() { port::virtual_call<void>(this, 0, 1u); }
    void update(float seconds, Vector* place, Matrix* axes, int16_t* angle) { port::virtual_call<void>(this, 1, seconds, place, axes, angle); }
    void begin() { port::virtual_call<void>(this, 2); }
    void end() { port::virtual_call<void>(this, 3); }
    void jump() { port::virtual_call<void>(this, 4); }                    // to where it wants to be
    void remove(CameraModifier*);
};
static_assert(sizeof(CameraBehaviour) == 0x18);

struct CameraTarget {
    Ptr<Entity> entity;
    uint32_t is_hero;                              // bit 0
    uint32_t updated;                              // number of the step
    uint32_t unknown_0c;
    Vector place, on_ground, last_ground;          // 10: on_ground: while he is in the air as high as where he has left it
    float height, unknown_44[3];
    void update(float seconds, const GameCamera*);
    void clear();
};
static_assert(sizeof(CameraTarget) == 0x50);

// An object that is transparent while it is between the camera and whom it follows.
struct FadedObject : zge::HashEntry {
    Ptr<GameCamera> camera;                        // 10
    float time, fade_out, fade_in, delay;          // 14
    port::addr object;                             // 24
    uint8_t alpha, least, unknown_2a[2];
    FadedObject* construct(GameCamera*, port::addr object, float fade_out, float fade_in, float delay, uint8_t least);
};
static_assert(sizeof(FadedObject) == 0x2c);

// What the effect on the screen that blurs what is far away is made with.
struct DepthOfField {
    uint32_t size;                                 // of this
    uint8_t version, strength, unknown_06[2];
    float number_70, number_74;                    // of the level's settings, like the colour
    uint32_t color;
    uint32_t skeleton;                             // of the camera
};
static_assert(sizeof(DepthOfField) == 0x18);

struct GameCamera : Entity {
    enum Flag : uint32_t { Blurs = 1, Fades = 2 };
    uint8_t unknown_10[0x10];
    uint32_t scene_object;                         // 20
    uint8_t unknown_24[4];
    uint32_t flags;                                // 28
    uint8_t unknown_2c[4];
    CameraTarget targets[2];                       // 30
    uint32_t target_count;                         // d0
    Ptr<CameraBehaviour> behaviours[8];            // d4: the last one is on top
    uint8_t behaviour_count;                       // f4
    uint8_t faded_objects[8];                      // f5: a HashTable
    uint8_t unknown_fd[3];
    Ptr<uint32_t> owned_object;
    uint8_t blur_strength, unknown_105[3];
    uint32_t depth_of_field;                       // 108: effect on the screen
    float depth_part, depth_number_70, depth_number_74;   // for it, from the settings of the level
    uint32_t depth_color;
    float since_teleport;                          // 11c: seconds that are left
    uint32_t blur;                                 // effect on the screen
    float farthest;                                // 124: from the first target to the middle of both; 0: does not matter
    Ptr<Caster> caster;                            // 128

    zge::HashTable* faded() { return guest::ptr<zge::HashTable>(guest::to_guest(this) + 0xf5); }
    CameraBehaviour* top() const { return behaviours[behaviour_count - 1].get(); }

    void follow(Entity*, float height), forget(Entity*);
    Entity* target(uint32_t which) const;
    Hero* hero() const;                            // the first target when it is one
    uint8_t follows(const Entity*) const;
    x87 height_of_hero() const;
    void middle(Vector* to, uint8_t on_ground);    // of the targets
    void middle_of_places(Vector* to) { middle(to, 0); }
    void middle_on_ground(Vector* to) { middle(to, 1); }
    x87 distance_for(int16_t angle);               // so that both targets are in the picture

    void begin(CameraBehaviour*), end(CameraBehaviour*);
    void push(CameraBehaviour*), pop(), clear();
    uint32_t remove(CameraBehaviour*);
    void replace(CameraBehaviour*, uint8_t keep_others);
    void clear_if(uint32_t, uint8_t yes);
    CameraBehaviour* below(const CameraBehaviour*) const;

    GameCamera* construct(Entity* follows);
    void destroy_camera();
    GameCamera* release(uint32_t how);
    void enter_level(), leave_level();
    void start(), stop();                          // with the settings of the level
    void describe_depth_of_field(DepthOfField* to);
    void start_depth_of_field();                   // if it does not run
    void show_menu(uint32_t clears);               // of the front end: a level of its own, seen from its middle
    void animate(uint32_t animation, uint32_t, uint32_t, uint32_t, uint32_t); // as any figure
    void jump(), jump_behind_hero();
    void update(float seconds), update_fades(float seconds);
    void let_fade(uint32_t on);
    void start_blur(uint8_t strength), set_blur(uint8_t strength), stop_blur();
    void read_upright(Matrix* to);                 // the axes without looking up or down
    uint32_t receive_message(uint32_t message, port::addr arguments);
};
static_assert(offsetof(GameCamera, target_count) == 0xd0 && offsetof(GameCamera, behaviour_count) == 0xf4 && offsetof(GameCamera, owned_object) == 0x100 && offsetof(GameCamera, caster) == 0x128);

Caster* construct_camera_caster(Caster*, uint32_t margin, uint32_t filter);
void destroy_camera_caster(Caster*);
void set_angle_from_track(uint32_t object, uint32_t, uint32_t channel, uint32_t track, float time); // a script moves the field of view
void set_blur_from_track(uint32_t object, uint32_t, uint32_t channel, uint32_t track, float time);  // or the blur of movement

// Follows a place a little late, from one step to the next.
struct Damper {
    uint8_t runs, unknown_01[0xf];
    Vector place, set_only_20;                      // 10
    float least, rate, set_only_38;                 // 30: not nearer than this
    enum State : uint32_t { None, Teleported, ComesBack };
    uint32_t state;
    float state_left, teleported_time, back_rate, back_time;
    void start();
    void put_at(const Vector* place);
    void follow(float seconds, Vector* place, uint8_t teleported);
};
static_assert(sizeof(Damper) == 0x50);
// Small movements within it leave the camera where it is. No level of the game switches it on.
struct DeadZone {
    float set_only_00, set_only_04;
    uint8_t unknown_08[8];
    Vector place;                                  // 10: what the camera looks at
    Vector last_target, first_target;              // 20: of the hero, on the ground; 30 is only set
    uint8_t runs, follows_height, unknown_42[6], is_off_centre, unknown_49[3]; // 40
    float still_time;                              // 4c: seconds the hero has not moved
    Vector velocity, goal;                         // 50
    static DeadZone* make();                       // nullptr without memory
    DeadZone* construct(float set_only_00_, float set_only_04_);
    void reset();
    uint8_t update(float seconds, GameCamera*);    // 0: the place could not be put on the screen
};
static_assert(sizeof(DeadZone) == 0x70);

// Behind the hero, turned by the player.
struct FollowCamera : CameraBehaviour {
    enum Flag : uint32_t { LooksElsewhere = 1, JumpsAtStart = 4, IsKept = 8, WaitsForLock = 0x10 };
    enum Preset : uint32_t { Height, Distance, Angle, TurnSpeed, SetOnly34 = 8, OtherHeight = 9, OtherDistance = 10 };
    uint32_t flags, from_preset;                   // 18: bits of Preset
    float own_height, own_distance, own_angle, pitch, turn_speed, set_only_34, unknown_38;
    float farther, part_of_other;                  // 3c: metres; how much of the other height and distance of the preset counts
    float set_only_44, unknown_48[2];
    Vector place;                                  // 50
    Matrix axes;
    Vector velocity, middle, wanted_middle;        // a0
    float set_only_d0, radius, tilt, unknown_dc;
    Vector kept_place, unknown_f0;                 // e0
    Matrix kept_axes;                              // 100
    Ptr<DeadZone> dead_zone;                       // 140
    uint32_t unknown_144[3];
    Damper damper;                                 // 150
    uint32_t hero_state, unknown_1a4[3];           // 1a0
    Vector last_middle;                            // 1b0
    Ptr<PhysicsObject> phantom;                    // 1c0
    uint32_t unknown_1c4[3];

    FollowCamera* construct_follow(GameCamera*, uint8_t priority);
    void destroy_follow();
    FollowCamera* release_follow(uint32_t how);
    void update_all(float seconds, Vector* place, Matrix* axes, int16_t* angle);
    void begin_following(), end_following(), jump_behind(), read_view();
    void choose_place(float, Vector*, Matrix*, int16_t*), turn(float, Vector*, Matrix*, int16_t*), move(float, Vector*, Matrix*, int16_t*);
    void avoid_walls(float, Vector*, Matrix*, int16_t*);
    void look(float, Vector*, Matrix*, int16_t*);
    void look_at_middle(float, const Vector* place, Matrix* axes);
    x87 height() const, distance() const, angle() const;
    x87 usual_pitch() const;                       // degrees; down to the middle from there
    uint8_t tilt_by_stick(float seconds), turn_by_stick(float seconds, Vector* place);
    void place_on_sphere(float, Vector* to, uint32_t, const Matrix* axes);
    uint32_t push_out_of_walls(float, Vector* place, Matrix* axes);
protected:
    void update_with(float seconds, Vector* place, Matrix* axes, int16_t* angle, bool looks_for_walls);
    void settle_middle(const Vector& before, float part); // part of the way from there to `middle`
    bool stands_still();
};
static_assert(offsetof(FollowCamera, place) == 0x50 && offsetof(FollowCamera, velocity) == 0xa0 && offsetof(FollowCamera, dead_zone) == 0x140 && offsetof(FollowCamera, damper) == 0x150 && offsetof(FollowCamera, phantom) == 0x1c0 && sizeof(FollowCamera) == 0x1d0);
// The hero and the one whom he has chosen are both in the picture.
struct TargetCamera : FollowCamera {
    uint32_t unknown_1d0[4], set_only_1e0;
    float set_only_1e4;                             // 30
    uint32_t unknown_1e8[6];
    TargetCamera* construct_target(GameCamera*);
    TargetCamera* release_target(uint32_t how);
    void update_target(float seconds, Vector* place, Matrix* axes, int16_t* angle);
    void jump_there();
    void choose_place_for_both(float, Vector*, Matrix*, int16_t*), turn_to_target(float, Vector*, Matrix*, int16_t*), look_at_both(float, Vector*, Matrix*, int16_t*);
};
static_assert(offsetof(TargetCamera, set_only_1e4) == 0x1e4 && sizeof(TargetCamera) == 0x200);
void update_in_steps(CameraBehaviour*, float, Vector*, Matrix*, int16_t*); // its virtual functions 6 to 9

// The cameras of a flight: a place around Iceman and one that it looks at.
struct FlightCamera : CameraBehaviour {
    Ptr<Hero> hero;                                // 18
    uint32_t unknown_1c;
    Vector centre;                                 // 20: Iceman
    Vector look, offset, last_look, last_offset;   // 30: from the centre
    uint32_t jumps;                                // 70
    float time, smoothing;
    Ptr<PhysicsObject> phantom;                    // 7c
    FlightCamera* construct_flight(GameCamera*, Hero*);
    void destroy_flight();
    template <port::addr Table> FlightCamera* release_flight(uint32_t how);
    void update_flight(float seconds, Vector* place, Matrix* axes, int16_t* angle);
    void begin_flight(), jump_there(), read_view(), approach(float seconds), avoid_walls(float seconds);
};
static_assert(offsetof(FlightCamera, phantom) == 0x7c && sizeof(FlightCamera) == 0x80);
struct TurnCamera : FlightCamera {                 // while he turns around: from one place to another
    Vector now, from, to;                          // 80
    TurnCamera* construct_turn(GameCamera*, Hero*);
    void choose(float);
};
FlightCamera* construct_fly_camera(FlightCamera*, GameCamera*, Hero*);
FlightCamera* construct_reverse_camera(FlightCamera*, GameCamera*, Hero*); // looks back
void choose_place_behind(FlightCamera*, float);
void choose_place_ahead(FlightCamera*, float);

// Along a path of the level. Where it is on it follows the hero; it looks at him or along a second path. The points of both paths give the
// field of view, and how much of everything it does and how fast.
struct PathPlace {                                 // between two points of a path
    Ptr<zge::Path> path;
    port::addr point, next;                        // 4: their settings
    port::addr path_settings;                      // c
    uint32_t index;
    float part;                                    // 14
    PathPlace* construct(zge::Path* path_, float at);
};
struct PathCamera : CameraBehaviour {
    enum Flag : uint32_t { IgnoresStick = 1, AtOnce = 2 };
    Ptr<zge::Path> path, look_path;                // 18
    float at;                                      // 20: 0 to 1
    uint32_t unknown_24[3];
    Vector right;                                  // 30: across the path
    float aside, unknown_44[3];                    // 40
    float tilt, turn, set_only_58[2];               // 50: degrees, away from the direction to the second path
    float look_up, look_aside, set_only_68[2];      // 60: degrees; what the player adds with the stick
    float speed, unknown_74[3];                    // 70
    Damper damper;                                 // 80
    Ptr<DeadZone> dead_zone;                       // d0
    uint32_t flags;
    PathCamera* construct_path(GameCamera*, zge::Path* path_, zge::Path* look_path_);
    PathCamera* release_path(uint32_t how);
    void begin_path(), end_path();
    void add_stick(float, Vector*, Matrix* axes, int16_t* angle);
    uint8_t read_wanted_middle(float seconds, GameCamera*, Vector* to);
    void find_on_path(float seconds, float* to, Vector* middle);
    void update_path(float seconds, Vector* place, Matrix* axes, int16_t* angle);
};
static_assert(offsetof(PathCamera, aside) == 0x40 && offsetof(PathCamera, speed) == 0x70 && offsetof(PathCamera, damper) == 0x80 && offsetof(PathCamera, flags) == 0xd4);
uint8_t read_middle(CameraBehaviour*, float, GameCamera*, Vector* to);

// Stays beside the hero where it was when this began. After a teleport it swings behind him.
struct BesideCamera : CameraBehaviour {
    uint32_t unknown_18[2];
    Vector offset, start;                          // 20
    Matrix axes;                                   // 40
    uint16_t angle, unknown_82;
    float fixed_height;                            // 84: instead of his own
    uint32_t flags;                                // bit 0: that counts
    uint32_t unknown_8c[5];
    float waits;                                   // a0: seconds until it swings
    uint32_t has_swung;
    BesideCamera* construct_teleport(GameCamera*, uint8_t priority_);
    BesideCamera* release_beside(uint32_t how);
    void read_start(GameCamera*);
    void stay(float, Vector* place, Matrix* axes, int16_t* angle), swing(float seconds, Vector* place, Matrix* axes, int16_t* angle);
private:
    Vector place_of_hero();
};
static_assert(offsetof(BesideCamera, waits) == 0xa0);

// Over Wolverine's shoulder: held by a spring, and turned around a gimbal by the player.
struct WolverineCamera : CameraBehaviour {
    enum Number : uint32_t { ForwardOffset = 11, UpOffset, Distance, Spring = 21, Damping, SpringEnd, TargetLevel, TargetUp, TargetDown, LeastHeight, MostHeight, HeightShift,
        LookAhead, LookAheadUp, TurnScale, TurnSmoothing, GimbalRadius, GimbalLeast, GimbalMost, GimbalShift, GimbalUp, GimbalForward, GimbalScale, GimbalSmoothing, GimbalFollows, GimbalReturn, Returns };
    enum Flag : uint32_t { Starts = 1, KeepsTilt = 2 };
    Ptr<Hero> hero;                                // 18
    Ptr<PhysicsObject> phantom;
    Vector place, goal, look_at, target, wanted_target; // 20
    Vector set_only_70, direction;                  // 70: direction: from there to the place
    float length, speed;                           // 90: of the spring
    float turning, tilting, tilt, wanted_tilt, unknown_a8[2];
    Vector gimbal, set_only_c0;                     // b0
    uint32_t flags;                                // d0
    WolverineCamera* construct_for(GameCamera*, Hero*);
    x87 number(Number n) { return port::virtual_call<x87>(this, n); }
    x87 smoothing(float part, float seconds);      // the same speed at every frame rate
    void approach(Vector* now, const Vector* to, float speed_, float seconds);
    void find_shoulder(Vector* to);
    void choose_place(float seconds, Vector* place, Matrix*, int16_t*), turn(float seconds, Vector* place, Matrix*, int16_t*);
private:
    void set_gimbal();
    Vector gimbal_in_world();
    x87 follow_part(Number n, float seconds) { return smoothing(float(1.0f - number(n)), seconds); }
};
static_assert(offsetof(WolverineCamera, direction) == 0x80 && offsetof(WolverineCamera, gimbal) == 0xb0 && offsetof(WolverineCamera, flags) == 0xd0);

struct ShakeCamera : CameraModifier {
    struct Axis { float frequency, amplitude, value, phase; };
    Axis axes[3];                                  // 4
    float look_distance, left, time;               // 34: left: seconds
    ShakeCamera* construct(float seconds, float frequency_x, float frequency_y, float frequency_z, float x, float y, float z, float look_distance_);
    void swing(uint32_t axis);
    void shake(GameCamera*, CameraBehaviour*, float seconds, Vector* place, Matrix* axes_, int16_t*);
};
static_assert(sizeof(ShakeCamera) == 0x40);

// Goes to a place beside the hero, evenly.
struct SlidingCamera : CameraBehaviour {
    uint32_t unknown_18[2];
    Vector offset, last;                           // 20
    SlidingCamera* construct(GameCamera*, const Vector* offset_);
    SlidingCamera* release_sliding(uint32_t how);
    void begin_sliding();
    void slide(float seconds, Vector* place, Matrix* axes, int16_t*);
};

// What the player has chosen for the pictures; the original has no such choice.
struct CameraOptions { float shake = 1; };         // part of the shaking
CameraOptions& camera_options();
void reset_view_camera();                            // takes its first behaviour away; its pose no longer moves it
} // namespace xmn::heroes
