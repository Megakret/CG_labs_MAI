#pragma once

#include <cstdint>
#include <vector>

#include <vk_mem_alloc.h>
#include <vulkan/vulkan_core.h>

namespace graphics {
class Sampler {
public:
  explicit Sampler(const VkSamplerCreateInfo &createInfo);
  Sampler(const Sampler &) = delete;
  Sampler &operator=(const Sampler &) = delete;
  Sampler(Sampler &&) noexcept;
  Sampler &operator=(Sampler &&) noexcept;
  ~Sampler();

  VkSampler GetSampler() const;

private:
  VkSampler vkSampler;
};
class Texture {
public:
  Texture(uint32_t width, uint32_t height,
          const std::vector<unsigned char> &pixels,
          const VkSamplerCreateInfo &samplerInfo);
  Texture(const Texture &) = delete;
  Texture &operator=(const Texture &) = delete;
  Texture(Texture &&) noexcept;
  Texture &operator=(Texture &&) noexcept;
  ~Texture();

  VkImageView GetImageView() const;
  VkSampler GetSampler() const;

private:
  VkImage image;
  VkImageView imageView;
  VmaAllocation allocation;
  Sampler sampler;
};
} // namespace graphics
