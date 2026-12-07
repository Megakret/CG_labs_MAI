#pragma once

#include <cstdint>

#include <vk_mem_alloc.h>
#include <vulkan/vulkan_core.h>

#include "texture.hpp"

namespace graphics {
class ShadowMap {
public:
  ShadowMap(uint32_t width, uint32_t height);
  ShadowMap(const ShadowMap &) = delete;
  ShadowMap &operator=(const ShadowMap &) = delete;
  ShadowMap(ShadowMap &&) noexcept;
  ShadowMap &operator=(ShadowMap &&) noexcept;
  ~ShadowMap();

  VkImage GetImage() const;
  VkImageView GetImageView() const;
  VkSampler GetSampler() const;
  VkFormat GetFormat() const;
  VkExtent2D GetExtent() const;

  void TransitionForRendering(VkCommandBuffer commandBuffer) const;
  void TransitionForSampling(VkCommandBuffer commandBuffer) const;

private:
  VkImage image;
  VkImageView imageView;
  VmaAllocation allocation;
  VkFormat format;
  VkExtent2D extent;
  Sampler sampler;
};
} // namespace graphics
