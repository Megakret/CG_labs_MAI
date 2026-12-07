#include "application.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <format>
#include <iostream>
#include <memory>

#include "GLFW/glfw3.h"
#include "glm/common.hpp"
#include "glm/ext/matrix_clip_space.hpp"
#include "glm/ext/matrix_float4x4.hpp"
#include "glm/geometric.hpp"
#include "glm/gtc/type_ptr.hpp"

#include <imgui.h>
#include <vulkan/vulkan_core.h>

#include "../graphics_internal.hpp"
#include "animation.hpp"
#include "gameobject.hpp"
#include "glm/trigonometric.hpp"
#include "graphics/camera.hpp"
#include "graphics/descriptors.hpp"
#include "graphics/figure.hpp"
#include "graphics/graphics.hpp"
#include "graphics/lightning.hpp"
#include "graphics/shadow_map.hpp"
#include "graphics/storage_buffer.hpp"
#include "graphics/texture.hpp"
#include "graphics/uniform_buffer.hpp"
#include "loaders/obj_loader.hpp"
#include "loaders/png_loader.hpp"

namespace application {
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
const uint32_t SCENE_SET_ID = 0;
const uint32_t SCENE_UNIFORM_BINDING = 0;
const std::filesystem::path TEST_OBJ_FILENAME = "models/viking_room.obj";
const std::filesystem::path TEXTURE_FILENAME = "models/viking_room_tex.png";
const graphics::Figure::Shape OCTAHEDRON_SHAPE = {
    .vertices =
        std::vector<graphics::Vertex>{
            {{1.0f, 0.0f, 0.0f}},
            {{-1.0f, 0.0f, 0.0f}},
            {{0.0f, 1.0f, 0.0f}},
            {{0.0f, -1.0f, 0.0f}},
            {{0.0f, 0.0f, 1.0f}},
            {{0.0f, 0.0f, -1.0f}},
        },
    .indices =
        std::vector<uint16_t>{
            0, 2, 4,
            0, 4, 3,
            1, 3, 4,
            1, 4, 2,
            1, 5, 3,
            0, 3, 5,
            1, 2, 5,
            0, 5, 2,
        }

};
const graphics::Figure::Shape FLOOR_SHAPE = {
    .vertices =
        std::vector<graphics::Vertex>{
            {{-30.0f, 0.0f, -30.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f}},
            {{30.0f, 0.0f, -30.0f}, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f}},
            {{30.0f, 0.0f, 30.0f}, {0.0f, 1.0f, 0.0f}, {1.0f, 1.0f}},
            {{-30.0f, 0.0f, 30.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f}},
        },
    .indices =
        std::vector<uint16_t>{
            0, 1, 2,
            0, 2, 3,
        },
};
std::unique_ptr<graphics::DescriptorPool> g_descriptor_pool;
std::unique_ptr<graphics::DescriptorSet> g_scene_descriptor_set;
std::unique_ptr<graphics::DescriptorSet> g_model_descriptor_set;
std::unique_ptr<GameobjectManager> g_gameobject_manager;
std::unique_ptr<graphics::DynamicUniformBuffer<graphics::ModelProperties>>
    g_model_properties;
std::unique_ptr<graphics::Texture> g_albedo_texture;
std::unique_ptr<graphics::ShadowMap> g_shadow_map;
struct SceneBuffer {
  float view_projection_matrix[4][4];
  graphics::SceneLightning lightning;
};
struct ShadowBuffer {
  float light_view_projection_matrix[4][4];
};
const uint32_t SHADOW_MAP_SIZE = 2048;
const size_t MAX_POINT_LIGHT_COUNT = 100;
const size_t MAX_SPOTLIGHT_COUNT = 100;
const size_t POINT_LIGHT_BINDING = 1;
const size_t SPOTLIGHT_BINDING = 2;
std::unique_ptr<graphics::UniformBuffer<SceneBuffer>> g_scene_uniform_buffer;
std::unique_ptr<graphics::UniformBuffer<ShadowBuffer>> g_shadow_uniform_buffer;
std::unique_ptr<graphics::StorageBuffer<graphics::PointLight>>
    g_point_lights_buffer;
std::vector<graphics::PointLight> g_point_lights;
std::unique_ptr<graphics::StorageBuffer<graphics::Spotlight>>
    g_spotlights_buffer;
