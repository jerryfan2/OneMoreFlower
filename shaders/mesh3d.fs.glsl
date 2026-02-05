#version 330

// Input from vertex shader
in vec3 frag_position;
in vec3 frag_normal;
in vec3 frag_color;

// Output color
out vec4 out_color;

// Uniforms for lighting
uniform vec3 light_direction;
uniform vec3 light_color;
uniform vec3 ambient_color;
uniform vec3 view_position;

void main()
{
    // Normalize the interpolated normal
    vec3 normal = normalize(frag_normal);
    
    // Ambient component
    vec3 ambient = ambient_color * frag_color;
    
    // Diffuse component (Lambertian)
    float diff = max(dot(normal, light_direction), 0.0);
    vec3 diffuse = diff * light_color * frag_color;
    
    // Combine lighting
    vec3 result = ambient + diffuse;
    
    // Output with full opacity
    out_color = vec4(result, 1.0);
}
