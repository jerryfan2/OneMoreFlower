#version 330

layout(location = 0) in vec3 in_position;

layout(location = 1) in vec2 instance_pos;
layout(location = 2) in vec2 instance_scale;
layout(location = 3) in vec3 instance_color;
layout(location = 4) in float instance_life;

uniform mat3 projection;

out vec3 v_color;
out float v_life;

void main() {
    v_color = instance_color;
    v_life = instance_life;

    mat3 transform = mat3(
        vec3(instance_scale.x, 0.0, 0.0),
        vec3(0.0, instance_scale.y, 0.0),
        vec3(instance_pos.x, instance_pos.y, 1.0)
    );

    vec3 pos = projection * transform * vec3(in_position.xy, 1.0);
    gl_Position = vec4(pos.xy, in_position.z, 1.0);
}
