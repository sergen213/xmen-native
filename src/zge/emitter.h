#pragma once
// Particles (zglEmitter): a kind says what comes out, and owns the particles; an emitter is one place where they come out.
#include "zge/entity.h"
#include "zge/geometry.h"

namespace xmn::zge {
struct EmitterSettings {                                 // as in the file (ZPED)
    uint32_t unknown_00;
    uint32_t flags;                                      // 1: shown, 2, 8, 0x10, 0x20, 0x40, 0x80, 0x100
    uint32_t name;
    uint32_t unknown_0c[2];
    uint32_t geometry, emitter;                          // names of what comes out, for the types that need one
    uint32_t unknown_1c[15];
    uint32_t start_kind;                                 // +58: 0 to 3
    uint32_t unknown_5c[8];
    float births;                                        // in a second
    float births_vary;                                   // +80
    uint32_t most;
    float speed;
    uint32_t unknown_8c;
    float slows;                                         // the speed, in a second; negative: down
    float life;                                          // +94, in seconds; 0: they begin again and again
    float life_varies;
    float size_from, size_to;                            // over the life of a particle
    uint32_t unknown_a4[3];
    uint32_t unknown_b0, unknown_b4;
    float fade_in, fade_out;                             // seconds at the beginning and before the end of a life
    uint32_t type;                                       // name of the type
    uint32_t unknown_c4[3];
    float angle;                                         // +d0
    uint32_t unknown_d4;
    float turn_slows;                                    // the same for the angle
    uint16_t turn, unknown_de;                           // a particle begins turned by it; a full turn is 65536
    float turn_spread;                                   // in full turns
    uint32_t axis;                                       // file: 0 any, 2 from the direction; then 3, 4 or 5
    float direction[3];
    uint32_t unknown_f4[2];
    float inherited;                                    // part of the way of the emitter
    uint32_t unknown_100, force_count, forces[8];
    uint8_t colours[8][4];                               // +128: over the life of a particle, at equal distances; red, green, blue, alpha
    uint32_t colour_count;                               // 0: white
    float time;                                          // +14c: how long an emitter lives, 0: until it is released
    uint32_t unknown_150[4];
    float sizes[8];                                      // +160: factors, one for each colour
    uint32_t unknown_180[3];
};
static_assert(sizeof(EmitterSettings) == 0x18c && offsetof(EmitterSettings, colours) == 0x128 && offsetof(EmitterSettings, sizes) == 0x160);
struct EmitterReading {                                  // what the chunks of a kind or an emitter bring
    uint32_t type;
    AnyPtr material;
    Ptr<Buffer> values;
    EmitterSettings settings;
    uint32_t unknown_198, name, kind, model, model_part;
    float place[3];
    Quaternion turn;
    uint32_t unknown_1c8[8];
};
static_assert(sizeof(EmitterReading) == 0x1e8);
enum ParticleType : uint32_t { Billboard, Poly, Spark, OfGeometry, Lying, OfEmitters = 6, FixedBillboard = 7, FixedGeometry = 8 }; // EmitterKind::type()
struct ParticleColours {                                 // over the life of a particle, at equal distances
    static constexpr uint32_t kMost = 8;
    Vector colours[kMost];                               // 0 to 255
    float sizes[kMost];                                  // factors
    uint32_t count;
    float steps;                                         // count - 1
};
static_assert(sizeof(ParticleColours) == 0xa8);
struct ParticleCall { uint32_t phase; Callback<void(struct EmitterKind*, void* context)> run; AnyPtr context; };
struct EmitterKind {
    enum Flag : uint32_t { WarmsUp = 0x100, Visible = 0x200, Fresh = 0x400, EndsWhenEmpty = 0x1000, HasStart = 0x4000, RunsUnseen = 0x8000, BeginsAgain = 0x10000, MemoryIsOld = 0x20000 };
    uint32_t flags;                                      // bits 0 to 7: users; 18 to 21: type
    uint32_t unknown_04[3];
    float force[4];                                      // +10
    float size_from, size_to;                            // over the life of a particle
    uint32_t elements, unknown_2c;        // elements: how many are out, at most element_words
    float clock;                                        // seconds, starts again after a day
    float clock_before;                                  // at the step before
    float lifetime;                                     // of a particle
    float fade_in, fade_out, per_life;                   // fade_in: until then, fade_out: from then on, seconds. per_life: 1 / lifetime
    float unknown_48, minus_per_life;                    // the first: 1
    uint32_t unknown_50[4];
    addr named_force;                                    // +60
    uint32_t unknown_64[3];
    struct { Vector plane, numbers; } planes[6];         // +70
    uint32_t plane_count;
    uint32_t unknown_134[8];
    addr first, room_end, next, oldest;                 // +154: in the memory of the particles
    uint32_t particle_bytes, particle_count, alive;
    addr particles;                                      // +170
    uint32_t room, unknown_178, element_words;
    float birth_rest, birth_factor, speed;              // birth_rest: the part of a particle that was left over
    addr start, start_context, end_particle, update, draw; // functions
    Ptr<Buffer> values;                                  // +1a0
    Ptr<Geometry> geometry;
    Ptr<Emitter> what;                                   // type 6: emitters come out
    uint32_t last_frame;
    Ptr<Emitter> emitter;
    AnyPtr material;                                     // +1b4
    EmitterSettings settings;
    uint32_t unknown_344[3];
    ParticleColours colours;                             // +350
    uint32_t unknown_3f8[2];
    addr corners;                                        // +400: of the pictures, for the vertex shader
    addr other_corners;                                  // made with the first list, never written
    uint32_t corner_count;
    Ptr<PointerArray> calls;                             // +40c

