#pragma once

#include <memory>
#include <vector>

#include <vulkan/vulkan_core.h>

namespace graphics {
class DescriptorSet {
public:
  DescriptorSet(VkDescriptorSet set, VkDescriptorPool pool);
  void DeferUpdate(size_t binding, VkDescriptorType descriptorType,
                   VkDescriptorBufferInfo bufferInfo);
  void DeferUpdate(size_t binding, VkDescriptorType descriptorType,
                   VkDescriptorImageInfo imageInfo);
  void Update();
  void Bind(VkCommandBuffer commandBuffer, VkPipelineLayout pipelineLayout,
            uint32_t setId) const;
  void BindDynamic(VkCommandBuffer commandBuffer, VkPipelineLayout pipelineLayout,
                   uint32_t setId, uint32_t dynamicOffset) const;

private:
  VkDescriptorSet set;
  VkDescriptorPool pool;
  std::vector<VkWriteDescriptorSet> writes;
  std::vector<std::unique_ptr<VkDescriptorBufferInfo>> bufferInfos;
  std::vector<std::unique_ptr<VkDescriptorImageInfo>> imageInfos;
};
class DescriptorPool {
public:
  DescriptorPool(const std::vector<VkDescriptorPoolSize> &poolSizes,
                 size_t maxSets);
  DescriptorSet AllocateSet(VkDescriptorSetLayout setLayout);

private:
  VkDescriptorPool pool;
};
} // namespace graphics
