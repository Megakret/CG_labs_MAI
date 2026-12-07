#include "figure.hpp"

#include <cmath>
#include <iostream>
#include <string.h>

#include "descriptors.hpp"
#include "glm/ext/matrix_float4x4.hpp"
#include "glm/ext/matrix_transform.hpp"
#include "glm/ext/vector_float3.hpp"
#include "glm/geometric.hpp"
#include "glm/gtc/type_ptr.hpp"
#include "glm/trigonometric.hpp"

#include <vulkan/vulkan_core.h>

#include "../../graphics_internal.hpp"
#include "material.hpp"
namespace graphics {
Figure::Figure(const Shape &shape, graphics::DescriptorSet &descriptor_set)
    : descriptor_set(std::move(descriptor_set)),
      uniform_buffer(this->descriptor_set, FIGURE_BINDING),
      index_count(shape.indices.size()) {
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
                      &vk_vertex_buffer, &vk_vertex_buffer_allocation,
                      nullptr) != VK_SUCCESS) {
    std::cerr << "Failed to create vertex buffer\n";
  }

  const VkBufferCreateInfo indexBufferInfo{
      .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
      .size = indexSize,
      .usage =
          VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
      .sharingMode = VK_SHARING_MODE_EXCLUSIVE};
  const VmaAllocationCreateInfo indexAllocInfo{
      .usage = VMA_MEMORY_USAGE_AUTO};
  if (vmaCreateBuffer(context.allocator, &indexBufferInfo, &indexAllocInfo,
                      &vk_index_buffer, &vk_index_buffer_allocation,
                      nullptr) != VK_SUCCESS) {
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
    vkCmdCopyBuffer(commandBuffer, stagingBuffer, vk_vertex_buffer, 1,
                    &vertexRegion);
    const VkBufferCopy indexRegion{
        .srcOffset = vertexSize, .dstOffset = 0, .size = indexSize};
    vkCmdCopyBuffer(commandBuffer, stagingBuffer, vk_index_buffer, 1,
                    &indexRegion);
  });

  vmaDestroyBuffer(context.allocator, stagingBuffer, stagingAllocation);
  this->descriptor_set.Update();
}
Figure::~Figure() {
  auto &context = graphics::internal::context;
  if (vk_vertex_buffer != VK_NULL_HANDLE) {
    vmaDestroyBuffer(context.allocator, vk_vertex_buffer,
                     vk_vertex_buffer_allocation);
  }
  if (vk_index_buffer != VK_NULL_HANDLE) {
    vmaDestroyBuffer(context.allocator, vk_index_buffer,
                     vk_index_buffer_allocation);
  }
}
void Figure::Bind(VkCommandBuffer command_buffer,
                  VkPipelineLayout pipeline_layout) {

  VkDeviceSize offset = 0;
  vkCmdBindVertexBuffers(command_buffer, 0, 1, &vk_vertex_buffer, &offset);
  vkCmdBindIndexBuffer(command_buffer, vk_index_buffer, 0,
                       VK_INDEX_TYPE_UINT16);
  descriptor_set.Bind(command_buffer, pipeline_layout, FIGURE_SET_ID);
}
void Figure::Draw(VkCommandBuffer command_buffer) {
  vkCmdDrawIndexed(command_buffer, index_count, 1, 0, 0, 0);
}
void Figure::UpdateFigure(const std::array<float, 3> &position,
                          const std::array<float, 3> &rotation,
                          const std::array<float, 3> &scale,
                          const std::array<float, 3> &color) {

  glm::mat4 move_matrix =
      glm::translate(glm::mat4(1.0f), glm::make_vec3(position.data()));
  glm::mat4 scaling_matrix =
      glm::scale(glm::mat4(1.0f), glm::make_vec3(scale.data()));
  glm::mat4 rotation_matrix = glm::rotate(
      glm::mat4(1.0f), glm::radians(rotation[0]), glm::vec3(1.0f, 0.0f, 0.0f));
  rotation_matrix = glm::rotate(rotation_matrix, glm::radians(rotation[1]),
                                glm::vec3(0.0f, 1.0f, 0.0f));
  rotation_matrix = glm::rotate(rotation_matrix, glm::radians(rotation[2]),
                                glm::vec3(0.0f, 0.0f, 1.0f));
  glm::mat4 model = move_matrix * scaling_matrix * rotation_matrix;
  memcpy(uniform_buffer.GetPtr()->model, glm::value_ptr(model),
         sizeof(UniformData::model));
  memcpy(uniform_buffer.GetPtr()->color, color.data(), sizeof(color));
}
Figure::Figure(Figure &&other) noexcept
    : descriptor_set(std::move(other.descriptor_set)),
      uniform_buffer(std::move(other.uniform_buffer)) {
  vk_vertex_buffer = other.vk_vertex_buffer;
  vk_vertex_buffer_allocation = other.vk_vertex_buffer_allocation;
  vk_index_buffer = other.vk_index_buffer;
  vk_index_buffer_allocation = other.vk_index_buffer_allocation;
  index_count = other.index_count;

  other.vk_vertex_buffer = VK_NULL_HANDLE;
  other.vk_index_buffer = VK_NULL_HANDLE;
  other.vk_vertex_buffer_allocation = VK_NULL_HANDLE;
  other.vk_index_buffer_allocation = VK_NULL_HANDLE;
  other.index_count = 0;
}
void Figure::UpdateMaterial(const graphics::Material &material) {
  auto ptr = uniform_buffer.GetPtr();
  memcpy(&(ptr->material), &material, sizeof(ptr->material));
}
Figure &Figure::operator=(Figure &&other) noexcept {
  if (this != &other) {
    this->~Figure();
    new (this) Figure(std::move(other));
  }
  return *this;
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
    glm::vec3 normal_to_add = glm::cross(positions[idx2] - positions[idx1],
                                         positions[idx3] - positions[idx1]);
    normals[idx1] += normal_to_add;
    normals[idx2] += normal_to_add;
    normals[idx3] += normal_to_add;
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
}; // namespace graphics
