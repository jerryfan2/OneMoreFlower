#version 330 core

// Input from vertex shader
in vec3 frag_normal;
in vec3 frag_color;
in vec3 frag_position;
in vec2 frag_texcoord;

// Output color
out vec4 out_color;


// Uniforms for lighting
uniform vec3 light_direction;
uniform vec3 light_color;
uniform vec3 ambient_color;

// Texture uniforms
uniform int use_texture;
uniform sampler2D tex_sampler;

// Day-night cycle
uniform float u_time;

void main()
{
    vec3 normal = normalize(frag_normal);
    
    vec3 base_color;
    if (use_texture == 1) {
        base_color = texture(tex_sampler, frag_texcoord).rgb;
    } else {
        base_color = frag_color;
    }
    
    vec3 ambient = ambient_color * base_color;
    
    float diff = max(dot(normal, light_direction), 0.0);
    vec3 diffuse = diff * light_color * base_color;
    
    vec3 result = ambient + diffuse;

    // Day-night color blending
    vec3 dayColor = vec3(1.0, 1.0, 0.9);
    vec3 nightColor = vec3(0.1, 0.1, 0.3); 
    float t = 0.5 + 0.5 * sin(u_time * 0.1);
    vec3 skyBlend = mix(dayColor, nightColor, t);

    vec3 finalColor = mix(result, skyBlend, 0.25);

    out_color = vec4(finalColor, 1.0);
}
