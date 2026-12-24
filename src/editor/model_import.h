#pragma once
// Models of the user: Wavefront OBJ and glTF 2.0 (.gltf, .glb).
#include "editor/write.h"

#include <filesystem>

namespace xmn::editor {
// Both formats have y up; the game has y down. `scale` multiplies the sizes. Textures must be PNG or TGA.
Result<NewModel> import_model(const std::filesystem::path&, float scale = 1);
} // namespace xmn::editor
