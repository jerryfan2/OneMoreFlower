#version 330

// Input vertex attributes
layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec3 in_color;

// Output to fragment shader
out vec3 frag_position;
out vec3 frag_normal;
out vec3 frag_color;

// Uniforms
uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;

void main()
{
    // Transform position to world space
    vec4 world_pos = model * vec4(in_position, 1.0);
    frag_position = world_pos.xyz;
    
    // Transform normal to world space (use inverse transpose for non-uniform scaling)
    mat3 normal_matrix = transpose(inverse(mat3(model)));
    frag_normal = normalize(normal_matrix * in_normal);
    
    // Pass color to fragment shader
    frag_color = in_color;
    
    // Final vertex position
    gl_Position = projection * view * world_pos;
}
