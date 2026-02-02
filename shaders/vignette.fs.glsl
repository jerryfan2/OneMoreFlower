#version 330

uniform sampler2D screen_texture;
uniform float time;
uniform float darken_screen_factor;
uniform float vignette_trigger_time;

in vec2 texcoord;

layout(location = 0) out vec4 color;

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

void main()
{
    vec4 in_color = texture(screen_texture, texcoord);
    color = vignette(in_color);
    color = fade_color(color);
}
