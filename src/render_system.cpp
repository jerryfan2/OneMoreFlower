
#include <SDL.h>
#include <glm/trigonometric.hpp>
#include <iostream>

// internal
#include "render_system.hpp"
#include "tinyECS/registry.hpp"
#include "gltf_loader.hpp"

// first draw to an intermediate texture,
// apply the "vignette" texture, when requested
// then draw the intermediate texture
void RenderSystem::drawToScreen()
{
	// Setting shaders
	// get the vignette texture, sprite mesh, and program
	glUseProgram(effects[(GLuint)EFFECT_ASSET_ID::VIGNETTE]);
	gl_has_errors();

	// Clearing backbuffer
	int w, h;
	glfwGetFramebufferSize(window, &w, &h); // Note, this will be 2x the resolution given to glfwCreateWindow on retina displays
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glViewport(0, 0, w, h);
	glDepthRange(0, 10);
	glClearColor(1.f, 0, 0, 1.0);
	glClearDepth(1.f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	gl_has_errors();
	// Enabling alpha channel for textures
	glDisable(GL_BLEND);
	// glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glDisable(GL_DEPTH_TEST);

	// Draw the screen texture on the quad geometry
	glBindBuffer(GL_ARRAY_BUFFER, vertex_buffers[(GLuint)GEOMETRY_BUFFER_ID::SCREEN_TRIANGLE]);
	glBindBuffer(
		GL_ELEMENT_ARRAY_BUFFER,
		index_buffers[(GLuint)GEOMETRY_BUFFER_ID::SCREEN_TRIANGLE]); // Note, GL_ELEMENT_ARRAY_BUFFER associates
																	 // indices to the bound GL_ARRAY_BUFFER
	gl_has_errors();

	// add the "vignette" effect
	const GLuint vignette_program = effects[(GLuint)EFFECT_ASSET_ID::VIGNETTE];

	// set clock
	GLuint time_uloc       = glGetUniformLocation(vignette_program, "time");
	GLuint dead_timer_uloc = glGetUniformLocation(vignette_program, "darken_screen_factor");
    GLuint vignette_trigger_uloc = glGetUniformLocation(vignette_program, "vignette_trigger_time");
    

	glUniform1f(time_uloc, (float)(glfwGetTime()));
	
	ScreenState &screen = registry.screenStates.get(screen_state_entity);
	// std::cout << "screen.darken_screen_factor: " << screen.darken_screen_factor << " entity id: " << screen_state_entity << std::endl;

    glUniform1f(dead_timer_uloc, screen.darken_screen_factor);
    glUniform1f(vignette_trigger_uloc, vignette_trigger_time);
	gl_has_errors();

	// Set the vertex position and vertex texture coordinates (both stored in the
	// same VBO)
	GLint in_position_loc = glGetAttribLocation(vignette_program, "in_position");
	glEnableVertexAttribArray(in_position_loc);
	glVertexAttribPointer(in_position_loc, 3, GL_FLOAT, GL_FALSE, sizeof(vec3), (void *)0);
	gl_has_errors();

	// Bind our texture in Texture Unit 0
	glActiveTexture(GL_TEXTURE0);

	glBindTexture(GL_TEXTURE_2D, off_screen_render_buffer_color);
	gl_has_errors();

	// Draw
	glDrawElements(
		GL_TRIANGLES, 3, GL_UNSIGNED_SHORT,
		nullptr); // one triangle = 3 vertices; nullptr indicates that there is
				  // no offset from the bound index buffer
	gl_has_errors();
}

// Render our game world
// http://www.opengl-tutorial.org/intermediate-tutorials/tutorial-14-render-to-texture/
void RenderSystem::draw()
{
	// Getting size of window
	int w, h;
	glfwGetFramebufferSize(window, &w, &h); // Note, this will be 2x the resolution given to glfwCreateWindow on retina displays

	// Update camera aspect ratio
	camera.aspect_ratio = (float)w / (float)h;

	// First render to the custom framebuffer
	glBindFramebuffer(GL_FRAMEBUFFER, frame_buffer);
	gl_has_errors();
	
	// clear backbuffer
	glViewport(0, 0, w, h);
	glDepthRange(0.00001, 10);
	
	// Light blue sky background
	glClearColor(0.5f, 0.7f, 0.9f, 1.0f);

	glClearDepth(1.f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	
	// Enable depth testing for 3D rendering
	glEnable(GL_DEPTH_TEST);
	glDepthFunc(GL_LESS);
	gl_has_errors();

	// Draw 3D scene first (if loaded)
	if (scene_loaded) {
		mat4 viewProjection = camera.getViewProjectionMatrix();
		draw3DScene(viewProjection);
	}

	// Rebind default VAO for screen rendering
	glBindVertexArray(default_vao);
	gl_has_errors();

	// draw framebuffer to screen
	drawToScreen();

	// flicker-free display with a double buffer
	glfwSwapBuffers(window);
	gl_has_errors();
}

mat3 RenderSystem::createProjectionMatrix()
{
	// fake projection matrix, scaled to window coordinates
	float left   = 0.f;
	float top    = 0.f;
	float right  = (float) WINDOW_WIDTH_PX;
	float bottom = (float) WINDOW_HEIGHT_PX;

	float sx = 2.f / (right - left);
	float sy = 2.f / (top - bottom);
	float tx = -(right + left) / (right - left);
	float ty = -(top + bottom) / (top - bottom);

	return {
		{ sx, 0.f, 0.f},
		{0.f,  sy, 0.f},
		{ tx,  ty, 1.f}
	};
}

void RenderSystem::triggerVignette() {
   vignette_trigger_time = (float)glfwGetTime(); 
}

bool RenderSystem::loadScene3D(const std::string& filepath) {
    if (!gltf::loadScene(filepath, loaded_scene)) {
        std::cerr << "Failed to load 3D scene: " << filepath << std::endl;
        return false;
    }
    
    player_node_index = findPlayerNodeIndex();
    
    updateCameraTarget();
    
    initializeScene3DBuffers();
    scene_loaded = true;
    return true;
}

void RenderSystem::initializeScene3DBuffers() {
    // Clean up any existing buffers
    if (!scene_vbos.empty()) {
        glDeleteBuffers(static_cast<GLsizei>(scene_vbos.size()), scene_vbos.data());
        glDeleteBuffers(static_cast<GLsizei>(scene_ibos.size()), scene_ibos.data());
        glDeleteVertexArrays(static_cast<GLsizei>(scene_vaos.size()), scene_vaos.data());
    }
    if (!scene_textures.empty()) {
        glDeleteTextures(static_cast<GLsizei>(scene_textures.size()), scene_textures.data());
    }
    
    scene_textures.resize(loaded_scene.textures.size());
    if (!scene_textures.empty()) {
        glGenTextures(static_cast<GLsizei>(scene_textures.size()), scene_textures.data());
        for (size_t i = 0; i < loaded_scene.textures.size(); i++) {
            const Texture3D& tex = loaded_scene.textures[i];
            glBindTexture(GL_TEXTURE_2D, scene_textures[i]);
            
            GLenum format = GL_RGBA;
            if (tex.channels == 3) format = GL_RGB;
            else if (tex.channels == 1) format = GL_RED;
            
            glTexImage2D(GL_TEXTURE_2D, 0, format, tex.width, tex.height, 0, 
                        format, GL_UNSIGNED_BYTE, tex.data.data());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
            glGenerateMipmap(GL_TEXTURE_2D);
        }
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    
    scene_vbos.resize(loaded_scene.meshes.size());
    scene_ibos.resize(loaded_scene.meshes.size());
    scene_vaos.resize(loaded_scene.meshes.size());
    
    glGenBuffers(static_cast<GLsizei>(scene_vbos.size()), scene_vbos.data());
    glGenBuffers(static_cast<GLsizei>(scene_ibos.size()), scene_ibos.data());
    glGenVertexArrays(static_cast<GLsizei>(scene_vaos.size()), scene_vaos.data());
    
    for (size_t i = 0; i < loaded_scene.meshes.size(); i++) {
        const Mesh3D& mesh = loaded_scene.meshes[i];
        
        // Bind VAO
        glBindVertexArray(scene_vaos[i]);
        
        // Upload vertex data
        glBindBuffer(GL_ARRAY_BUFFER, scene_vbos[i]);
        glBufferData(GL_ARRAY_BUFFER, 
                     mesh.vertices.size() * sizeof(Vertex3D),
                     mesh.vertices.data(), 
                     GL_STATIC_DRAW);
        
        // Upload index data
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, scene_ibos[i]);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                     mesh.indices.size() * sizeof(uint32_t),
                     mesh.indices.data(),
                     GL_STATIC_DRAW);
        
        // Set up vertex attributes
        // Position (location 0)
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), 
                              (void*)offsetof(Vertex3D, position));
        
        // Normal (location 1)
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D),
                              (void*)offsetof(Vertex3D, normal));
        
        // Color (location 2)
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D),
                              (void*)offsetof(Vertex3D, color));
        
        // Texcoord (location 3)
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex3D),
                              (void*)offsetof(Vertex3D, texcoord));
        
        glBindVertexArray(0);
    }
    
    gl_has_errors();
}

