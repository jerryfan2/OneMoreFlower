#version 330 core
in vec2 TexCoords;
out vec4 color;

uniform sampler2D text;
uniform vec3 textColor;
uniform float textOpacity = 1.0;

void main()
{
    float alpha = texture(text, TexCoords).r;
    alpha = step(0.5, alpha);
    if (alpha <= 0.0) {
        discard;
    }
    color = vec4(textColor, alpha * textOpacity);
}
