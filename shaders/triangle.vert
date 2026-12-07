#version 450
layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec2 in_tex_coord;

layout(location = 0) out vec3 out_normal;
layout(location = 1) out vec3 out_world_position;
layout(location = 2) out vec2 out_tex_coord;

layout(std140, set = 0, binding = 0) uniform SceneUniform {
    mat4 projection_view;
} scene;
layout(std140, set = 1, binding = 0) uniform ModelProperties {
    mat4 model;
    vec4 main_color;
    vec3 specular_strength;
    float shininess;
} model_properties;
void main()
{
    vec4 world_position = model_properties.model * vec4(in_position, 1.0f);
    gl_Position = scene.projection_view * world_position;
    out_normal = vec3(model_properties.model * vec4(in_normal, 0.0f));
    out_world_position = vec3(world_position);
    out_tex_coord = in_tex_coord;
}
