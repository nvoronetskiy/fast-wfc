#pragma once

#include "bitmap.hpp"
#include <optional>
#include <string>

namespace fastwfc_helpers {

/** Load image from file (PNG, JPEG, BMP, etc.). Returns RGBA bitmap. */
std::optional<Bitmap> load_image(const std::string &path);

/** Save bitmap as PNG. Returns true on success. */
bool save_png(const Bitmap &bmp, const std::string &path);

} // namespace fastwfc_helpers
