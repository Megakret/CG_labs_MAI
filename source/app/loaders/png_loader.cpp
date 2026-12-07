#include "png_loader.hpp"

#include <lodepng.h>

namespace loaders {
std::expected<ImageData, std::string>
LoadImage(std::filesystem::path imagePath) {
  ImageData result;
  unsigned error = lodepng::decode(result.pixels, result.width, result.height,
                                   imagePath.string(), LCT_RGBA, 8);
  if (error) {
    return std::unexpected(std::string(lodepng_error_text(error)));
  }
  return result;
}
} // namespace loaders
