#pragma once
// The capsule of a character: it slides along everything that is in its way, takes part in the movement of what it stands on, and pushes
// what is light enough. Known from Havok as the character proxy; its rules decide how the game feels, so they are here and not in the physics.
#include "movement/solver.h"

namespace xmn::movement {
struct ProxyInfo {
    Vector place, speed;
    float friction, friction_at_rest, near_distance; // 20
    uint32_t unknown_2c;
    Vector up;                                     // 30
    float extra_up, extra_down;                    // 40: friction
    Ptr<Phantom> phantom;
    float keep_distance;                           // 4c
    float angle_weight;
    int32_t more_surfaces;                         // 54: room for those of the listeners
    float most_speed, strength, mass, steepest;    // 58: steepest: angle
    float leaves_at;                               // 68
};
static_assert(offsetof(ProxyInfo, steepest) == 0x64);
// What a proxy starts with: the constructor of Havok's settings, compiled into the game.
void set_defaults(ProxyInfo*);
struct Step { float start, end, seconds, per_second; };
struct PushedBody {
    Vector place, normal;
    float impulse, seconds, speed, inverse_mass;   // 20
    Ptr<Body> body;                                // 30
    uint32_t unused[3];
};
struct Push { Vector impulse, place; };
struct Support {
    enum Kind : uint32_t { None, Slides, Stands };
    Kind kind;
    uint32_t unknown_04[3];
    Vector normal, speed;                          // 10: of what he stands on, the mean
};
struct Proxy : Counted {
    uint32_t body_listener, phantom_listener;      // 08: places with a table each; they hear when something is taken away
    Vector speed;                                  // 10
    Vector last_way;                               // 20: of the last step
    Ptr<Phantom> phantom;                          // 30
    float friction, friction_at_rest;
    uint32_t unknown_3c;
    Vector up;                                     // 40
    float extra_up, extra_down;                    // 50
    float keep_distance, near_distance;            // 58: from surfaces; and more, within which he touches them
    float angle_weight;                            // 60: how much an angle counts when two contacts are compared
    int32_t more_surfaces;
    float most_speed, strength, mass;              // 68: strength: the most force
    Array<Contact> planes;                         // 74: what he touches
    struct Listener;
    Array<Ptr<Listener>> listeners;                // 80
    Array<Ptr<Body>> bodies;                       // 8c: whose end he hears of
    Array<Ptr<Phantom>> phantoms;                  // 98
    float steepest;                                // a4: cosine
    float leaves_at;                               // a8: speed for each unit that he is too deep in something

    Proxy* construct(const ProxyInfo*);
    void destruct();
    void set(const ProxyInfo*);
    void get(ProxyInfo* to) const;                 // what `set` needs to make him the same again
    const Vector* place() const { return &world::place(phantom.get()); }
    void set_place(const Vector* v) { world::set_place(phantom.get(), v, near_distance + keep_distance); }
    const Vector* get_speed() const { return &speed; }
    void set_speed(const Vector* v) { speed = *v; }
    void add_listener(Listener*), remove_listener(Listener*);

    // Moves him for the time of a step.
    void slide(const Step*, const Vector* gravity, Contacts* at_start, Contacts* on_way);
    void find_touched(Contacts*);                  // where he stands
    void find_support(const Vector* way, Support* to), find_support_with(const Vector* way, Support* to, Contacts*);
    void update_planes(Contacts* at_start, Contacts* on_way); // virtual, 2
    void make_surface(const Contact*, Surface* to, float seconds); // virtual, 3
    static void forget_body(uint32_t* listener, Body*), forget_phantom(uint32_t* listener, Phantom*);
    // Compares contacts and finds the plane that a contact continues; -1: none.
    x87 difference(const Contact*, const Contact*) const;
    int32_t find_plane(const Contact*) const;
    void move_planes(Contact* first, int32_t count, const Vector* way) const; // of a cast: distances from where it started
    x87 stop_early(const SolverOutput*, const Contacts*, const Vector* to, Vector* from) const;
    void push_bodies(const Step*, const Vector* gravity);
    static bool add_wall(int32_t of, const Vector* up, float steepest, Array<Surface>*); // what is too steep also stops him sideways
private:
    void stop_listening();
    void call_changes(uint32_t slot, const Contact*);
    void add_plane(const Contact&);
    void make_surfaces(Array<Surface>*, float seconds);
    void ask_listeners(SolverInput*);
};
static_assert(offsetof(Proxy, phantom) == 0x30 && offsetof(Proxy, keep_distance) == 0x58 && offsetof(Proxy, planes) == 0x74 && offsetof(Proxy, listeners) == 0x80);
static_assert(offsetof(Proxy, bodies) == 0x8c && offsetof(Proxy, steepest) == 0xa4 && offsetof(Proxy, leaves_at) == 0xa8 && sizeof(Proxy) == 0xac);
struct Proxy::Listener {
    uint32_t table;
    void change_surfaces(Array<Contact>* planes, SolverInput* in) { port::virtual_call<void>(this, 1, planes, in); }
    void touches_walker(Proxy* p, void* walker, const Contact* c) { port::virtual_call<void>(this, 4, p, walker, c); }
    void pushes(Proxy* p, const PushedBody* b, Push* to) { port::virtual_call<void>(this, 5, p, b, to); }
};
} // namespace xmn::movement
