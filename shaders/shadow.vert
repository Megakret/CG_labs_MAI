#version 450
layout(location = 0) in vec3 in_position;

layout(std140, set = 0, binding = 4) uniform ShadowUniform {
    mat4 light_view_projection;
} shadow;

layout(std140, set = 1, binding = 0) uniform ModelProperties {
    mat4 model;
    vec4 main_color;
    vec3 specular_strength;
    float shininess;
} model_properties;

void main()
{
    gl_Position = shadow.light_view_projection * model_properties.model * vec4(in_position, 1.0);
}
