#include "png_loader.hpp"

#include <expected>
#include<iostream>

#include <lodepng.h>

namespace loaders {
std::expected<std::vector<unsigned char>, bool>
LoadImage(uint32_t width, uint32_t height, std::filesystem::path imagePath){
    std::vector<unsigned char> image;  // пиксели
    unsigned error = lodepng::decode(image, width, height, imagePath.c_str(),
                                     LCT_RGBA, 8);
    if (error) {
        std::cerr << "lodepng error " << error << ": "
                  << lodepng_error_text(error) << '\n';
        return std::unexpected(true);
    }
    return image;
}
}
