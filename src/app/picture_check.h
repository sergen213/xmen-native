#pragma once
namespace xmn::app {
// Test mode, only with XMN_PORT=original: XMN_PICTURE_CHECK=<folder> makes a texture of every picture below the folder twice, once with the
// library of the original and once with ours, and reports every difference in the log. It runs when the program makes its first textures.
void install_picture_check();
} // namespace xmn::app