std::vector<graphics::Spotlight> g_spotlights;
graphics::SceneLightning g_scene_lightning_config;
graphics::Camera g_camera;
void SetStarterAnimation() {
  for (auto gameobject : g_gameobject_manager->gameobjects) {
    animation::AnimationEngine &engine = gameobject->animation_engine;
    engine.AddStep();
    engine.AddStep();
    auto &step1 = engine.GetStepRef(0);
    step1.p1 = {-5, 5, -20};
    step1.p2 = {-2.5, 0, -17.5};
    step1.p3 = {0, 5, -15};
    step1.rotation_start = {0, 0, 0};
    step1.rotation_end = {0, 90, 0};
    auto &step2 = engine.GetStepRef(1);
    step2.p1 = {0, 5, -15};
    step2.p2 = {2.5, 0, -15};
    step2.p3 = {5, 5, -10};
    step2.rotation_start = {0, 90, 0};
    step2.rotation_end = {0, 180, 0};
  }
}
const uint32_t GAMEOBJECT_COUNT = 100;
void init_scene();
bool initialize() {
  graphics::init_pipelines();
  const std::vector<VkDescriptorPoolSize> descriptorPoolSizes{
      VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                           .descriptorCount = 2},
      VkDescriptorPoolSize{
          .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
          .descriptorCount =
              static_cast<uint32_t>(graphics::STORAGE_BUFFER_COUNT)},
      VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,
                           .descriptorCount = 1},
      VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                           .descriptorCount = 2}};
  g_descriptor_pool = std::make_unique<graphics::DescriptorPool>(
      descriptorPoolSizes, 2);
  graphics::DescriptorSet sceneSet =
      g_descriptor_pool->AllocateSet(graphics::g_scene_descriptor_layout);
  g_scene_uniform_buffer =
      std::make_unique<graphics::UniformBuffer<SceneBuffer>>(
          sceneSet, SCENE_UNIFORM_BINDING);
  g_point_lights_buffer =
      std::make_unique<graphics::StorageBuffer<graphics::PointLight>>(
          sceneSet, MAX_POINT_LIGHT_COUNT, POINT_LIGHT_BINDING);
  g_spotlights_buffer =
      std::make_unique<graphics::StorageBuffer<graphics::Spotlight>>(
          sceneSet, MAX_SPOTLIGHT_COUNT, SPOTLIGHT_BINDING);
  g_shadow_map = std::make_unique<graphics::ShadowMap>(SHADOW_MAP_SIZE,
                                                       SHADOW_MAP_SIZE);
  const VkDescriptorImageInfo shadowImageInfo{
      .sampler = g_shadow_map->GetSampler(),
      .imageView = g_shadow_map->GetImageView(),
      .imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
  sceneSet.DeferUpdate(graphics::SHADOW_SAMPLER_BINDING,
                       VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                       shadowImageInfo);
  g_shadow_uniform_buffer =
      std::make_unique<graphics::UniformBuffer<ShadowBuffer>>(
          sceneSet, graphics::SHADOW_UNIFORM_BINDING);
  sceneSet.Update();
  g_scene_descriptor_set =
      std::make_unique<graphics::DescriptorSet>(std::move(sceneSet));

  g_model_properties = std::make_unique<
      graphics::DynamicUniformBuffer<graphics::ModelProperties>>(
      GAMEOBJECT_COUNT);
  auto image = loaders::LoadImage(TEXTURE_FILENAME);
  if (!image) {
    std::cerr << "Failed to load texture: " << image.error() << "\n";
    return false;
  }
  const VkSamplerCreateInfo samplerInfo{
      .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
      .magFilter = VK_FILTER_LINEAR,
      .minFilter = VK_FILTER_LINEAR,
      .mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR,
      .addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT,
      .addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT,
      .addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT,
      .mipLodBias = 0.0f,
      .anisotropyEnable = VK_FALSE,
      .maxAnisotropy = 1.0f,
      .compareEnable = VK_FALSE,
      .compareOp = VK_COMPARE_OP_ALWAYS,
      .minLod = 0.0f,
      .maxLod = 0.0f,
      .borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK,
      .unnormalizedCoordinates = VK_FALSE};
  g_albedo_texture = std::make_unique<graphics::Texture>(
      image->width, image->height, image->pixels, samplerInfo);

  graphics::DescriptorSet modelSet =
      g_descriptor_pool->AllocateSet(graphics::g_figure_descriptor_layout);
  modelSet.DeferUpdate(graphics::FIGURE_BINDING,
                       VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,
                       g_model_properties->GetDescriptorInfo());
  const VkDescriptorImageInfo imageInfo{
      .sampler = g_albedo_texture->GetSampler(),
      .imageView = g_albedo_texture->GetImageView(),
      .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  modelSet.DeferUpdate(graphics::ALBEDO_SAMPLER_BINDING,
                       VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, imageInfo);
  modelSet.Update();
  g_model_descriptor_set =
      std::make_unique<graphics::DescriptorSet>(std::move(modelSet));

  g_gameobject_manager = std::make_unique<GameobjectManager>();
  g_gameobject_manager->gameobjects.reserve(GAMEOBJECT_COUNT);
  graphics::Figure::Shape octahedron = OCTAHEDRON_SHAPE;
  graphics::GenerateNormals(octahedron);
  graphics::GenerateTexCoords(octahedron);
  g_gameobject_manager->Instantiate(octahedron, {0, -5, 0});
  auto shapes = loaders::load_models_obj(TEST_OBJ_FILENAME);
  for (auto &shape : shapes) {
    g_gameobject_manager->Instantiate(shape, {0, 0, 0}, {90, 0, 0},
                                      {10, 10, 10});
  }
  SetStarterAnimation();
  g_gameobject_manager->Instantiate(FLOOR_SHAPE, {0, -7, 0});
  g_point_lights.reserve(MAX_POINT_LIGHT_COUNT);
  g_spotlights.reserve(MAX_SPOTLIGHT_COUNT);
  init_scene();
  return true;
}
void init_scene() {
  g_point_lights.emplace_back();
  g_point_lights.emplace_back();
  g_spotlights.emplace_back();
  auto &light1 = g_point_lights[0];
  light1.intensity = 0.5f;
  light1.light_color = {1.0f, 1.0f, 1.0f};
  light1.linear_term = 0.22;
  light1.quadratic_term = 0.2;
  light1.position = {-2.45, -6.56, 6.23};

  auto &light2 = g_point_lights[1];
  light2.intensity = 0.5f;
  light2.light_color = {1.0f, 1.0f, 1.0f};
  light2.linear_term = 0.22;
  light2.quadratic_term = 0.2;
  light2.position = {-2.59, -6.23, -5.649};

  g_scene_lightning_config.ambient = {0.2f, 0.2f, 0.2f};
  g_scene_lightning_config.ambient_strength = 0.15;

  auto &gameobjects = g_gameobject_manager->gameobjects;
  gameobjects[0]->position = {0, -5, 0};
  gameobjects[0]->color = {1.0f, 0.8f, 0.0f};
  gameobjects[0]->useTexture = false;
  gameobjects[0]->material.shininess = 50.0f;
  gameobjects[0]->material.specular_strength = {1, 1, 1};
  gameobjects[1]->material.specular_strength = {0, 0, 0};
  gameobjects[1]->material.shininess = 3.0;
  auto &floor = gameobjects.back();
  floor->position = {0, -7, 0};
  floor->color = {0.55f, 0.55f, 0.6f};
  floor->useTexture = false;
  floor->material.shininess = 32.0f;
  floor->material.specular_strength = {0.2f, 0.2f, 0.2f};

  g_scene_lightning_config.sunlight_color = {1.0f, 1.0f, 1.0f};
  g_scene_lightning_config.sunlight_direction = {-0.5f, -1.0f, -0.3f};
  g_scene_lightning_config.sunlight_intensity = 0.5f;
  g_spotlights[0] = {
      .light_color = {1.0f, 1.0f, 1.0f},
      .intensity = 2.,
      .position = {-1.64, -4.61, 0},
      .inner_angle = 40,
      .spot_direction = {-1, 1, 0},
      .outer_angle = 50,
  };
  g_scene_lightning_config.flashlight = graphics::Spotlight{
      .light_color = {1.0f, 1.0f, 1.0f},
      .intensity = 0.2,
      .inner_angle = 20,
      .outer_angle = 30,
  };
}
void shutdown() {
  auto &context = graphics::internal::context;
  vkQueueWaitIdle(context.graphics_queue);
  vkDestroyPipeline(context.device, graphics::triangle_pipeline, nullptr);
  vkDestroyPipelineLayout(context.device, graphics::triangle_pipeline_layout,
                          nullptr);
  vkDestroyPipeline(context.device, graphics::shadow_pipeline, nullptr);
  vkDestroyPipelineLayout(context.device, graphics::shadow_pipeline_layout,
                          nullptr);
  g_gameobject_manager = nullptr;
  g_model_descriptor_set = nullptr;
  g_albedo_texture = nullptr;
  g_shadow_map = nullptr;
  g_model_properties = nullptr;
  g_scene_uniform_buffer = nullptr;
  g_shadow_uniform_buffer = nullptr;
  g_point_lights_buffer = nullptr;
  g_spotlights_buffer = nullptr;
}
double prev_time = 0;
const int PERSPECTIVE_MATRIX_ID = 0;
const int ORTOGRAPHIC_MATRIX_ID = 1;
int g_matrix_to_use = 0;
float g_fov = 70.0f;
double g_prev_time = 0;
float g_shadow_ortho_extent = 20.0f;
float g_depth_bias_constant = 0.0005f;
float g_depth_bias_slope = 1.0f;
namespace camera_controls {
bool g_prev_pressed_mbr;
glm::vec2 g_prev_mouse_pos;
float g_sensitivity = 5.0f;
float g_camera_speed = 10.0f;
const float MAX_Y_ROTATION = 80.0f;
}; // namespace camera_controls
glm::mat4 GetProjectionMatrix() {

  auto &context = graphics::internal::context;
  glm::mat4 projection_matrix(1.0f);
  if (g_matrix_to_use == PERSPECTIVE_MATRIX_ID) {
    projection_matrix = glm::perspectiveFov(
        glm::radians(g_fov), static_cast<float>(context.swapchain_extent.width),
        static_cast<float>(context.swapchain_extent.height), 0.1f, 100.0f);
  } else if (g_matrix_to_use == ORTOGRAPHIC_MATRIX_ID) {
    const float w = static_cast<float>(context.swapchain_extent.width);
    const float h = static_cast<float>(context.swapchain_extent.height);
    const float aspect = w / h;
    const float half_height = 10.0f;
    const float half_width = half_height * aspect;
    projection_matrix = glm::orthoZO(-half_width, half_width, -half_height,
                                     half_height, 0.1f, 100.0f);
  }
  return projection_matrix;
}
glm::mat4 ComputeLightViewProjection() {
  glm::vec3 sun_direction = glm::normalize(glm::make_vec3(
      g_scene_lightning_config.sunlight_direction.data()));
  glm::vec3 up(0.0f, 1.0f, 0.0f);
  if (glm::abs(glm::dot(sun_direction, up)) > 0.99f) {
    up = glm::vec3(0.0f, 0.0f, 1.0f);
  }

  const glm::vec3 center(0.0f);
  const glm::vec3 eye = center - sun_direction * 40.0f;
  const glm::mat4 light_view = glm::lookAt(eye, center, up);
  const float half_extent = g_shadow_ortho_extent;
  const glm::mat4 light_projection =
      glm::orthoZO(-half_extent, half_extent, -half_extent, half_extent, 0.1f,
                   100.0f);
  return light_projection * light_view;
}
void SpotlightGui() {
  if (ImGui::Button("Add light")) {
    g_spotlights.emplace_back();
  }
  for (size_t i = 0; i < g_spotlights.size(); ++i) {
    graphics::Spotlight &light = g_spotlights[i];
    if (ImGui::CollapsingHeader(std::format("Spotlight {}", i).c_str())) {
      ImGui::PushID(i);
      ImGui::ColorEdit3("Light color", light.light_color.data());
      ImGui::InputFloat("Intensity", &light.intensity);
      ImGui::InputFloat3("Position", light.position.data());
      ImGui::InputFloat3("Direction", light.spot_direction.data());
      ImGui::InputFloat("Inner angle", &light.inner_angle);
      ImGui::InputFloat("Outer angle", &light.outer_angle);
      ImGui::InputFloat("Linear term", &light.linear_term);
      ImGui::InputFloat("Quadratic term", &light.quadratic_term);
      if (ImGui::Button("Remove light")) {
        g_spotlights[i] = graphics::Spotlight{};
        g_spotlights.erase(g_spotlights.begin() + i);
        i = std::min(static_cast<int>(i) - 1, 0);
      }
      ImGui::PopID();
    }
  }
}
void PointLightGui() {

  if (ImGui::Button("Add light")) {
    g_point_lights.emplace_back();
  }
  for (size_t i = 0; i < g_point_lights.size(); ++i) {
    graphics::PointLight &light = g_point_lights[i];
    if (ImGui::CollapsingHeader(std::format("Point light {}", i).c_str())) {
      ImGui::PushID(i);
      ImGui::ColorEdit3("Light color", light.light_color.data());
      ImGui::InputFloat("Intensity", &light.intensity);
      ImGui::InputFloat3("Position", light.position.data());
      ImGui::InputFloat("Linear term", &light.linear_term);
      ImGui::InputFloat("Quadratic term", &light.quadratic_term);
      if (ImGui::Button("Remove light")) {
        g_point_lights[i] = graphics::PointLight{};
        g_point_lights.erase(g_point_lights.begin() + i);
        i = std::min(static_cast<int>(i) - 1, 0);
      }
      ImGui::PopID();
    }
  }
}
void ImGui_update() {
  ImGui::Begin("Scene settings");
  if (ImGui::CollapsingHeader("Projection settings")) {
    ImGui::RadioButton("Perspective", &g_matrix_to_use, PERSPECTIVE_MATRIX_ID);
    ImGui::SameLine();
    ImGui::RadioButton("Ortographic matrix", &g_matrix_to_use,
                       ORTOGRAPHIC_MATRIX_ID);
    ImGui::SliderFloat("FOV", &g_fov, 10.0f, 120.0f);
  }
  if (ImGui::CollapsingHeader("Camera settings")) {

    ImGui::InputFloat3("Position of the center", g_camera.position.data());
    ImGui::SliderFloat("Sensitivity", &camera_controls::g_sensitivity, 0.1f,
                       10.0f);
    ImGui::SliderFloat("Speed", &camera_controls::g_camera_speed, 0.1f, 100.0f);
  }
  if (ImGui::CollapsingHeader("Lightning settings")) {
    ImGui::ColorEdit3("Ambient color", g_scene_lightning_config.ambient.data());
    ImGui::InputFloat("Ambient strength",
                      &g_scene_lightning_config.ambient_strength);
    if (ImGui::CollapsingHeader("Flashlight")) {
      auto &light = g_scene_lightning_config.flashlight;
      ImGui::ColorEdit3("Light color", light.light_color.data());
      ImGui::InputFloat("Intensity", &light.intensity);
      ImGui::InputFloat("Inner angle", &light.inner_angle);
      ImGui::InputFloat("Outer angle", &light.outer_angle);
      ImGui::InputFloat("Linear term", &light.linear_term);
      ImGui::InputFloat("Quadratic term", &light.quadratic_term);
    }
    if (ImGui::CollapsingHeader("Sunlight")) {
      ImGui::ColorEdit3("Sunlight color",
                        g_scene_lightning_config.sunlight_color.data());
      ImGui::InputFloat3("Sunlight direction",
                         g_scene_lightning_config.sunlight_direction.data());
      ImGui::InputFloat("Sunlight intensity",
                        &g_scene_lightning_config.sunlight_intensity);
    }
    if (ImGui::CollapsingHeader("Point lights")) {
      ImGui::PushID(0);
      PointLightGui();
      ImGui::PopID();
    }
    if (ImGui::CollapsingHeader("Spotlights")) {
      ImGui::PushID(1);
      SpotlightGui();
      ImGui::PopID();
    }
  }
  if (ImGui::CollapsingHeader("Shadow settings")) {
    ImGui::SliderFloat("Ortho extent", &g_shadow_ortho_extent, 1.0f, 200.0f);
    ImGui::SliderFloat("Depth bias constant", &g_depth_bias_constant, 0.0f,
                       0.01f, "%.5f");
    ImGui::SliderFloat("Depth bias slope", &g_depth_bias_slope, 0.0f, 10.0f);
  }
  ImGui::End();
  auto &gameobjects = g_gameobject_manager->gameobjects;
  for (size_t i = 0; i < gameobjects.size(); i++) {
    std::string window_name = std::format("Figure config {}", i);
    GameobjectPtr gameobject = gameobjects[i];
    ImGui::Begin(window_name.data());
    if (ImGui::CollapsingHeader("Figure parameters")) {
      if (!gameobject->animation_engine.IsFinished()) {
        ImGui::Text("Currently running an animation");
        ImGui::BeginDisabled();
      }
      ImGui::InputFloat3("Position of the center", gameobject->position.data());
      ImGui::InputFloat3("Scaling", gameobject->scale.data());
      ImGui::InputFloat3("Euler angle", gameobject->rotation.data());
      if (!gameobject->animation_engine.IsFinished()) {
        ImGui::EndDisabled();
      }
    }
    if (ImGui::CollapsingHeader("Material")) {
      auto &material = gameobject->material;
      ImGui::ColorEdit3("Specular strength", material.specular_strength.data());
      ImGui::InputFloat("Shininess", &material.shininess);
    }
    if (ImGui::CollapsingHeader("Animations. Bezier")) {
      if (ImGui::Button("Add step")) {
        gameobject->animation_engine.AddStep();
      }
      for (size_t i = 0; i < gameobject->animation_engine.GetStepsCount();
           i++) {
        ImGui::Text("Step %d", static_cast<int>(i));
        auto &step = gameobject->animation_engine.GetStepRef(i);
        ImGui::PushID(i);
        ImGui::InputFloat3("P1", step.p1.data());
        ImGui::InputFloat3("P2", step.p2.data());
        ImGui::InputFloat3("P3", step.p3.data());
        ImGui::Text("Rotation");
        ImGui::InputFloat3("Start rotation", step.rotation_start.data());
        ImGui::InputFloat3("End rotation", step.rotation_end.data());
        if (ImGui::Button("Remove step")) {
          if (!gameobject->animation_engine.RemoveStep(i)) {
            std::cerr << "Failed to remove a step";
          }
        }
        ImGui::PopID();
      }
      ImGui::SeparatorText("Animation control");
      ImGui::SliderFloat("Animation speed", &gameobject->animation_config.speed,
                         0.1f, 5.0f);
      if (ImGui::Button("Start")) {
        gameobject->animation_config.is_paused = false;
        graphics::FigureState start_state = {
            .position = gameobject->position,
            .rotation = gameobject->rotation,
            .scale = gameobject->scale,
        };
        gameobject->animation_engine.Start(start_state);
      }
      ImGui::SameLine();
      if (ImGui::Button("Pause")) {
        gameobject->animation_config.is_paused =
            !gameobject->animation_config.is_paused;
      }
      ImGui::SameLine();
      if (ImGui::Button("Stop")) {
        gameobject->animation_engine.Stop();
      }
      ImGui::Checkbox("Is looping", &gameobject->animation_config.is_looped);
      if (gameobject->animation_config.is_paused) {
        ImGui::Text("Animation is paused");
      }
    }
    if (ImGui::CollapsingHeader("Color edit")) {
      ImGui::ColorEdit3("Figure color", gameobject->color.data());
    }
    ImGui::End();
  }
}
void update([[maybe_unused]] double time, GLFWwindow *window) {
  double delta_time = time - g_prev_time;
  g_prev_time = time;
  ImGui_update();
  // Camera input
  // Rotation
  double mx, my;
  glfwGetCursorPos(window, &mx, &my);
  glm::vec2 cur_cursor_pos(mx, my);
  if (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS) {
    if (camera_controls::g_prev_pressed_mbr) {
      glm::vec2 drag_direction =
          cur_cursor_pos - camera_controls::g_prev_mouse_pos;
      camera_controls::g_prev_mouse_pos = cur_cursor_pos;
      drag_direction *= camera_controls::g_sensitivity * delta_time;
      g_camera.rotation[1] += drag_direction.x;
      g_camera.rotation[0] -= drag_direction.y;
    }
    camera_controls::g_prev_pressed_mbr = true;
  } else {
    camera_controls::g_prev_pressed_mbr = false;
    camera_controls::g_prev_mouse_pos = cur_cursor_pos;
  }
  if (glm::abs(g_camera.rotation[0]) > camera_controls::MAX_Y_ROTATION) {
    g_camera.rotation[0] =
        glm::sign(g_camera.rotation[0]) * camera_controls::MAX_Y_ROTATION;
  }
  // Movement
  glm::vec3 look_direction = g_camera.GetLookDirection();
  glm::vec3 camera_position = glm::make_vec3(g_camera.position.data());
  glm::vec3 move_vector(0.0f, 0.0f, 0.0f);
  if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) {
    move_vector += look_direction;
  }
  if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) {
    move_vector -= look_direction;
  }
  if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) {
    move_vector -=
        glm::normalize(glm::cross(look_direction, glm::vec3(0.0f, 1.0f, 0.0f)));
  }
  if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) {
    move_vector +=
        glm::normalize(glm::cross(look_direction, glm::vec3(0.0f, 1.0f, 0.0f)));
  }
  if (move_vector != glm::vec3(0)) {
    move_vector = glm::normalize(move_vector);
  }
  camera_position += move_vector * camera_controls::g_camera_speed *
                     static_cast<float>(delta_time);
  memcpy(g_camera.position.data(), glm::value_ptr(camera_position),
         sizeof(g_camera.position));
  // Update flashlight
  graphics::Spotlight &flashlight = g_scene_lightning_config.flashlight;
  flashlight.position = g_camera.position;
  memcpy(flashlight.spot_direction.data(),
         glm::value_ptr(g_camera.GetLookDirection()),
         sizeof(flashlight.spot_direction));
  // Figure animation
  auto &gameobjects = g_gameobject_manager->gameobjects;
  for (size_t i = 0; i < gameobjects.size(); i++) {
    GameobjectPtr gameobject = gameobjects[i];
    auto &anim_config = gameobject->animation_config;
    if (!anim_config.is_paused) {
      graphics::FigureState new_state = gameobject->animation_engine.Proceed(
          gameobject->GetFigureState(), anim_config.speed, delta_time,
          anim_config.is_looped);
      gameobject->position = new_state.position;
      gameobject->rotation = new_state.rotation;
      gameobject->scale = new_state.scale;
      gameobject->color = new_state.color;
    }
  }
}

