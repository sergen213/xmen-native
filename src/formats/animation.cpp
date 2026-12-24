#include "formats/animation.h"

#include "formats/chunk.h"

#include <algorithm>
#include <map>

namespace xmn::formats {
namespace {
struct TrackLayout {
    TrackKind kind;
    std::uint32_t width;
};

Result<Track> read_track(Bytes data, TrackLayout layout, std::size_t nodes) {
    Reader in(data);
    Track track{layout.kind, in.u32(), 0, layout.width, 0, {}};
    if (layout.kind == TrackKind::Value) {
        track.parameter = in.u32();
        track.width = in.u32();
        if (track.width != 1 && track.width != 3) return fail("track with {} numbers in a key", track.width);
    }
    if (!in.ok() || track.node >= nodes) return fail("track for node {} of {}", track.node, nodes);
    const std::size_t key_size = 4 * (std::size_t{1} + track.width);
    if (in.remaining() % key_size) return fail("track with {} bytes of keys of {}", in.remaining(), key_size);
    track.keys.resize(in.remaining() / key_size);
    for (auto& key : track.keys) {
        key.time = in.f32();
        for (std::uint32_t i = 0; i < track.width; ++i) key.value[i] = in.f32();
    }
    return track;
}

Result<Animation> read_animation(Bytes anim) {
    const auto parts = split_chunks(anim);
    if (!parts) return std::unexpected(parts.error());
    Animation animation;
    std::uint32_t flags = 0;
    std::map<std::uint32_t, std::uint32_t> event_sizes;
    for (const auto& [name, data] : parts->chunks) {
        Reader in(data);
        TrackLayout layout{};
        switch (name) {
        case tag("DEFI"):
            animation.id = in.u32();
            if (!in.ok() || in.remaining() % 36) return fail("DEFI with {} bytes", data.size());
            while (in.remaining()) {
                AnimationNode node;
                node.name = in.text(28);
                in.skip(4); // unused; often left-over memory
                node.id = in.u32();
                animation.nodes.push_back(std::move(node));
            }
            continue;
        case tag("AFLR"): flags = in.u32(); continue;
        case tag("ACBH"): { // kinds of events: hash, size of the data, then the members of the data until a zero
            while (const auto kind = in.u32()) {
                event_sizes[kind] = in.u32();
                while (in.u32()) in.skip(8);
            }
            if (!in.ok()) return fail("ACBH ends early");
            continue;
        }
        case tag("ACBD"): {
            while (const auto kind = in.u32()) {
                const auto size = event_sizes.find(kind);
                if (size == event_sizes.end()) return fail("event 0x{:08x} was not announced", kind);
                AnimationEvent event{kind, in.f32(), {}};
                event.data = in.array<std::uint8_t>(size->second);
                if (!in.ok()) break;
                animation.events.push_back(std::move(event));
            }
            if (!in.ok()) return fail("ACBD ends early");
            continue;
        }
        case tag("ACBI"): continue;
        case tag("AROT"): layout = {TrackKind::Rotation, 4}; break;
        case tag("ATRA"): layout = {TrackKind::Translation, 3}; break;
        case tag("ATRW"): layout = {TrackKind::TranslationW, 3}; break;
        case tag("ASCA"): layout = {TrackKind::Scale, 3}; break;
        case tag("AGCB"): layout = {TrackKind::Value, 0}; break;
        default: return fail("unknown chunk {} in an animation", tag_name(name));
        }
        auto track = read_track(data, layout, animation.nodes.size());
        if (!track) return fail("{}: {}", tag_name(name), track.error());
        track->flags = std::exchange(flags, 0);
        animation.tracks.push_back(std::move(*track));
    }
    return animation;
}
} // namespace

std::string_view track_name(TrackKind kind) {
    switch (kind) {
    case TrackKind::Rotation: return "rotation";
    case TrackKind::Translation: return "translation";
    case TrackKind::TranslationW: return "translation-w";
    case TrackKind::Scale: return "scale";
    case TrackKind::Value: return "value";
    }
    return "?";
}

float Animation::duration() const {
    float end = 0;
    for (const auto& track : tracks)
        if (!track.keys.empty()) end = std::max(end, track.keys.back().time);
    return end;
}

Result<std::vector<Animation>> read_animation_file(Bytes file) {
    const auto form = open_container(file, tag("FORM"));
    if (!form) return std::unexpected(form.error());
    const auto list = split_chunks(form->body);
    if (!list) return std::unexpected(list.error());
    std::vector<Animation> result;
    std::string next_name;
    for (const auto& [name, data] : list->chunks) {
        if (name == tag("ZAFE")) {
            next_name = Reader(data).text(data.size());
        } else if (name == tag("ANIM")) {
            auto animation = read_animation(data);
            if (!animation) {
                // Some files of the game were once copied as text, which put a 0d before each 0a. The sizes in them are the old ones.
                constexpr std::array<std::uint8_t, 2> line_end = {0x0d, 0x0a};
                const bool converted = form->slack && !std::ranges::search(file, line_end).empty();
                return fail("animation {} {}: {}{}", result.size(), next_name, animation.error(),
                            converted ? std::format(" (damaged by a copy in text mode: {} bytes too long)", form->slack) : "");
            }
            animation->name = std::exchange(next_name, {});
            result.push_back(std::move(*animation));
        } else {
            return fail("unknown chunk {} in an animation file", tag_name(name));
        }
    }
    return result;
}

Result<std::vector<Blend>> read_blend_file(Bytes file) {
    Reader in(file);
    const auto magic = in.u32();
    const auto version = in.u32();
    if (!in.ok() || magic != tag("madd") || version != 1) return fail("not a blend table");
    if (in.remaining() % 12) return fail("blend table with {} bytes of records of 12", in.remaining());
    std::vector<Blend> result(in.remaining() / 12);
    for (auto& blend : result) {
        blend.from = in.u32();
        blend.to = in.u32();
        blend.seconds = static_cast<float>(in.u32()) / 0x1000000;
    }
    return result;
}
} // namespace xmn::formats
