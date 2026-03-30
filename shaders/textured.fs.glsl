#version 330

// From vertex shader
in vec2 texcoord;

// Application data
uniform sampler2D sampler0;
uniform vec3 fcolor;
uniform float u_alpha = 1.0;
uniform float u_whiteout = 0.0;
uniform float opacity = 1.0;

// Output color
layout(location = 0) out  vec4 color;

void main()
{
	vec4 texColor = texture(sampler0, vec2(texcoord.x, texcoord.y));

	// Normal colored output with alpha support
	vec4 normal = vec4(fcolor, u_alpha * opacity) * texColor;

	// Whiteout: all opaque pixels become white (preserves transparency)
	vec4 white = vec4(1.0, 1.0, 1.0, texColor.a * opacity);

	// Mix between normal and whiteout based on u_whiteout uniform
	color = mix(normal, white, u_whiteout);
}
