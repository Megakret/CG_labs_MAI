#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace loaders {
struct ImageData {
  uint32_t width = 0;
  uint32_t height = 0;
  std::vector<unsigned char> pixels;
};
std::expected<ImageData, std::string> LoadImage(std::filesystem::path imagePath);
} // namespace loaders
