#include "bitmap_io.hpp"
#include "bitmap.hpp"

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <algorithm>
#include <cstring>

namespace fastwfc_helpers {

std::optional<Bitmap> load_image(const std::string &path) {
  int w = 0, h = 0, n = 0;
  unsigned char *data = stbi_load(path.c_str(), &w, &h, &n, 4);
  if (!data || w <= 0 || h <= 0)
    return std::nullopt;

  Bitmap bmp(w, h);
  const size_t count = static_cast<size_t>(w) * h;
  for (size_t i = 0; i < count; ++i) {
    const unsigned char *p = data + i * 4;
    bmp.pixels[i] =
        Bitmap::rgba(p[0], p[1], p[2], p[3]);
  }
  stbi_image_free(data);
  return bmp;
}

bool save_png(const Bitmap &bmp, const std::string &path) {
  if (bmp.empty())
    return false;
  return stbi_write_png(path.c_str(), bmp.width, bmp.height, 4, bmp.pixels.data(), 0) != 0;
}

} // namespace fastwfc_helpers
