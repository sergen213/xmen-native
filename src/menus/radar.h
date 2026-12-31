#pragma once
// The radar: a disk with the hero in its middle, and marks for what is around him.
#include "menus/options.h"
#include "zge/math.h"

namespace xmn::menus {
using zge::Matrix, zge::Vector;

struct RadarMark {                                          // "CimRadarBlip": everything that can be seen on the radar has one
    addr table;
    uint8_t is_shown, unknown_05[3];
    void get_place(Vector* to) { port::virtual_call<void>(this, 0, to); }
    bool is_on_radar() { return port::virtual_call<bool>(this, 1); }
    uint32_t kind() { return port::virtual_call<uint32_t>(this, 2); }
    uint32_t angle() { return port::virtual_call<uint32_t>(this, 3); }
};
struct FixedMark : RadarMark {                              // "CimStandAloneRadarBlip"
    uint32_t own_kind, unknown_0c;
    float place[3];
    uint32_t unknown_1c;
    int16_t own_angle, unknown_22;
    float threat;
    uint32_t unknown_28[2];
    static FixedMark* destroy(FixedMark*, uint32_t with_memory);
    void read_place(float* to);
    uint16_t read_angle() { return uint16_t(own_angle); }
    x87 read_threat() { return threat; }
};
static_assert(sizeof(FixedMark) == 0x30 && offsetof(FixedMark, place) == 0x10 && offsetof(FixedMark, threat) == 0x24);
struct MarksOfKind : ArrayMap<RadarMark, 128> { static MarksOfKind* construct(MarksOfKind*); };
static_assert(sizeof(MarksOfKind) == 0x208);
constexpr uint32_t kMarkKinds = 6;

struct ScreenElement {                                      // "CxmenUIElement"
    enum SlotOfTable : uint32_t { Destroy, Start, Update, Draw };
    addr table;
    uint8_t is_started, unknown_05[3];
    static ScreenElement* destroy(ScreenElement*, uint32_t with_memory);
    void start() { is_started = 1; }
};
using ScreenElements = ArrayMap<ScreenElement, 8>;
void start_screen_elements();                               // with a level
void end_screen_elements();
int draw_screen_elements();                                 // in every frame; always 1

struct Place { float x, y; };                               // on the screen: parts of its width and height
struct Radar : ScreenElement {                              // "CxmenRadar"
    uint32_t zoom;
    uint32_t unknown_00c[5];
    Matrix to_screen;                                       // 20
    Vector middle;                                          // 60: place of the hero
    int16_t angle, unknown_72;                              // 70: of the camera
    uint32_t unknown_74[7];
    Place centre;                                           // 90: on the screen
    float centre_z, unknown_9c;
    float radius;                                           // on the screen
    float range, second_range;                              // in the world
    float ignored_radius, limit;                            // ac: limit: where marks stop at the edge
    uint32_t unknown_0b4[3];
    float never_negative;                                   // nothing here reads it but the drawing of a mark, which lifts it to 0
    Ptr<FixedMark> mark;

    static Radar* construct(Radar*);
    static void destruct(Radar*);
    static Radar* destroy(Radar*, uint32_t with_memory);
    void clear();
    void start();
    void update();
    void draw();
    Place* get_centre(Place* to);
    Place* get_size(Place* to);
    void read_tuning();
    void look(const Vector* middle, uint32_t angle, const Matrix* unused);
    void draw_mark(const Vector* place, uint32_t angle, uint32_t kind, float threat);
    void draw_mark_of(RadarMark*, uint32_t hidden);
    void draw_marks(MarksOfKind*, uint32_t hidden);
    void draw_disk();                                       // compass and map
    void draw_glass();                                      // above and below the marks
    void draw_ground();
};
static_assert(sizeof(Radar) == 0xc8 && offsetof(Radar, to_screen) == 0x20 && offsetof(Radar, centre) == 0x90 && offsetof(Radar, radius) == 0xa0 && offsetof(Radar, limit) == 0xb0 && offsetof(Radar, mark) == 0xc4);

void sort_marks(MarksOfKind* by_kind);
void set_radar_range(float first, float second);
void make_radar_matrix(const Vector* middle, const Vector* centre, Matrix* to, uint32_t angle, float scale);
bool keep_in_circle(const Vector* middle, Vector* place, float radius); // true when it was moved to the edge
void rotate_on_screen(Place*, int16_t angle);
void area_on_screen(float* to, float x, float y, float width, float height, float from, float until); // left, top, width, height in pixels
// A picture around a place, turned. from and until: the part of its width that is drawn; the original takes `until` for its height as well.
void draw_picture(float x, float y, float width, float height, addr material, Colour, uint32_t angle, float from, float until, uint32_t in_front);
void draw_picture_far(float x, float y, float width, float height, addr material, Colour, uint32_t angle, float from, float until);
void draw_flashing_picture(float per_second, float x, float y, float width, float height, addr material, Colour, uint32_t angle, float from, float until);

addr load_picture(const char* path);                        // a material. 0 if it does not work
void load_radar_pictures();
void release_radar_pictures();

struct ScoreMeter {                                         // fills with points; each level needs more of them
    static constexpr uint8_t kLargestFactor = 8;
    uint32_t level, points;
    float time, time_of_factor;                             // seconds until the factor falls
    uint32_t last_gain;
    uint8_t factor, unknown_15[3];
    uint32_t needed[3];
    Ptr<Slot> visible;

    void start();
    void end();
    void set_needed(const uint32_t*);
    void add(uint32_t points);
    // For a move with a name ("Gasher", "Skewer"): without factor and level. Only the points are read.
    void add_for_move(const char* move, uint32_t points, uint32_t, uint32_t, uint32_t time, uint32_t);
    void raise_factor();
    void lower_factor();
    void update(float seconds);
};
static_assert(sizeof(ScoreMeter) == 0x28);
} // namespace xmn::menus
