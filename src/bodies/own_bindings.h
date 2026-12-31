#pragma once
// What the program calls of this module. Each slice has its own own_bindings_NAME.cpp.
namespace xmn::bodies {
void install();                                            // after every other table of functions
void report();                                             // at the end of a run

void install_ragdolls();                                   // after install_bodies()
void report_ragdolls();
bool comparing_ragdolls();                                 // XMN_RAGDOLL_COMPARE and XMN_BODY_COMPARE are set
void install_step_compare();                               // XMN_STEP_COMPARE=FILE: our step beside Havok's (step_compare.cpp)
void report_step_compare();
} // namespace xmn::bodies
