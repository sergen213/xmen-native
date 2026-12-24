#pragma once
#include "formats/reader.h"

#include <array>

namespace xmn::formats {
enum class TrackKind { Rotation, Translation, TranslationW, Scale, Value };
std::string_view track_name(TrackKind);

struct Key {
    float time = 0;                // seconds
    std::array<float, 4> value{}; // rotation: x y z w, as in Instance
};
struct Track {
    TrackKind kind = TrackKind::Value;
    std::uint32_t node = 0;      // index in Animation::nodes
    std::uint32_t parameter = 0; // Value: hash of the property that it drives
    std::uint32_t width = 0;     // numbers in each key
    std::uint32_t flags = 0;     // of the "AFLR" chunk before it: 8 or 16
    std::vector<Key> keys;
};
struct AnimationNode {
    std::string name;
    std::uint32_t id = 0;
};
struct AnimationEvent {
    std::uint32_t kind = 0; // hash of the name of the event
    float time = 0;
    std::vector<std::uint8_t> data;
};
struct Animation {
    std::string name; // .zan files only; the others are named by their file or archive entry
    std::uint32_t id = 0;
    std::vector<AnimationNode> nodes;
    std::vector<Track> tracks;
    std::vector<AnimationEvent> events;

    float duration() const;
};
// .nad, .zan and the entries of the animation archives
Result<std::vector<Animation>> read_animation_file(Bytes file);

// .mad: how long the change from one animation to another takes. 0 stands for any animation.
struct Blend {
    std::uint32_t from = 0, to = 0;
    float seconds = 0;
};
Result<std::vector<Blend>> read_blend_file(Bytes file);
} // namespace xmn::formats
