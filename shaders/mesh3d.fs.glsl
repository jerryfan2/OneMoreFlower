#version 330 core

// Input from vertex shader
in vec3 frag_normal;
in vec2 frag_uv;
in vec3 frag_position;

// Output color
out vec4 out_color;

// Uniforms
uniform vec3 mesh_color; 

void main()
{
    out_color = vec4(mesh_color, 1.0);
}
