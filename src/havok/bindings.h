#pragma once
// What is already ours in place of Havok; the original code goes on running everywhere else.
//   XMN_PHYSICS=areas     our broad phase and lists of phantoms; recorded runs hold. The default where the rewritten game plays
//   XMN_PHYSICS=havok     Havok alone, the default with XMN_PORT=original and XMN_PORT=check
//   XMN_PHYSICS=jolt      Jolt answers the game. Recorded runs then take another course
//   XMN_PHYSICS=compare   Havok answers the game, Jolt gets the same questions, and report() tells how far it is off
//   XMN_PHYSICS_REPORT=FILE   for the worst cases. With jolt, too: then Havok gets the same questions on the course that Jolt gives
#include "physics/physics.h"
#include "port/port.h"
#include <span>
namespace xmn::havok {
void install();                                            // after the modules are mapped
void report();                                             // at the end

// Who answers the questions of the game: the world a second time in Jolt (twin.h), or with XMN_PHYSICS=own our own world.
struct Source {
    physics::World& (*world)(guest::addr world);           // up to date
    physics::ShapeRef (*shape)(guest::addr shape);
    guest::addr (*collidable)(physics::BodyId);            // of the body or phantom that has this body in Jolt
    uint32_t (*order)(physics::BodyId);                    // which came first
    bool (*ball_meets_capsule)(guest::addr asker, guest::addr other); // shapes: Havok names the place on the second of these two
};
void use_source(const Source&);                            // before install()
}
