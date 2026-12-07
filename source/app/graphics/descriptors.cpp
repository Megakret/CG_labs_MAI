#include "descriptors.hpp"

#include <iostream>

#include <vulkan/vulkan_core.h>

#include "../../graphics_internal.hpp"

namespace graphics {
DescriptorSet::DescriptorSet(VkDescriptorSet set, VkDescriptorPool pool)
    : set(set), pool(pool) {}
void DescriptorSet::DeferUpdate(size_t binding, VkDescriptorType descriptorType,
                                VkDescriptorBufferInfo bufferInfo) {
  bufferInfos.push_back(std::make_unique<VkDescriptorBufferInfo>(bufferInfo));
  writes.push_back(VkWriteDescriptorSet{
      .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
      .dstSet = set,
      .dstBinding = static_cast<uint32_t>(binding),
      .descriptorCount = 1,
      .descriptorType = descriptorType,
      .pBufferInfo = bufferInfos.back().get()});
}
void DescriptorSet::DeferUpdate(size_t binding, VkDescriptorType descriptorType,
                                VkDescriptorImageInfo imageInfo) {
  imageInfos.push_back(std::make_unique<VkDescriptorImageInfo>(imageInfo));
  writes.push_back(VkWriteDescriptorSet{
      .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
      .dstSet = set,
      .dstBinding = static_cast<uint32_t>(binding),
      .descriptorCount = 1,
      .descriptorType = descriptorType,
      .pImageInfo = imageInfos.back().get()});
}
void DescriptorSet::Update() {
  auto &context = graphics::internal::context;
  vkUpdateDescriptorSets(context.device, static_cast<uint32_t>(writes.size()),
                         writes.data(), 0, nullptr);
  writes.clear();
  bufferInfos.clear();
  imageInfos.clear();
}
void DescriptorSet::Bind(VkCommandBuffer commandBuffer,
                         VkPipelineLayout pipelineLayout,
                         uint32_t setId) const {
  vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                          pipelineLayout, setId, 1, &set, 0, nullptr);
}
void DescriptorSet::BindDynamic(VkCommandBuffer commandBuffer,
                                VkPipelineLayout pipelineLayout, uint32_t setId,
                                uint32_t dynamicOffset) const {
  vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                          pipelineLayout, setId, 1, &set, 1, &dynamicOffset);
}
DescriptorPool::DescriptorPool(
    const std::vector<VkDescriptorPoolSize> &poolSizes, size_t maxSets) {
  auto &context = graphics::internal::context;
  const VkDescriptorPoolCreateInfo descriptorPoolInfo{
      .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
      .maxSets = static_cast<uint32_t>(maxSets),
      .poolSizeCount = static_cast<uint32_t>(poolSizes.size()),
      .pPoolSizes = poolSizes.data()};
  if (vkCreateDescriptorPool(context.device, &descriptorPoolInfo, nullptr,
                             &pool) != VK_SUCCESS) {
    std::cerr << "Failed to create a descriptor pool\n";
  }
}
DescriptorSet DescriptorPool::AllocateSet(VkDescriptorSetLayout setLayout) {
  auto &context = graphics::internal::context;
  const VkDescriptorSetAllocateInfo allocateInfo{
      .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
      .descriptorPool = pool,
      .descriptorSetCount = 1,
      .pSetLayouts = &setLayout};
  VkDescriptorSet vkSet;
  if (vkAllocateDescriptorSets(context.device, &allocateInfo, &vkSet) !=
      VK_SUCCESS) {
    std::cerr << "Failed to allocate descriptor set\n";
  }
  return DescriptorSet(vkSet, pool);
}
} // namespace graphics