void RenderSystem::draw3DScene(const mat4& viewProjection) {
    if (!scene_loaded) return;
    
    // Update player node transform from Motion component
    if (player_node_index >= 0) {
        vec3 pos = getPlayerPosition();
        loaded_scene.nodes[player_node_index].world_transform[3] = vec4(pos, 1.0f);
        updateCameraTarget();
    }
    
    // Update held items' node transforms from their Motion components
    for (Entity item : registry.held.entities) {
        if (registry.motions.has(item)) {
            const Motion& motion = registry.motions.get(item);
            const Held& held = registry.held.get(item);
            if (held.node_index >= 0) {
                loaded_scene.nodes[held.node_index].world_transform[3] = vec4(motion.position, 1.0f);
            }
        }
    }
    
    GLuint program = effects[(GLuint)EFFECT_ASSET_ID::MESH3D];
    glUseProgram(program);

    // Pass time to shader for day-night cycle
    GLint u_time_loc = glGetUniformLocation(program, "u_time");
    float time_sec = (float)glfwGetTime();
    glUniform1f(u_time_loc, time_sec);
    gl_has_errors();
    
    // Disable backface culling to render both sides of faces
    glDisable(GL_CULL_FACE);
    
    // Get uniform locations
    GLint model_loc = glGetUniformLocation(program, "model");
    GLint vp_loc = glGetUniformLocation(program, "view_projection");
    GLint light_dir_loc = glGetUniformLocation(program, "light_direction");
    GLint light_color_loc = glGetUniformLocation(program, "light_color");
    GLint ambient_loc = glGetUniformLocation(program, "ambient_color");
    GLint use_texture_loc = glGetUniformLocation(program, "use_texture");
    GLint tex_sampler_loc = glGetUniformLocation(program, "tex_sampler");
    
    // Set view-projection matrix (same for all meshes)
    glUniformMatrix4fv(vp_loc, 1, GL_FALSE, glm::value_ptr(viewProjection));
    
    // Set lighting uniforms
    vec3 light_direction = glm::normalize(vec3(0.5f, 1.0f, 0.3f));
    vec3 light_color = vec3(1.0f, 0.95f, 0.9f);
    vec3 ambient_color = vec3(0.3f, 0.35f, 0.4f);
    glUniform3fv(light_dir_loc, 1, glm::value_ptr(light_direction));
    glUniform3fv(light_color_loc, 1, glm::value_ptr(light_color));
    glUniform3fv(ambient_loc, 1, glm::value_ptr(ambient_color));
    glUniform1i(tex_sampler_loc, 0);
    gl_has_errors();
    
    // Iterate through all nodes and draw their meshes with proper transforms
    for (size_t nodeIdx = 0; nodeIdx < loaded_scene.nodes.size(); nodeIdx++) {
        const SceneNode& node = loaded_scene.nodes[nodeIdx];
        
        // Skip nodes without meshes
        if (node.mesh_index < 0) continue;
        
        // Get all Mesh3D entries for this glTF mesh
        const std::vector<int>& mesh3d_indices = loaded_scene.gltf_mesh_to_mesh3d[node.mesh_index];
        
        for (int mesh3d_idx : mesh3d_indices) {
            const Mesh3D& mesh = loaded_scene.meshes[mesh3d_idx];
            
            bool has_texture = mesh.texture_index >= 0 && mesh.texture_index < (int)scene_textures.size();
            glUniform1i(use_texture_loc, has_texture ? 1 : 0);
            if (has_texture) {
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, scene_textures[mesh.texture_index]);
            }
            
            // Apply the node's world transform
            glUniformMatrix4fv(model_loc, 1, GL_FALSE, glm::value_ptr(node.world_transform));
            gl_has_errors();
            
            glBindVertexArray(scene_vaos[mesh3d_idx]);
            glDrawElements(GL_TRIANGLES, 
                          static_cast<GLsizei>(mesh.indices.size()),
                          GL_UNSIGNED_INT, 
                          nullptr);
            gl_has_errors();
        }
    }
    
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindVertexArray(0);
}

