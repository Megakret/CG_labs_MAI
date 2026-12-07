#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include <vk_mem_alloc.h>
#include <vulkan/vulkan_core.h>

#include "descriptors.hpp"
#include "graphics.hpp"

namespace graphics {
const uint32_t FIGURE_SET_ID = 1;
const uint32_t FIGURE_BINDING = 0;
const uint32_t ALBEDO_SAMPLER_BINDING = 1;
struct FigureState {
  std::array<float, 3> position = {0, 0, -20.0f};
  std::array<float, 3> rotation = {0, 0, 0};
  std::array<float, 3> scale = {1, 1, 1};
  std::array<float, 3> color = {1, 1, 1};
};
struct alignas(16) ModelProperties {
  std::array<std::array<float, 4>, 4> model;
  std::array<float, 4> mainColor;
  std::array<float, 3> specularStrength;
  float shininess;
};
class Figure {
public:
  struct Shape {
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
  };

  Figure(const Shape &shape);
  Figure(const Figure &) = delete;
  Figure(Figure &&) noexcept;
  Figure &operator=(const Figure &) = delete;
  Figure &operator=(Figure &&) noexcept;
  void Bind(VkCommandBuffer commandBuffer, VkPipelineLayout pipelineLayout,
            const DescriptorSet &descriptorSet, uint32_t dynamicOffset);
  void Draw(VkCommandBuffer commandBuffer);
  ~Figure();

private:
  VkBuffer vertexBuffer;
  VmaAllocation vertexAllocation;
  VkBuffer indexBuffer;
  VmaAllocation indexAllocation;
  size_t indexCount = 0;
};
void GenerateNormals(Figure::Shape &shape);
void GenerateTexCoords(Figure::Shape &shape);
} // namespace graphics
