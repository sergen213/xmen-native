#pragma once
// Start, end and the frames of the engine as a whole.
#include "zge/callback.h"

namespace xmn::zge {
int start_engine(uint32_t argument_count, const Ptr<const char>* arguments); // 0 if a part fails
int end_engine();
int run_engine(float seconds);                          // one frame without the picture; 0: the game wants to end
int read_arguments(uint32_t count, const Ptr<const char>* arguments); // "/SceneFile="; always 1
void set_frame_time(float seconds);
float frame_time();
void forget_scene();
uint32_t loading_picture_shown();
void set_loading_picture_shown(uint32_t);

using ReadDesign = Callback<int(void* xml, void*)>;
void start_design_readers();                            // for things in files of the design tools: "inst", "spline"
void add_design_reader(const char* tag, addr read);
} // namespace xmn::zge
