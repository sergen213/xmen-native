#pragma once
// The attributes of one step of a scene, for the readers of the events. A missing attribute gives the usual value.
// The functions that read hand the address on to the C library of the game.
#include "zge/xml.h"

namespace xmn::world {
template <class T, auto Read, class... More> T value_in(zge::XmlDocument* xml, const char* key, T usual, More... more) {
    port::Temporary<T> v;
    Read(xml, key, usual, &*v, more...);
    return *v;
}
inline uint32_t name_in(zge::XmlDocument* xml, const char* key) { return value_in<uint32_t, zge::read_name>(xml, key, 0, nullptr); }
inline float number_in(zge::XmlDocument* xml, const char* key, float usual = 0) { return value_in<float, zge::read_range>(xml, key, usual, nullptr); }
inline uint32_t flag_in(zge::XmlDocument* xml, const char* key, int32_t usual) { return uint32_t(value_in<int32_t, zge::read_flag>(xml, key, usual)); }
inline int32_t whole_in(zge::XmlDocument* xml, const char* key, int32_t usual) { return value_in<int32_t, zge::read_number>(xml, key, usual); }
inline uint8_t byte_in(zge::XmlDocument* xml, const char* key, uint8_t usual) { return value_in<uint8_t, zge::read_byte>(xml, key, usual); }
} // namespace xmn::world
