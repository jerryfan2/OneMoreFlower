#version 330 core

// Input vertex data
layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec2 in_uv;

// Output data to fragment shader
out vec3 frag_normal;
out vec2 frag_uv;
out vec3 frag_position;

// Uniforms
uniform mat4 model;
uniform mat4 view_projection;

void main()
{
    // Transform vertex position to clip space
    vec4 world_position = model * vec4(in_position, 1.0);
    gl_Position = view_projection * world_position;
    
    // Pass data to fragment shader
    frag_position = world_position.xyz;
    frag_normal = mat3(transpose(inverse(model))) * in_normal;  // Transform normal to world space
    frag_uv = in_uv;
}
