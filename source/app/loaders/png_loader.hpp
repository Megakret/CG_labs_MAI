#pragma once

#include <cstdint>
#include <filesystem>
#include<expected>
#include <vector>

namespace loaders{
std::expected<std::vector<unsigned char>, bool> LoadImage(uint32_t width, uint32_t height,
                                           std::filesystem::path imagePath);
}
