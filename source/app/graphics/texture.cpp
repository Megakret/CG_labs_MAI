#include "texture.hpp"

#include <cstring>
#include <iostream>

#include "../../graphics_internal.hpp"

namespace graphics {

Sampler::Sampler(const VkSamplerCreateInfo &createInfo)
    : vkSampler(VK_NULL_HANDLE) {
  auto &context = graphics::internal::context;
  if (vkCreateSampler(context.device, &createInfo, nullptr, &vkSampler) !=
      VK_SUCCESS) {
    std::cerr << "Failed to create sampler\n";
    vkSampler = VK_NULL_HANDLE;
  }
}

Sampler::Sampler(Sampler &&other) noexcept : vkSampler(other.vkSampler) {
  other.vkSampler = VK_NULL_HANDLE;
}

Sampler &Sampler::operator=(Sampler &&other) noexcept {
  if (this != &other) {
    if (vkSampler != VK_NULL_HANDLE) {
      vkDestroySampler(graphics::internal::context.device, vkSampler, nullptr);
    }
    vkSampler = other.vkSampler;
    other.vkSampler = VK_NULL_HANDLE;
  }
  return *this;
}

Sampler::~Sampler() {
  auto &context = graphics::internal::context;
  if (vkSampler != VK_NULL_HANDLE) {
    vkDestroySampler(context.device, vkSampler, nullptr);
  }
}

VkSampler Sampler::GetSampler() const { return vkSampler; }

static void TransitionImageLayout(VkCommandBuffer commandBuffer, VkImage image,
                                  VkImageLayout oldLayout,
                                  VkImageLayout newLayout) {
  VkAccessFlags srcAccess = 0;
  VkAccessFlags dstAccess = 0;
  VkPipelineStageFlags srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
  VkPipelineStageFlags dstStage = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;

  if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED &&
      newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
    srcAccess = 0;
    dstAccess = VK_ACCESS_TRANSFER_WRITE_BIT;
    srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    dstStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
  } else if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL &&
             newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
    srcAccess = VK_ACCESS_TRANSFER_WRITE_BIT;
    dstAccess = VK_ACCESS_SHADER_READ_BIT;
    srcStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    dstStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
  }

  const VkImageMemoryBarrier barrier{
      .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
      .srcAccessMask = srcAccess,
      .dstAccessMask = dstAccess,
      .oldLayout = oldLayout,
      .newLayout = newLayout,
      .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .image = image,
      .subresourceRange =
          {
              .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
              .baseMipLevel = 0,
              .levelCount = 1,
              .baseArrayLayer = 0,
              .layerCount = 1,
          },
  };

  vkCmdPipelineBarrier(commandBuffer, srcStage, dstStage, 0, 0, nullptr, 0,
                       nullptr, 1, &barrier);
}

Texture::Texture(uint32_t width, uint32_t height,
                 const std::vector<unsigned char> &pixels,
                 const VkSamplerCreateInfo &samplerInfo)
    : image(VK_NULL_HANDLE), imageView(VK_NULL_HANDLE),
      allocation(VK_NULL_HANDLE), sampler(samplerInfo) {
  auto &context = graphics::internal::context;
  const VkDeviceSize imageSize = static_cast<VkDeviceSize>(width) * height * 4;

  VkBuffer stagingBuffer;
  VmaAllocation stagingAllocation;
  const VkBufferCreateInfo stagingInfo{
      .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
      .size = imageSize,
      .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
      .sharingMode = VK_SHARING_MODE_EXCLUSIVE};
  const VmaAllocationCreateInfo stagingAllocInfo{
      .flags = (VMA_ALLOCATION_CREATE_MAPPED_BIT |
                VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT),
      .usage = VMA_MEMORY_USAGE_AUTO};
  if (vmaCreateBuffer(context.allocator, &stagingInfo, &stagingAllocInfo,
                      &stagingBuffer, &stagingAllocation,
                      nullptr) != VK_SUCCESS) {
    std::cerr << "Failed to create texture staging buffer\n";
    return;
  }

  void *mapped = nullptr;
  vmaMapMemory(context.allocator, stagingAllocation, &mapped);
  std::memcpy(mapped, pixels.data(), imageSize);
  vmaUnmapMemory(context.allocator, stagingAllocation);

  const VkImageCreateInfo imageInfo{
      .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
      .imageType = VK_IMAGE_TYPE_2D,
      .format = VK_FORMAT_R8G8B8A8_UNORM,
      .extent = {width, height, 1},
      .mipLevels = 1,
      .arrayLayers = 1,
      .samples = VK_SAMPLE_COUNT_1_BIT,
      .tiling = VK_IMAGE_TILING_OPTIMAL,
      .usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
      .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
      .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED};
  const VmaAllocationCreateInfo imageAllocInfo{
      .usage = VMA_MEMORY_USAGE_AUTO};
  if (vmaCreateImage(context.allocator, &imageInfo, &imageAllocInfo, &image,
                     &allocation, nullptr) != VK_SUCCESS) {
    std::cerr << "Failed to create texture image\n";
    vmaDestroyBuffer(context.allocator, stagingBuffer, stagingAllocation);
    return;
  }

  graphics::internal::immediateSubmit([&](VkCommandBuffer commandBuffer) {
    TransitionImageLayout(commandBuffer, image, VK_IMAGE_LAYOUT_UNDEFINED,
                          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    const VkBufferImageCopy region{
        .bufferOffset = 0,
        .bufferRowLength = 0,
        .bufferImageHeight = 0,
        .imageSubresource =
            {
                .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                .mipLevel = 0,
                .baseArrayLayer = 0,
                .layerCount = 1,
            },
        .imageOffset = {0, 0, 0},
        .imageExtent = {width, height, 1}};
    vkCmdCopyBufferToImage(commandBuffer, stagingBuffer, image,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    TransitionImageLayout(commandBuffer, image,
                          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  });

  vmaDestroyBuffer(context.allocator, stagingBuffer, stagingAllocation);

  const VkImageViewCreateInfo viewInfo{
      .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
      .image = image,
      .viewType = VK_IMAGE_VIEW_TYPE_2D,
      .format = VK_FORMAT_R8G8B8A8_UNORM,
      .subresourceRange =
          {
              .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
              .baseMipLevel = 0,
              .levelCount = 1,
              .baseArrayLayer = 0,
              .layerCount = 1,
          }};
  if (vkCreateImageView(context.device, &viewInfo, nullptr, &imageView) !=
      VK_SUCCESS) {
    std::cerr << "Failed to create texture image view\n";
  }
}

Texture::Texture(Texture &&other) noexcept
    : image(other.image), imageView(other.imageView),
      allocation(other.allocation), sampler(std::move(other.sampler)) {
  other.image = VK_NULL_HANDLE;
  other.imageView = VK_NULL_HANDLE;
  other.allocation = VK_NULL_HANDLE;
}

Texture &Texture::operator=(Texture &&other) noexcept {
  if (this != &other) {
    this->~Texture();
    new (this) Texture(std::move(other));
  }
  return *this;
}

Texture::~Texture() {
  auto &context = graphics::internal::context;
  if (imageView != VK_NULL_HANDLE) {
    vkDestroyImageView(context.device, imageView, nullptr);
  }
  if (image != VK_NULL_HANDLE) {
    vmaDestroyImage(context.allocator, image, allocation);
  }
}

VkImageView Texture::GetImageView() const { return imageView; }

VkSampler Texture::GetSampler() const { return sampler.GetSampler(); }

} // namespace graphics
