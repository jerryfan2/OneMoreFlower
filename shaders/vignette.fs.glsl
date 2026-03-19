#version 330

uniform sampler2D screen_texture;
uniform float time;
uniform float darken_screen_factor;
uniform float vignette_trigger_time;
uniform int biome_postprocess_mode = 0;

in vec2 texcoord;

layout(location = 0) out vec4 color;

vec3 forest_grade(vec3 in_color)
{
    float luminance = dot(in_color, vec3(0.299, 0.587, 0.114));
    vec3 desaturated = mix(vec3(luminance), in_color, 0.72);

    vec3 forest_tint = vec3(0.56, 0.67, 0.62);
    vec3 graded = mix(desaturated, forest_tint, 0.18);

    float dist = distance(texcoord, vec2(0.5, 0.5));
    float edge_fog = smoothstep(0.18, 0.95, dist) * 0.05;
    float mist_wave_a = sin(texcoord.y * 8.0 + time * 0.22);
    float mist_wave_b = sin((texcoord.x + texcoord.y) * 12.0 - time * 0.17);
    float mist = clamp(0.06 + 0.04 * mist_wave_a + 0.03 * mist_wave_b + edge_fog,
                       0.0, 0.16);

    vec3 fog_color = vec3(0.82, 0.88, 0.84);
    return mix(graded, fog_color, mist);
}

vec4 vignette(vec4 in_color) 
{


	// !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
	// TODO A1: HANDLE THE VIGNETTE EFFECT HERE
	// !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
    float duration = 1.0;
    float elapsed = time - vignette_trigger_time;

    vec2 center = vec2(0.5, 0.5);
    float dist = distance(center, texcoord);

    if (vignette_trigger_time < 0.0 || elapsed < 0.0 || elapsed > duration) return in_color;

    float vignette_intensity = 1.0 - (elapsed / duration);
    float vignette_strength = smoothstep(0.2, 0.8, dist);
    
    vec3 red_tint = vec3(0.8, 0.0, 0.0);
    vec3 vignetted_color = mix(in_color.rgb, red_tint, vignette_intensity * vignette_strength * 0.6);
    vignetted_color *= (1.0 - vignette_strength * 0.4 * vignette_intensity);

    return vec4(vignetted_color, in_color.a);

}

// darken the screen, i.e., fade to black
vec4 fade_color(vec4 in_color) 
{
	if (darken_screen_factor > 0)
		in_color -= darken_screen_factor * vec4(0.8, 0.8, 0.8, 0);
	return in_color;
}

vec3 apply_biome_postprocess(vec3 in_color)
{
    if (biome_postprocess_mode == 1) {
        return forest_grade(in_color);
    }

    return in_color;
}

void main()
{
    vec4 in_color = texture(screen_texture, texcoord);
    in_color.rgb = apply_biome_postprocess(in_color.rgb);
    color = vignette(in_color);
    color = fade_color(color);
}
