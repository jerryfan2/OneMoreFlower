#version 330 core

// Input from vertex shader
in vec3 frag_normal;
in vec3 frag_color;
in vec3 frag_position;

// Output color
out vec4 out_color;

// Uniforms for lighting
uniform vec3 light_direction;
uniform vec3 light_color;
uniform vec3 ambient_color;

void main()
{
    vec3 normal = normalize(frag_normal);
    
    vec3 ambient = ambient_color * frag_color;
    
    float diff = max(dot(normal, light_direction), 0.0);
    vec3 diffuse = diff * light_color * frag_color;
    
    vec3 result = ambient + diffuse;
    
    out_color = vec4(result, 1.0);
}
