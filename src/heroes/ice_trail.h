#pragma once
// Iceman's way of ice while he flies: 94 pieces in a ring that grow behind him, vanish or break, and the sled under his feet, a body with
// bones that follows the last places of his flight.
#include "heroes/effects.h"
#include "heroes/objects.h"

namespace xmn::heroes {
struct Iceman;
struct IceTrail;
struct IceAnchor {                                 // the end of a trail in the air
    uint8_t shown, unknown_01[3];
    uint32_t state;
    float opacity, opacity_before, left, seconds;  // 08
    uint32_t node;
};
struct IcePiece {
    enum State : uint32_t { Rests, Appears, Vanishes, Falls };
    struct Breaks { Ptr<IceTrail> trail; uint32_t index; };
    uint8_t shown, lives, solid, has_anchor;
    uint8_t is_low, is_gap, unknown_06[2];         // low ones are for level flight; a gap has no piece
    uint32_t index;                                // 08
    State state;
    float seconds, time;
    Ptr<IceAnchor> anchor;                         // 18
    float age;
    uint32_t on_break;
    Ptr<IceTrail> own_trail;
    float opacity;                                 // 28: 0 to 255
    uint32_t unknown_2c;
    float scale[3], unknown_3c, scale_now[3], unknown_4c;
    Ptr<IceTrail> trail;                           // 50
    Ptr<IceBoulder> body;
    uint8_t unknown_58[8];
    void create(uint32_t geometry, uint32_t index_, IceTrail* trail_);
    void appear(Matrix* at, float);
    void vanish(float);
    void fall();
    bool release(bool also_newest);
    bool apply_opacity();                          // false when nothing is left to be seen
    bool update(float seconds_);                   // false when it is gone
    void ask_body(uint32_t request);
    void fade_anchor();
};
static_assert(sizeof(IcePiece) == 0x60 && offsetof(IcePiece, anchor) == 0x18 && offsetof(IcePiece, opacity) == 0x28 && offsetof(IcePiece, trail) == 0x50);
struct TrailPlace { Matrix frame; float way; uint8_t unknown_44[0x1c]; }; // way: from the place before
struct IceSled {
    uint32_t model;
    Ptr<uint32_t> bones;                           // names
    int32_t last_place;                            // under the second bone from the end; -1: none yet
    uint32_t bone_count;
    float set_only_10;
    uint32_t set_only_14, set_only_18, follows_now, waits; // 20
    float wait;
    uint32_t node, melts;                          // 28
    int32_t opacity;
    float spacing;                                 // 34: of the bones along the way
    void create();
    void forget();
    bool appear();
    bool hide(uint32_t hidden);
    uint32_t follow(TrailPlace* places, uint32_t first, uint32_t next, uint32_t count, float seconds);
};
static_assert(sizeof(IceSled) == 0x38);
struct IceTrail {
    static constexpr uint32_t kPieces = 94, kAnchors = 32, kPlaces = 42;
    Ptr<uint8_t> cold_target;                      // a picture
    uint32_t just_began;
    uint8_t is_first, on, wants_anchor, unknown_0b;
    uint32_t next_piece, next_anchor, oldest, last_gone; // 0c
    uint32_t place_count, next_place, first_place; // 1c: a ring
    Ptr<IcePiece> pieces;                          // 28
    Ptr<IcePiece> newest;
    Ptr<IceAnchor> anchors;
    Ptr<TrailPlace> places;
    uint8_t unknown_38[8];
    Matrix last;                                   // 40: of the newest piece
    Matrix end;                                    // 80: where he flies
    Ptr<uint8_t> cold, joint;                      // c0: pictures
    uint32_t set_only_c8, end_node;
    Ptr<IceSled> sled;
    float lead;                                    // d4: the trail grows so far ahead of him
    uint32_t set_only_d8;
    Ptr<Iceman> iceman;
    IceTrail* create(Iceman*);
    bool load();
    bool clear();
    void destroy();
    void begin(Hero*);
    void pause();
    void show(uint32_t on_);
    bool update(float seconds);                    // whether a piece has fallen
    void move(const Matrix* to, float);
    void add(Matrix* at);
    void drop_oldest();
    bool is_held(uint32_t index, bool backwards) const;
    bool drop_loose(uint32_t index);
    void drop_all_pieces();                        // as when he comes back to life
private:
    IcePiece* next_that_fits(float tilt, bool hides);
    void put_piece(IcePiece*, Matrix* at, const Matrix* flight);
};
static_assert(offsetof(IceTrail, pieces) == 0x28 && offsetof(IceTrail, last) == 0x40 && offsetof(IceTrail, cold) == 0xc0 && offsetof(IceTrail, sled) == 0xd0 && sizeof(IceTrail) == 0xe0);
void break_piece(IcePiece*);
void drop_broken(const IcePiece::Breaks*);
void tilt_of(Matrix*, float* degrees);
void put_anchor(IceAnchor*, const Vector* place, float seconds); // it appears there
void update_anchor(IceAnchor*, float seconds);                   // grows, or shrinks away
} // namespace xmn::heroes
