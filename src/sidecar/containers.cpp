#include "sidecar/containers.h"

namespace xmn::sidecar {
void String::assign(const char* from) {
    const uint32_t bytes = uint32_t(std::strlen(from)) + 1;
    if (text) release(text.get(), kOldObject);
    text = {guest::to_guest(take(bytes, kNewObject))};
    for (uint32_t i = 0; i < bytes; ++i) text.get()[i] = from[i];
}

void String::destroy() {
    if (text) release(text.get(), kOldObject);
}

int32_t String::compare(const char* other) const {
    uint32_t i = 0;
    for (char theirs = other[0]; theirs; theirs = other[i]) {
        const auto mine = static_cast<signed char>(text.get()[i]);
        if (!mine) break;
        if (mine < static_cast<signed char>(theirs)) return -1;
        if (mine > static_cast<signed char>(theirs)) return 1;
        ++i;
    }
    if (other[i]) return 1;
    return text.get()[i] ? -1 : 0;
}

void String::append(const String& other) {
    char* const old = text.get();
    const uint32_t own = old ? uint32_t(std::strlen(old)) : 0;
    const uint32_t more = other.text ? uint32_t(std::strlen(other.text.get())) : 0;
    if (!own && !more) return;
    text = {guest::to_guest(take(own + more + 1, kNewObject))};
    for (uint32_t i = 0; i < own; ++i) text.get()[i] = old[i];
    for (uint32_t i = 0; i < more; ++i) text.get()[own + i] = other.text.get()[i];
    text.get()[own + more] = 0;
    if (old) release(old, kOldObject);
}
} // namespace xmn::sidecar