void render(const graphics::internal::FrameData &fd) {
  auto &context = graphics::internal::context;
  vkResetCommandBuffer(fd.command_buffer, 1);
  VkCommandBufferBeginInfo cmd_begin_info = {};
  cmd_begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
  cmd_begin_info.pNext = nullptr;
  vkBeginCommandBuffer(fd.command_buffer, &cmd_begin_info);

  glm::mat4 projection_matrix = GetProjectionMatrix();
  glm::mat4 view_matrix = g_camera.GetViewMatrix();
  glm::mat4 projection_view_matrix = projection_matrix * view_matrix;
  glm::mat4 light_view_projection = ComputeLightViewProjection();

  ShadowBuffer *shadow_ptr = g_shadow_uniform_buffer->GetPtr();
  memcpy(shadow_ptr->light_view_projection_matrix,
         glm::value_ptr(light_view_projection),
         sizeof(shadow_ptr->light_view_projection_matrix));

  SceneBuffer *scene_ptr = g_scene_uniform_buffer->GetPtr();
  memcpy(scene_ptr->view_projection_matrix,
         glm::value_ptr(projection_view_matrix),
         sizeof(scene_ptr->view_projection_matrix));
  memcpy(&(scene_ptr->lightning), &g_scene_lightning_config,
         sizeof(g_scene_lightning_config));
  scene_ptr->lightning.view_position = g_camera.position;
  scene_ptr->lightning.point_light_count = g_point_lights.size();
  scene_ptr->lightning.spotlight_count = g_spotlights.size();
  auto &flashlight = scene_ptr->lightning.flashlight;
  flashlight.inner_angle =
      glm::cos(glm::radians(g_scene_lightning_config.flashlight.inner_angle));
  flashlight.outer_angle =
      glm::cos(glm::radians(g_scene_lightning_config.flashlight.outer_angle));

  auto point_lights_buf = g_point_lights_buffer->GetSpan();
  for (size_t i = 0; i < g_point_lights.size(); i++) {
    point_lights_buf[i] = g_point_lights[i];
  }
  auto spotlight_buf = g_spotlights_buffer->GetSpan();
  for (size_t i = 0; i < g_spotlights.size(); i++) {
    spotlight_buf[i] = g_spotlights[i];
    spotlight_buf[i].inner_angle =
        glm::cos(glm::radians(g_spotlights[i].inner_angle));
    spotlight_buf[i].outer_angle =
        glm::cos(glm::radians(g_spotlights[i].outer_angle));
  }

  auto &gameobjects = g_gameobject_manager->gameobjects;
  for (GameobjectPtr gameobject : gameobjects) {
    auto *props = g_model_properties->GetSlot(gameobject->slotIndex);
    glm::mat4 moveMatrix =
        glm::translate(glm::mat4(1.0f), glm::make_vec3(gameobject->position.data()));
    glm::mat4 scaleMatrix =
        glm::scale(glm::mat4(1.0f), glm::make_vec3(gameobject->scale.data()));
    glm::mat4 rotationMatrix =
        glm::rotate(glm::mat4(1.0f), glm::radians(gameobject->rotation[0]),
                    glm::vec3(1.0f, 0.0f, 0.0f));
    rotationMatrix =
        glm::rotate(rotationMatrix, glm::radians(gameobject->rotation[1]),
                    glm::vec3(0.0f, 1.0f, 0.0f));
    rotationMatrix =
        glm::rotate(rotationMatrix, glm::radians(gameobject->rotation[2]),
                    glm::vec3(0.0f, 0.0f, 1.0f));
    glm::mat4 model = moveMatrix * scaleMatrix * rotationMatrix;
    memcpy(props->model.data(), glm::value_ptr(model), sizeof(props->model));
    props->mainColor = {gameobject->color[0], gameobject->color[1],
                        gameobject->color[2], gameobject->useTexture ? 1.0f : 0.0f};
    props->specularStrength = gameobject->material.specular_strength;
    props->shininess = gameobject->material.shininess;
  }

  g_shadow_map->TransitionForRendering(fd.command_buffer);

  VkRenderingAttachmentInfo depth_attachment{
      .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
      .imageView = g_shadow_map->GetImageView(),
      .imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
      .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
      .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
      .clearValue = {.depthStencil = {1.0f, 0}},
  };
  VkRenderingInfo rendering_info{
      .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
      .renderArea = {.extent = g_shadow_map->GetExtent()},
      .layerCount = 1,
      .colorAttachmentCount = 0,
      .pColorAttachments = nullptr,
      .pDepthAttachment = &depth_attachment,
      .pStencilAttachment = nullptr,
  };

  vkCmdBeginRendering(fd.command_buffer, &rendering_info);

  const VkViewport shadow_viewport{
      .x = 0,
      .y = 0,
      .width = static_cast<float>(g_shadow_map->GetExtent().width),
      .height = static_cast<float>(g_shadow_map->GetExtent().height),
      .minDepth = 0,
      .maxDepth = 1,
  };
  const VkRect2D shadow_scissor{.extent = g_shadow_map->GetExtent()};

  vkCmdBindPipeline(fd.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                    graphics::shadow_pipeline);
  vkCmdSetViewport(fd.command_buffer, 0, 1, &shadow_viewport);
  vkCmdSetScissor(fd.command_buffer, 0, 1, &shadow_scissor);
  vkCmdSetDepthBias(fd.command_buffer, g_depth_bias_constant, 0.0f,
                    g_depth_bias_slope);
  g_scene_descriptor_set->Bind(fd.command_buffer, graphics::shadow_pipeline_layout,
                               SCENE_SET_ID);

  for (GameobjectPtr gameobject : gameobjects) {
    gameobject->figure.Bind(
        fd.command_buffer, graphics::shadow_pipeline_layout,
        *g_model_descriptor_set,
        static_cast<uint32_t>(
            g_model_properties->SlotOffset(gameobject->slotIndex)));
    gameobject->figure.Draw(fd.command_buffer);
  }

  vkCmdEndRendering(fd.command_buffer);
  g_shadow_map->TransitionForSampling(fd.command_buffer);

  VkClearValue clearValues[]{
      {.color = {{0.0f, 0.0f, 0.0f, 1.0f}}},
      {.depthStencil = {1.0f, 0}},
  };
  VkRenderPassBeginInfo rp_info{
      .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
      .renderPass = context.render_pass,
      .framebuffer = fd.framebuffer,
      .renderArea = {.extent = context.swapchain_extent},
      .clearValueCount = 2,
      .pClearValues = clearValues};
  vkCmdBeginRenderPass(fd.command_buffer, &rp_info, VK_SUBPASS_CONTENTS_INLINE);

  const VkViewport viewport{
      .x = 0,
      .y = 0,
      .width = static_cast<float>(context.swapchain_extent.width),
      .height = static_cast<float>(context.swapchain_extent.height),
      .minDepth = 0,
      .maxDepth = 1,
  };
  const VkRect2D scissor{.extent = context.swapchain_extent};

  vkCmdSetViewport(fd.command_buffer, 0, 1, &viewport);
  vkCmdSetScissor(fd.command_buffer, 0, 1, &scissor);
  vkCmdBindPipeline(fd.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                    graphics::triangle_pipeline);
  g_scene_descriptor_set->Bind(
      fd.command_buffer, graphics::triangle_pipeline_layout, SCENE_SET_ID);

  for (GameobjectPtr gameobject : gameobjects) {
    gameobject->figure.Bind(
        fd.command_buffer, graphics::triangle_pipeline_layout,
        *g_model_descriptor_set,
        static_cast<uint32_t>(
            g_model_properties->SlotOffset(gameobject->slotIndex)));
    gameobject->figure.Draw(fd.command_buffer);
  }

  vkCmdEndRenderPass(fd.command_buffer);
  vkEndCommandBuffer(fd.command_buffer);
}

} // namespace application
