#version 450

layout(location = 0) in vec3 in_normal;
layout(location = 1) in vec3 in_world_position;
layout(location = 2) in vec2 in_tex_coord;
layout(location = 0) out vec4 outFragColor;

layout(set = 1, binding = 1) uniform sampler2D albedo_sampler;
layout(std140, set = 1, binding = 0) uniform ModelProperties {
    mat4 model;
    vec4 main_color;
    vec3 specular_strength;
    float shininess;
} model_properties;

struct PointLight {
    vec3 light_color;
    float intensity;
    vec3 position;
    float linear_term;
    float quadratic_term;
};
struct Spotlight {
    vec3 light_color;
    float intensity;
    vec3 position;
    float inner_angle;
    vec3 spot_direction;
    float outer_angle;
    float linear_term;
    float quadratic_term;
    vec2 padding;
};
struct SceneLightning {
    Spotlight flashlight;
    vec3 view_position;
    float a;
    vec3 ambient;
    float ambient_strength;
    vec3 sunlight_direction;
    float sunlight_intensity;
    vec3 sunlight_color;
    int point_light_count;
    vec3 padding;
    int spotlight_count;
};
layout(std140, set = 0, binding = 0) uniform SceneUniform {
    mat4 projection_view;
    SceneLightning lightning;
} scene;
layout(std430, set = 0, binding = 1) readonly buffer PointLightBuffer {
    PointLight[] lights;
} point_lights;
layout(std430, set = 0, binding = 2) readonly buffer SpotlightBuffer {
    Spotlight[] lights;
} spotlights;
layout(set = 0, binding = 3) uniform sampler2DShadow shadow_map;
layout(std140, set = 0, binding = 4) uniform ShadowUniform {
    mat4 light_view_projection;
} shadow_uniform;

vec3 albedo_color;
vec3 CalculateLight(vec3 N, vec3 to_camera, vec3 to_light) {
    vec3 H = normalize(to_light + to_camera);
    float diff = max(dot(N, to_light), 0);
    vec3 diffuse = diff * albedo_color;
    vec3 specular = model_properties.specular_strength * pow(max(dot(N, H), 0), max(model_properties.shininess, 0.1f));
    return diffuse + specular;
}
vec3 CalculateSunlight(vec3 N, vec3 to_camera) {
    vec3 to_light = normalize(-scene.lightning.sunlight_direction);
    return scene.lightning.sunlight_intensity * scene.lightning.sunlight_color * CalculateLight(N, to_camera, to_light);
}
vec3 CalculatePointLight(vec3 N, vec3 to_camera, PointLight light) {
    vec3 to_light = normalize(light.position - in_world_position);
    float distance = length(light.position - in_world_position);
    vec3 phong = CalculateLight(N, to_camera, to_light);
    float attenuation = 1 / (1 + light.linear_term * distance + light.quadratic_term * distance * distance);
    return attenuation * light.intensity * light.light_color * phong;
}
vec3 CalculateSpotlight(vec3 N, vec3 to_camera, Spotlight light) {
    vec3 to_light = normalize(light.position - in_world_position);
    float cos_angle = dot(-to_light, normalize(light.spot_direction));
    if (cos_angle < light.outer_angle) {
        return vec3(0, 0, 0);
    }
    float distance = length(light.position - in_world_position);
    float attenuation = 1 / (1 + light.linear_term * distance + light.quadratic_term * distance * distance);
    vec3 phong = CalculateLight(N, to_camera, to_light);
    float smooth_coef = clamp((cos_angle - light.outer_angle) / (light.inner_angle - light.outer_angle), 0.0, 1.0);
    return light.intensity * attenuation * smooth_coef * light.light_color * phong;
}
float CalculateShadow(vec3 world_position) {
    vec4 light_space_position = shadow_uniform.light_view_projection * vec4(world_position, 1.0);
    vec3 ndc = light_space_position.xyz / light_space_position.w;
    vec3 shadow_coord = vec3(ndc.xy * 0.5 + 0.5, ndc.z);
    return texture(shadow_map, shadow_coord);
}
void main()
{
    vec3 sampled_albedo = texture(albedo_sampler, in_tex_coord).rgb;
    albedo_color = mix(model_properties.main_color.rgb, sampled_albedo * model_properties.main_color.rgb, model_properties.main_color.a);
    vec3 ambient = scene.lightning.ambient * scene.lightning.ambient_strength * albedo_color;
    vec3 output_light = ambient;
    vec3 N = normalize(in_normal);
    vec3 to_camera = normalize(scene.lightning.view_position - in_world_position);
    float shadow_factor = CalculateShadow(in_world_position);
    output_light += CalculateSunlight(N, to_camera) * shadow_factor;
    for (uint i = 0u; i < scene.lightning.point_light_count; ++i) {
        PointLight light = point_lights.lights[i];
        output_light += CalculatePointLight(N, to_camera, light);
    }
    for (uint i = 0u; i < scene.lightning.spotlight_count; ++i) {
        Spotlight light = spotlights.lights[i];
        output_light += CalculateSpotlight(N, to_camera, light);
    }
    output_light += CalculateSpotlight(N, to_camera, scene.lightning.flashlight);
    outFragColor = vec4(output_light, 1.0f);
}