    int8_t& users() { return *reinterpret_cast<int8_t*>(&flags); }
    int32_t type() const { return int32_t(flags << 10) >> 28; }
};
static_assert(sizeof(EmitterKind) == 0x410 && offsetof(EmitterKind, plane_count) == 0x130 && offsetof(EmitterKind, first) == 0x154 && offsetof(EmitterKind, values) == 0x1a0 && offsetof(EmitterKind, settings) == 0x1b8);
static_assert(offsetof(EmitterKind, colours) == 0x350 && offsetof(EmitterKind, corners) == 0x400 && offsetof(EmitterKind, fade_in) == 0x3c);

void set_kind_number(EmitterKind*, uint32_t which, uint32_t value); // one of its settings, by number
void show_kind(EmitterKind*, uint32_t visible);
int start_emitters();                                    // always 1, like the next two
int end_emitters();
int clear_emitters();                                    // at the end of a level
int update_emitters(void*);
int draw_emitters(void*);

EmitterKind* create_kind(EmitterReading*);               // 0 if what should come out does not exist
EmitterKind* copy_kind(const EmitterKind*);
uint32_t release_kind(EmitterKind*);                     // 0: it is part of the program
void delete_kind(EmitterKind*);
EmitterKind* find_kind(uint32_t name);
Emitter* create_emitter(EmitterKind*, void* material);
Emitter* copy_emitter(const Emitter*, uint32_t own_kind);
int release_emitter(Emitter*);                           // always 1
Emitter* find_emitter(uint32_t name);
void move_emitter(Emitter*, const Matrix*);
// The life of an emitter of a kind with a time begins again; wake != 0: and its kind is seen and started again.
void restart_emitter_time(Emitter*, uint32_t wake);
void take_kind_time(Emitter*);                           // the same without asking whether the kind has a time
int give_back_force(void* force);                        // the destructor of the pool of forces; 1
int read_emitter_group(ChunkReader*);                    // the chunk ZPEC: the chunks inside. 1 if all of them were read
// fractions: the channels from 0 to 1 instead of 0 to 255, and eight entries whose alpha says how strong the picture is (for the shaders)
void set_colours(ParticleColours*, uint32_t count, const uint8_t (*colours)[4], const float* sizes, uint32_t fractions); // count 0: white
void set_up_fading(EmitterKind*);                        // what follows from the settings for the life of a particle
void drop_spark_picture(Emitter*, const EmitterKind*);   // sparks have none
void rebase_birth_times(EmitterKind*);                   // after the clock of the kind began again
void build_corners_of_seen_kinds();                      // of the billboards seen lately, every few in turn

struct DepthTable;
void reset_depth_sort();                                 // the table of those that are drawn from behind
DepthTable* create_depth_table(uint32_t count, float);
void put_by_depth(DepthTable*, Emitter*);
void visit_by_depth(const DepthTable*, Callback<void(addr)>);

ParticleCall* add_call(EmitterKind*, uint32_t phase, addr run, void* context);
void run_calls(EmitterKind*, uint32_t phase);
void make_room(EmitterKind*);                            // for its particles
void set_programs(EmitterKind*);                         // the functions of its type
uint32_t material_moves(const EmitterKind*);
void* take_particles(uint32_t bytes);
void release_particles(void*, uint32_t bytes);
void release_spare_particles();
} // namespace xmn::zge
