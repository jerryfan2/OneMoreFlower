#version 330 core

// Input vertex data
layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec3 in_color;
layout(location = 3) in vec2 in_texcoord;

// Output data to fragment shader
out vec3 frag_normal;
out vec3 frag_color;
out vec3 frag_position;
out vec2 frag_texcoord;

// Uniforms
uniform mat4 model;
uniform mat4 view_projection;

void main()
{
    vec4 world_position = model * vec4(in_position, 1.0);
    gl_Position = view_projection * world_position;
    
    frag_position = world_position.xyz;
    frag_normal = mat3(transpose(inverse(model))) * in_normal;
    frag_color = in_color;
    frag_texcoord = in_texcoord;
}
