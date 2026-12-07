#include "figure.hpp"

#include <cmath>
#include <cstring>
#include <iostream>

#include "glm/ext/scalar_constants.hpp"
#include "glm/ext/vector_float3.hpp"
#include "glm/geometric.hpp"
#include "glm/gtc/type_ptr.hpp"

#include <vulkan/vulkan_core.h>

#include "../../graphics_internal.hpp"

namespace graphics {
Figure::Figure(const Shape &shape) : indexCount(shape.indices.size()) {
  auto &context = graphics::internal::context;
  const VkDeviceSize vertexSize =
      shape.vertices.size() * sizeof(graphics::Vertex);
  const VkDeviceSize indexSize = shape.indices.size() * sizeof(uint16_t);

  const VkBufferCreateInfo vertexBufferInfo{
      .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
      .size = vertexSize,
      .usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
               VK_BUFFER_USAGE_TRANSFER_DST_BIT,
      .sharingMode = VK_SHARING_MODE_EXCLUSIVE};
  const VmaAllocationCreateInfo vertexAllocInfo{
      .usage = VMA_MEMORY_USAGE_AUTO};
  if (vmaCreateBuffer(context.allocator, &vertexBufferInfo, &vertexAllocInfo,
                      &vertexBuffer, &vertexAllocation,
                      nullptr) != VK_SUCCESS) {
    std::cerr << "Failed to create vertex buffer\n";
  }

  const VkBufferCreateInfo indexBufferInfo{
      .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
      .size = indexSize,
      .usage =
          VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
      .sharingMode = VK_SHARING_MODE_EXCLUSIVE};
  const VmaAllocationCreateInfo indexAllocInfo{.usage = VMA_MEMORY_USAGE_AUTO};
  if (vmaCreateBuffer(context.allocator, &indexBufferInfo, &indexAllocInfo,
                      &indexBuffer, &indexAllocation, nullptr) != VK_SUCCESS) {
    std::cerr << "Failed to create index buffer\n";
  }

  const VkBufferCreateInfo stagingInfo{
      .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
      .size = vertexSize + indexSize,
      .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
      .sharingMode = VK_SHARING_MODE_EXCLUSIVE};
  const VmaAllocationCreateInfo stagingAllocInfo{
      .flags = (VMA_ALLOCATION_CREATE_MAPPED_BIT |
                VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT),
      .usage = VMA_MEMORY_USAGE_AUTO};
  VkBuffer stagingBuffer;
  VmaAllocation stagingAllocation;
  if (vmaCreateBuffer(context.allocator, &stagingInfo, &stagingAllocInfo,
                      &stagingBuffer, &stagingAllocation,
                      nullptr) != VK_SUCCESS) {
    std::cerr << "Failed to create staging buffer\n";
  }

  void *mapped = nullptr;
  vmaMapMemory(context.allocator, stagingAllocation, &mapped);
  std::memcpy(mapped, shape.vertices.data(), vertexSize);
  std::memcpy(static_cast<unsigned char *>(mapped) + vertexSize,
              shape.indices.data(), indexSize);
  vmaUnmapMemory(context.allocator, stagingAllocation);

  graphics::internal::immediateSubmit([&](VkCommandBuffer commandBuffer) {
    const VkBufferCopy vertexRegion{
        .srcOffset = 0, .dstOffset = 0, .size = vertexSize};
    vkCmdCopyBuffer(commandBuffer, stagingBuffer, vertexBuffer, 1,
                    &vertexRegion);
    const VkBufferCopy indexRegion{
        .srcOffset = vertexSize, .dstOffset = 0, .size = indexSize};
    vkCmdCopyBuffer(commandBuffer, stagingBuffer, indexBuffer, 1, &indexRegion);
  });

  vmaDestroyBuffer(context.allocator, stagingBuffer, stagingAllocation);
}
Figure::Figure(Figure &&other) noexcept {
  vertexBuffer = other.vertexBuffer;
  vertexAllocation = other.vertexAllocation;
  indexBuffer = other.indexBuffer;
  indexAllocation = other.indexAllocation;
  indexCount = other.indexCount;

  other.vertexBuffer = VK_NULL_HANDLE;
  other.indexBuffer = VK_NULL_HANDLE;
  other.vertexAllocation = VK_NULL_HANDLE;
  other.indexAllocation = VK_NULL_HANDLE;
  other.indexCount = 0;
}
Figure &Figure::operator=(Figure &&other) noexcept {
  if (this != &other) {
    this->~Figure();
    new (this) Figure(std::move(other));
  }
  return *this;
}
Figure::~Figure() {
  auto &context = graphics::internal::context;
  if (vertexBuffer != VK_NULL_HANDLE) {
    vmaDestroyBuffer(context.allocator, vertexBuffer, vertexAllocation);
  }
  if (indexBuffer != VK_NULL_HANDLE) {
    vmaDestroyBuffer(context.allocator, indexBuffer, indexAllocation);
  }
}
void Figure::Bind(VkCommandBuffer commandBuffer, VkPipelineLayout pipelineLayout,
                  const DescriptorSet &descriptorSet, uint32_t dynamicOffset) {
  VkDeviceSize offset = 0;
  vkCmdBindVertexBuffers(commandBuffer, 0, 1, &vertexBuffer, &offset);
  vkCmdBindIndexBuffer(commandBuffer, indexBuffer, 0, VK_INDEX_TYPE_UINT16);
  descriptorSet.BindDynamic(commandBuffer, pipelineLayout, FIGURE_SET_ID,
                            dynamicOffset);
}
void Figure::Draw(VkCommandBuffer commandBuffer) {
  vkCmdDrawIndexed(commandBuffer, indexCount, 1, 0, 0, 0);
}
void GenerateNormals(Figure::Shape &shape) {
  std::vector<glm::vec3> positions(shape.vertices.size());
  std::vector<glm::vec3> normals(shape.vertices.size(), glm::vec3(0.0f));
  for (size_t i = 0; i < shape.vertices.size(); ++i) {
    positions[i] = glm::make_vec3(shape.vertices[i].position.data());
  }
  for (size_t triag = 0; triag < shape.indices.size() / 3; ++triag) {
    size_t idx1 = shape.indices[triag * 3 + 0];
    size_t idx2 = shape.indices[triag * 3 + 1];
    size_t idx3 = shape.indices[triag * 3 + 2];
    glm::vec3 normalToAdd = glm::cross(positions[idx2] - positions[idx1],
                                       positions[idx3] - positions[idx1]);
    normals[idx1] += normalToAdd;
    normals[idx2] += normalToAdd;
    normals[idx3] += normalToAdd;
  }
  for (size_t i = 0; i < normals.size(); ++i) {
    auto &normal = normals[i];
    normal = glm::normalize(normal);
    memcpy(shape.vertices[i].normal.data(), glm::value_ptr(normal),
           sizeof(shape.vertices[i].normal));
  }
}
void GenerateTexCoords(Figure::Shape &shape) {
  for (auto &vertex : shape.vertices) {
    glm::vec3 p = glm::normalize(glm::make_vec3(vertex.position.data()));
    float u = 0.5f + std::atan2(p.z, p.x) / (2.0f * glm::pi<float>());
    float v = 0.5f - std::asin(p.y) / glm::pi<float>();
    vertex.texCoord = {u, v};
  }
}
} // namespace graphics