vec3 RenderSystem::getPlayerPosition() const {
    if (!registry.players.entities.empty()) {
        Entity player = registry.players.entities[0];
        if (registry.motions.has(player)) {
            return registry.motions.get(player).position;
        }
    }
    return vec3(0.0f);
}

void RenderSystem::updatePlayerNodeTransform() {
    if (player_node_index >= 0) {
        vec3 pos = getPlayerPosition();
        loaded_scene.nodes[player_node_index].world_transform[3] = vec4(pos, 1.0f);
    }
}

int RenderSystem::findPlayerNodeIndex() const {
    for (size_t i = 0; i < loaded_scene.nodes.size(); i++) {
        const SceneNode& node = loaded_scene.nodes[i];
        std::string name_lower = node.name;
        for (char& c : name_lower) c = tolower(c);
        if (name_lower.find("player") != std::string::npos) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

vec3 RenderSystem::getInitialPlayerPosition() const {
    if (player_node_index >= 0) {
        return vec3(loaded_scene.nodes[player_node_index].world_transform[3]);
    }
    return vec3(0.0f);
}

void RenderSystem::updateCameraTarget() {
    vec3 player_pos = getPlayerPosition();
    camera.setTarget(vec3(player_pos.x, 0.5f, player_pos.z));
}

int RenderSystem::findNodeIndexByName(const std::string& search_name) const {
    for (size_t i = 0; i < loaded_scene.nodes.size(); i++) {
        const SceneNode& node = loaded_scene.nodes[i];
        std::string name_lower = node.name;
        for (char& c : name_lower) c = tolower(c);
        if (name_lower.find(search_name) != std::string::npos) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

std::vector<int> RenderSystem::findAllNodeIndicesByName(const std::string& search_name) const {
    std::vector<int> results;
    std::string search_lower = search_name;
    for (char& c : search_lower) c = tolower(c);

    for (size_t i = 0; i < loaded_scene.nodes.size(); i++) {
        std::string name_lower = loaded_scene.nodes[i].name;
        for (char& c : name_lower) c = tolower(c);
        if (name_lower.find(search_lower) != std::string::npos) {
            results.push_back(static_cast<int>(i));
        }
    }
    return results;
}

void RenderSystem::hideNode(int node_index) {
    if (node_index >= 0 && node_index < static_cast<int>(loaded_scene.nodes.size())) {
        loaded_scene.nodes[node_index].mesh_index = -1;

        // Hide the children
        for (int child : loaded_scene.nodes[node_index].children) {
            hideNode(child);
        }
    }
}

vec3 RenderSystem::getNodePosition(int node_index) const {
    if (node_index >= 0 && node_index < static_cast<int>(loaded_scene.nodes.size())) {
        return vec3(loaded_scene.nodes[node_index].world_transform[3]);
    }
    return vec3(0.0f);
}

mat4 RenderSystem::getNodeWorldTransform(int node_index) const {
    if (node_index >= 0 && node_index < static_cast<int>(loaded_scene.nodes.size())) {
        return loaded_scene.nodes[node_index].world_transform;
    }
    return mat4(1.0f);
}

mat4 RenderSystem::getPlayerWorldTransform() const {
    return getNodeWorldTransform(player_node_index);
}

void RenderSystem::setNodePosition(int node_index, const vec3& position) {
    if (node_index >= 0 && node_index < static_cast<int>(loaded_scene.nodes.size())) {
        loaded_scene.nodes[node_index].world_transform[3] = vec4(position, 1.0f);
    }
}

vec3 RenderSystem::getNodeBoundingBoxMin(int node_index) const {
    if (node_index >= 0 && node_index < static_cast<int>(loaded_scene.nodes.size())) {
        int gltf_mesh_index = loaded_scene.nodes[node_index].mesh_index;
        if (gltf_mesh_index >= 0 && gltf_mesh_index < static_cast<int>(loaded_scene.gltf_mesh_to_mesh3d.size())) {
            const std::vector<int>& mesh3d_indices = loaded_scene.gltf_mesh_to_mesh3d[gltf_mesh_index];
            if (!mesh3d_indices.empty()) {
                vec3 combined_min = loaded_scene.meshes[mesh3d_indices[0]].bounding_box_min;
                for (size_t i = 1; i < mesh3d_indices.size(); i++) {
                    combined_min = glm::min(combined_min, loaded_scene.meshes[mesh3d_indices[i]].bounding_box_min);
                }
                return combined_min;
            }
        }
    }
    return vec3(0.0f);
}

vec3 RenderSystem::getNodeBoundingBoxMax(int node_index) const {
    if (node_index >= 0 && node_index < static_cast<int>(loaded_scene.nodes.size())) {
        int gltf_mesh_index = loaded_scene.nodes[node_index].mesh_index;
        if (gltf_mesh_index >= 0 && gltf_mesh_index < static_cast<int>(loaded_scene.gltf_mesh_to_mesh3d.size())) {
            const std::vector<int>& mesh3d_indices = loaded_scene.gltf_mesh_to_mesh3d[gltf_mesh_index];
            if (!mesh3d_indices.empty()) {
                vec3 combined_max = loaded_scene.meshes[mesh3d_indices[0]].bounding_box_max;
                for (size_t i = 1; i < mesh3d_indices.size(); i++) {
                    combined_max = glm::max(combined_max, loaded_scene.meshes[mesh3d_indices[i]].bounding_box_max);
                }
                return combined_max;
            }
        }
    }
    return vec3(0.0f);
}

vec3 RenderSystem::getPlayerBoundingBoxMin() const {
	return getNodeBoundingBoxMin(player_node_index);
}

vec3 RenderSystem::getPlayerBoundingBoxMax() const {
    return getNodeBoundingBoxMax(player_node_index);
}

bool RenderSystem::nodeHasMesh(int node_index) const {
    if (node_index >= 0 && node_index < static_cast<int>(loaded_scene.nodes.size())) {
        return loaded_scene.nodes[node_index].mesh_index >= 0;
    }
    return false;
}

std::pair<vec3, vec3> RenderSystem::getNodeBoundingBoxes(int node_index) {
    mat4 world_mat = getNodeWorldTransform(node_index);

    vec3 l_min = getNodeBoundingBoxMin(node_index);
    vec3 l_max = getNodeBoundingBoxMax(node_index);

    vec3 corners[8] = {
        l_min,
        {l_max.x, l_min.y, l_min.z},
        {l_min.x, l_max.y, l_min.z},
        {l_min.x, l_min.y, l_max.z},
        {l_max.x, l_max.y, l_min.z},
        {l_max.x, l_min.y, l_max.z},
        {l_min.x, l_max.y, l_max.z},
        l_max
    };

    vec3 world_min = vec3(world_mat * vec4(corners[0], 1.0f));
    vec3 world_max = world_min;

    for (int k = 1; k < 8; k++) {
        vec3 world_corner = vec3(world_mat * vec4(corners[k], 1.0f));
        world_min = glm::min(world_min, world_corner);
        world_max = glm::max(world_max, world_corner);
    }

	return std::pair<vec3, vec3>(world_min, world_max);
}

std::pair<vec3, vec3> RenderSystem::getPlayerBoundingBoxes() {
    return getNodeBoundingBoxes(player_node_index);
}

size_t RenderSystem::getNodeCount() const {
    return loaded_scene.nodes.size();
}

std::string RenderSystem::getNodeName(int node_index) const {
    if (node_index >= 0 && node_index < static_cast<int>(loaded_scene.nodes.size())) {
        return loaded_scene.nodes[node_index].name;
    }
    return "";
}

// this function converts 2d coordinates to a point in the world on the XZ plane (y=0), 
// by unprojecting a ray from the camera through the screen and finding where it intersects y=0
vec3 RenderSystem::screenToWorldXZ(float screen_x, float screen_y) const {
    int w, h;
    glfwGetWindowSize(window, &w, &h);

    // GLM's unProject does all the NDC  conversion and matrix inversion for you
    vec3 near_point = glm::unProject(
        vec3(screen_x, h - screen_y, 0.0f),  // screen coords (flip Y)
        camera.getViewMatrix(),
        camera.getProjectionMatrix(),
        vec4(0, 0, w, h)  // viewport
    );

    vec3 far_point = glm::unProject(
        vec3(screen_x, h - screen_y, 1.0f),
        camera.getViewMatrix(),
        camera.getProjectionMatrix(),
        vec4(0, 0, w, h)
    );

    // Ray direction
    vec3 ray_dir = glm::normalize(far_point - near_point);

    // Intersect with y=0 plane
    if (abs(ray_dir.y) < 0.0001f) {
        return vec3(near_point.x, 0.0f, near_point.z);
    }

    float t = -near_point.y / ray_dir.y;
    return near_point + t * ray_dir;
}