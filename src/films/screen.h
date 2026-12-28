#pragma once
// The picture of a film as a material of the engine: two textures that take turns, so that the card still draws one while the other is written.
#include "films/original.h"

namespace xmn::formats { struct VideoPicture; }
namespace xmn::films {
class Screen {
public:
    Screen(uint32_t width, uint32_t height);
    ~Screen();
    Screen(const Screen&) = delete;
    Screen& operator=(const Screen&) = delete;
    void show(const formats::VideoPicture&);
    guest::addr material() const { return sides_[now_].material; } // with the newest picture
private:
    struct Side { guest::addr material = 0, texture = 0; };
    Side sides_[2];
    uint32_t now_ = 0;
};
} // namespace xmn::films
