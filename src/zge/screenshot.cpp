// Print Screen, the game's own function: the picture that stands on the screen goes into the documents of the player. The original writes a JPEG
// through D3DX; this writes a PNG under the same name.
#include "zge/screen.h"
#include "core/log.h"
#include "formats/picture_file.h"
#include "win32/host.h"
#include "zge/device.h"
#include "zge/original.h"
#include <array>
#include <ctime>
#include <filesystem>
#include <format>
#include <string>

namespace xmn::zge {
namespace {
// The back buffer in memory of the machine; empty if the device does not give it.
formats::Image screen_picture() {
    formats::Image image;
    const guest::addr back = device::back_buffer();
    if (!back) return image;
    const device::Description d = device::describe_surface(back);
    const guest::addr copy = device::copy_of_target(back, d);
    device::Rows rows;
    if (copy && device::lock_surface(copy, &rows)) {
        image.width = d.width, image.height = d.height;
        image.rgba.resize(size_t(d.width) * d.height * 4);
        uint8_t* to = image.rgba.data();
        for (uint32_t y = 0; y < d.height; ++y) {
            const uint8_t* from = guest::ptr<uint8_t>(rows.first + y * rows.distance);
            for (uint32_t x = 0; x < d.width; ++x, from += 4, to += 4) to[0] = from[2], to[1] = from[1], to[2] = from[0], to[3] = 255; // X8R8G8B8
        }
        device::unlock_surface(copy);
    }
    if (copy) device::release(copy);
    device::release(back);
    return image;
}
}

void save_screenshot() {
    const port::Temporary<std::array<char, 0x100>> folder;
    const port::Temporary<std::array<char, 4>> nothing;
    original::folder_of_player(nothing->data(), nothing->data(), folder->data(), uint32_t(folder->size())); // the documents, with a backslash
    std::string path = std::string(folder->data()) + "Activision\\X-Men The Official Game\\Screenshot\\";
    std::error_code error;
    std::filesystem::create_directories(win32::host_path(path, true), error);
    const time_t now = time(nullptr);
    tm t;
    localtime_r(&now, &t);
    // The month counts from 0, as in the original.
    path += std::format("screenshot_{}-{:02}-{:02}-{:02}{:02}{:02}.png", t.tm_year + 1900, t.tm_mon, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
    const formats::Image image = screen_picture();
    if (image.rgba.empty()) log::warn(log::Cat::Resources, "no screenshot: the picture cannot be read");
    else if (const std::string problem = formats::save_png(image, win32::host_path(path, true)); !problem.empty()) log::warn(log::Cat::Resources, "no screenshot: {}", problem);
}
} // namespace xmn::zge
