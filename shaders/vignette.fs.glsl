#version 330

uniform sampler2D screen_texture;
uniform float time;
uniform float darken_screen_factor;
uniform float vignette_trigger_time;
uniform int biome_postprocess_mode = 0;
uniform int player_vision_enabled = 0;
uniform vec2 player_vision_center = vec2(0.5, 0.5);
uniform float player_vision_radius = 0.24;
uniform float player_vision_softness = 0.2;
uniform float player_vision_strength = 0.72;
uniform float player_vision_glow_strength = 0.18;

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

vec3 winter_grade(vec3 in_color)
{
    float luminance = dot(in_color, vec3(0.299, 0.587, 0.114));
    vec3 desaturated = mix(vec3(luminance), in_color, 0.78);
    vec3 winter_tint = vec3(0.78, 0.86, 0.94);
    vec3 graded = mix(desaturated, winter_tint, 0.22);

    float dist = distance(texcoord, vec2(0.5, 0.5));
    float edge_frost = smoothstep(0.28, 0.98, dist) * 0.10;
    float wind_wave =
        sin(texcoord.y * 24.0 - time * 2.8 + texcoord.x * 9.0) * 0.5 + 0.5;
    float wind_haze = smoothstep(0.18, 0.82, wind_wave) * 0.04;
    graded = mix(graded, vec3(0.88, 0.92, 0.97), edge_frost + wind_haze);

    return clamp(graded, 0.0, 1.0);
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
    if (biome_postprocess_mode == 2) {
        return winter_grade(in_color);
    }

    return in_color;
}

vec4 apply_player_vision(vec4 in_color)
{
    if (player_vision_enabled == 0) {
        return in_color;
    }

    float dist = distance(texcoord, player_vision_center);
    float darkness = smoothstep(player_vision_radius,
                                player_vision_radius + player_vision_softness,
                                dist);
    vec3 shadow_tint = vec3(0.05, 0.06, 0.09);
    vec3 lit_color = mix(in_color.rgb, shadow_tint,
                         darkness * player_vision_strength);

    float visible = 1.0 - darkness;
    float glow = pow(clamp(visible, 0.0, 1.0), 1.7);
    vec3 glow_color = vec3(0.95, 0.9, 0.72);
    lit_color += glow_color * glow * player_vision_glow_strength;

    return vec4(clamp(lit_color, 0.0, 1.0), in_color.a);
}

void main()
{
    vec4 in_color = texture(screen_texture, texcoord);
    in_color.rgb = apply_biome_postprocess(in_color.rgb);
    in_color = apply_player_vision(in_color);
    color = vignette(in_color);
    color = fade_color(color);
}
