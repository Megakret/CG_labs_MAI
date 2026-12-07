#include "shadow_map.hpp"

#include <iostream>

#include <vulkan/vulkan.h>

#include "../../graphics_internal.hpp"

namespace graphics {

namespace {

VkFormat selectShadowDepthFormat(VkPhysicalDevice physical_device) {
  const VkFormat candidates[] = {
      VK_FORMAT_D32_SFLOAT,
      VK_FORMAT_D32_SFLOAT_S8_UINT,
      VK_FORMAT_D24_UNORM_S8_UINT,
  };

  const VkFormatFeatureFlags required =
      VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT |
      VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;

  for (VkFormat candidate : candidates) {
    VkFormatProperties properties{};
    vkGetPhysicalDeviceFormatProperties(physical_device, candidate,
                                        &properties);
    if ((properties.optimalTilingFeatures & required) == required) {
      return candidate;
    }
  }

  return VK_FORMAT_UNDEFINED;
}

VkSamplerCreateInfo shadowSamplerInfo() {
  return VkSamplerCreateInfo{
      .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
      .magFilter = VK_FILTER_LINEAR,
      .minFilter = VK_FILTER_LINEAR,
      .mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR,
      .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
      .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
      .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
      .mipLodBias = 0.0f,
      .anisotropyEnable = VK_FALSE,
      .maxAnisotropy = 1.0f,
      .compareEnable = VK_TRUE,
      .compareOp = VK_COMPARE_OP_LESS,
      .minLod = 0.0f,
      .maxLod = 0.0f,
      .borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE,
      .unnormalizedCoordinates = VK_FALSE,
  };
}

void recordImageBarrier(VkCommandBuffer commandBuffer, VkImage image,
                        VkImageLayout oldLayout, VkImageLayout newLayout,
                        VkAccessFlags srcAccessMask,
                        VkAccessFlags dstAccessMask,
                        VkPipelineStageFlags srcStageMask,
                        VkPipelineStageFlags dstStageMask) {
  const VkImageMemoryBarrier barrier{
      .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
      .srcAccessMask = srcAccessMask,
      .dstAccessMask = dstAccessMask,
      .oldLayout = oldLayout,
      .newLayout = newLayout,
      .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .image = image,
      .subresourceRange =
          {
              .aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT,
              .baseMipLevel = 0,
              .levelCount = 1,
              .baseArrayLayer = 0,
              .layerCount = 1,
          },
  };

  vkCmdPipelineBarrier(commandBuffer, srcStageMask, dstStageMask, 0, 0, nullptr,
                       0, nullptr, 1, &barrier);
}

} // namespace

ShadowMap::ShadowMap(uint32_t width, uint32_t height)
    : image(VK_NULL_HANDLE), imageView(VK_NULL_HANDLE),
      allocation(VK_NULL_HANDLE), format(VK_FORMAT_UNDEFINED),
      extent{width, height}, sampler(shadowSamplerInfo()) {
  auto &context = graphics::internal::context;

  format = selectShadowDepthFormat(context.physical_device);
  if (format == VK_FORMAT_UNDEFINED) {
    std::cerr << "No supported depth format for shadow map\n";
    return;
  }

  const VkImageCreateInfo imageInfo{
      .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
      .imageType = VK_IMAGE_TYPE_2D,
      .format = format,
      .extent = {width, height, 1},
      .mipLevels = 1,
      .arrayLayers = 1,
      .samples = VK_SAMPLE_COUNT_1_BIT,
      .tiling = VK_IMAGE_TILING_OPTIMAL,
      .usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
               VK_IMAGE_USAGE_SAMPLED_BIT,
      .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
      .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
  };

  const VmaAllocationCreateInfo allocInfo{.usage = VMA_MEMORY_USAGE_AUTO};

  if (vmaCreateImage(context.allocator, &imageInfo, &allocInfo, &image,
                     &allocation, nullptr) != VK_SUCCESS) {
    std::cerr << "Failed to allocate shadow map image\n";
    return;
  }

  const VkImageViewCreateInfo viewInfo{
      .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
      .image = image,
      .viewType = VK_IMAGE_VIEW_TYPE_2D,
      .format = format,
      .subresourceRange =
          {
              .aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT,
              .baseMipLevel = 0,
              .levelCount = 1,
              .baseArrayLayer = 0,
              .layerCount = 1,
          },
  };

  if (vkCreateImageView(context.device, &viewInfo, nullptr, &imageView) !=
      VK_SUCCESS) {
    std::cerr << "Failed to create shadow map image view\n";
    return;
  }

}

ShadowMap::ShadowMap(ShadowMap &&other) noexcept
    : image(other.image), imageView(other.imageView),
      allocation(other.allocation), format(other.format),
      extent(other.extent), sampler(std::move(other.sampler)) {
  other.image = VK_NULL_HANDLE;
  other.imageView = VK_NULL_HANDLE;
  other.allocation = VK_NULL_HANDLE;
  other.format = VK_FORMAT_UNDEFINED;
}

ShadowMap &ShadowMap::operator=(ShadowMap &&other) noexcept {
  if (this != &other) {
    this->~ShadowMap();
    new (this) ShadowMap(std::move(other));
  }
  return *this;
}

ShadowMap::~ShadowMap() {
  auto &context = graphics::internal::context;
  if (imageView != VK_NULL_HANDLE) {
    vkDestroyImageView(context.device, imageView, nullptr);
  }
  if (image != VK_NULL_HANDLE) {
    vmaDestroyImage(context.allocator, image, allocation);
  }
}

VkImage ShadowMap::GetImage() const { return image; }

VkImageView ShadowMap::GetImageView() const { return imageView; }

VkSampler ShadowMap::GetSampler() const { return sampler.GetSampler(); }

VkFormat ShadowMap::GetFormat() const { return format; }

VkExtent2D ShadowMap::GetExtent() const { return extent; }

void ShadowMap::TransitionForRendering(VkCommandBuffer commandBuffer) const {
  recordImageBarrier(
      commandBuffer, image, VK_IMAGE_LAYOUT_UNDEFINED,
      VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, 0,
      VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
      VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
      VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
          VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT);
}

void ShadowMap::TransitionForSampling(VkCommandBuffer commandBuffer) const {
  recordImageBarrier(
      commandBuffer, image, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
      VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
      VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
      VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
      VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
}

} // namespace graphics
