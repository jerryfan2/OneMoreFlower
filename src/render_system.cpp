
#include <SDL.h>
#include <glm/trigonometric.hpp>
#include <iostream>

// internal
#include "render_system.hpp"
#include "tinyECS/registry.hpp"
#include "gltf_loader.hpp"

void RenderSystem::drawTexturedMesh(Entity entity,
									const mat3 &projection)
{
	Motion &motion = registry.motions.get(entity);
	// Transformation code, see Rendering and Transformation in the template
	// specification for more info Incrementally updates transformation matrix,
	// thus ORDER IS IMPORTANT
	Transform transform;
	transform.translate(motion.position);
	transform.scale(motion.scale);
	transform.rotate(radians(motion.angle));

	assert(registry.renderRequests.has(entity));
	const RenderRequest &render_request = registry.renderRequests.get(entity);

	const GLuint used_effect_enum = (GLuint)render_request.used_effect;
	assert(used_effect_enum != (GLuint)EFFECT_ASSET_ID::EFFECT_COUNT);
	const GLuint program = (GLuint)effects[used_effect_enum];

	// Setting shaders
	glUseProgram(program);
	gl_has_errors();

	assert(render_request.used_geometry != GEOMETRY_BUFFER_ID::GEOMETRY_COUNT);
	const GLuint vbo = vertex_buffers[(GLuint)render_request.used_geometry];
	const GLuint ibo = index_buffers[(GLuint)render_request.used_geometry];

	// Setting vertex and index buffers
	glBindBuffer(GL_ARRAY_BUFFER, vbo);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
	gl_has_errors();

	// texture-mapped entities - use data location as in the vertex buffer
	if (render_request.used_effect == EFFECT_ASSET_ID::TEXTURED)
	{
		GLint in_position_loc = glGetAttribLocation(program, "in_position");
		GLint in_texcoord_loc = glGetAttribLocation(program, "in_texcoord");
		gl_has_errors();
		assert(in_texcoord_loc >= 0);

		glEnableVertexAttribArray(in_position_loc);
		glVertexAttribPointer(in_position_loc, 3, GL_FLOAT, GL_FALSE,
							  sizeof(TexturedVertex), (void *)0);
		gl_has_errors();

		glEnableVertexAttribArray(in_texcoord_loc);
		glVertexAttribPointer(
			in_texcoord_loc, 2, GL_FLOAT, GL_FALSE, sizeof(TexturedVertex),
			(void *)sizeof(
				vec3)); // note the stride to skip the preceeding vertex position

		// Enabling and binding texture to slot 0
		glActiveTexture(GL_TEXTURE0);
		gl_has_errors();

		assert(registry.renderRequests.has(entity));
		GLuint texture_id =
			texture_gl_handles[(GLuint)registry.renderRequests.get(entity).used_texture];

		glBindTexture(GL_TEXTURE_2D, texture_id);
		gl_has_errors();
	}
	// .obj entities
	else if (render_request.used_effect == EFFECT_ASSET_ID::CHICKEN || render_request.used_effect == EFFECT_ASSET_ID::EGG)
	{
		GLint in_position_loc = glGetAttribLocation(program, "in_position");
		GLint in_color_loc = glGetAttribLocation(program, "in_color");
		gl_has_errors();

		glEnableVertexAttribArray(in_position_loc);
		glVertexAttribPointer(in_position_loc, 3, GL_FLOAT, GL_FALSE,
							  sizeof(ColoredVertex), (void *)0);
		gl_has_errors();

		glEnableVertexAttribArray(in_color_loc);
		glVertexAttribPointer(in_color_loc, 3, GL_FLOAT, GL_FALSE,
							  sizeof(ColoredVertex), (void *)sizeof(vec3));
		gl_has_errors();
	}
	else
	{
		assert(false && "Type of render request not supported");
	}

	// Getting uniform locations for glUniform* calls
	GLint color_uloc = glGetUniformLocation(program, "fcolor");
	const vec3 color = registry.colors.has(entity) ? registry.colors.get(entity) : vec3(1);
	glUniform3fv(color_uloc, 1, (float *)&color);
	gl_has_errors();

	// Get number of indices from index buffer, which has elements uint16_t
	GLint size = 0;
	glGetBufferParameteriv(GL_ELEMENT_ARRAY_BUFFER, GL_BUFFER_SIZE, &size);
	gl_has_errors();

	GLsizei num_indices = size / sizeof(uint16_t);
	// GLsizei num_triangles = num_indices / 3;

	GLint currProgram;
	glGetIntegerv(GL_CURRENT_PROGRAM, &currProgram);
	// Setting uniform values to the currently bound program
	GLuint transform_loc = glGetUniformLocation(currProgram, "transform");
	glUniformMatrix3fv(transform_loc, 1, GL_FALSE, (float *)&transform.mat);
	gl_has_errors();

	GLuint projection_loc = glGetUniformLocation(currProgram, "projection");
	glUniformMatrix3fv(projection_loc, 1, GL_FALSE, (float *)&projection);
	gl_has_errors();

	// Drawing of num_indices/3 triangles specified in the index buffer
	glDrawElements(GL_TRIANGLES, num_indices, GL_UNSIGNED_SHORT, nullptr);
	gl_has_errors();
}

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

	// Disable depth for 2D overlay rendering
	glDisable(GL_DEPTH_TEST);

	// Rebind default VAO for 2D rendering (reset to state expected by 2D code)
	glBindVertexArray(default_vao);
	gl_has_errors();

	mat3 projection_2D = createProjectionMatrix();

	// draw all entities with a render request to the frame buffer
	for (Entity entity : registry.renderRequests.entities)
	{
		// filter to entities that have a motion component
		if (registry.motions.has(entity)) {
			// Note, its not very efficient to access elements indirectly via the entity
			// albeit iterating through all Sprites in sequence. A good point to optimize
			drawTexturedMesh(entity, projection_2D);
		}
	}

	// draw framebuffer to screen
	// adding "vignette" effect when applied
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
    
    std::cout << "Scene meshes bounding boxes:" << std::endl;
    for (size_t i = 0; i < loaded_scene.meshes.size(); i++) {
        const Mesh3D& mesh = loaded_scene.meshes[i];
        std::cout << "  " << mesh.name << ": min(" 
                  << mesh.bounding_box_min.x << ", " << mesh.bounding_box_min.y << ", " << mesh.bounding_box_min.z 
                  << ") max(" 
                  << mesh.bounding_box_max.x << ", " << mesh.bounding_box_max.y << ", " << mesh.bounding_box_max.z 
                  << ")" << std::endl;
    }
    
    updateCameraTarget();
    
    vec3 cam_pos = camera.getPosition();
    std::cout << "Camera: pos(" << cam_pos.x << ", " << cam_pos.y << ", " << cam_pos.z 
              << ") target(" << camera.target.x << ", " << camera.target.y << ", " << camera.target.z 
              << ") ortho_size=" << camera.ortho_size << std::endl;
    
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
        
        glBindVertexArray(0);
    }
    
    gl_has_errors();
    std::cout << "Initialized " << loaded_scene.meshes.size() << " 3D mesh buffers" << std::endl;
}

void RenderSystem::draw3DScene(const mat4& viewProjection) {
    if (!scene_loaded) return;
    
    GLuint program = effects[(GLuint)EFFECT_ASSET_ID::MESH3D];
    glUseProgram(program);
    gl_has_errors();
    
    // Disable backface culling to render both sides of faces
    glDisable(GL_CULL_FACE);
    
    // Get uniform locations
    GLint model_loc = glGetUniformLocation(program, "model");
    GLint vp_loc = glGetUniformLocation(program, "view_projection");
    GLint light_dir_loc = glGetUniformLocation(program, "light_direction");
    GLint light_color_loc = glGetUniformLocation(program, "light_color");
    GLint ambient_loc = glGetUniformLocation(program, "ambient_color");
    
    // Set view-projection matrix (same for all meshes)
    glUniformMatrix4fv(vp_loc, 1, GL_FALSE, glm::value_ptr(viewProjection));
    
    // Set lighting uniforms
    vec3 light_direction = glm::normalize(vec3(0.5f, 1.0f, 0.3f));
    vec3 light_color = vec3(1.0f, 0.95f, 0.9f);
    vec3 ambient_color = vec3(0.3f, 0.35f, 0.4f);
    glUniform3fv(light_dir_loc, 1, glm::value_ptr(light_direction));
    glUniform3fv(light_color_loc, 1, glm::value_ptr(light_color));
    glUniform3fv(ambient_loc, 1, glm::value_ptr(ambient_color));
    gl_has_errors();
    
    // Iterate through all nodes and draw their meshes with proper transforms
    for (size_t nodeIdx = 0; nodeIdx < loaded_scene.nodes.size(); nodeIdx++) {
        const SceneNode& node = loaded_scene.nodes[nodeIdx];
        
        // Skip nodes without meshes
        if (node.mesh_index < 0) continue;
        
        // Get all Mesh3D entries for this glTF mesh
        const std::vector<int>& mesh3d_indices = loaded_scene.gltf_mesh_to_mesh3d[node.mesh_index];
        
        for (int mesh3d_idx : mesh3d_indices) {
            // Apply the node's world transform
            glUniformMatrix4fv(model_loc, 1, GL_FALSE, glm::value_ptr(node.world_transform));
            gl_has_errors();
            
            // Draw the mesh (color comes from vertex attribute now)
            glBindVertexArray(scene_vaos[mesh3d_idx]);
            glDrawElements(GL_TRIANGLES, 
                          static_cast<GLsizei>(loaded_scene.meshes[mesh3d_idx].indices.size()),
                          GL_UNSIGNED_INT, 
                          nullptr);
            gl_has_errors();
        }
    }
    
    glBindVertexArray(0);
}

vec3 RenderSystem::getPlayerPosition() const {
    for (size_t i = 0; i < loaded_scene.nodes.size(); i++) {
        const SceneNode& node = loaded_scene.nodes[i];
        
        std::string name_lower = node.name;
        for (char& c : name_lower) c = tolower(c);
        
        if (name_lower.find("player") != std::string::npos) {
            std::cout << "Found player at node '" << node.name << "'" << std::endl;
            return vec3(node.world_transform[3]);
        }
    }
    
    std::cout << "Player not found in scene" << std::endl;
    return vec3(0.0f);
}

void RenderSystem::updateCameraTarget() {
    vec3 player_pos = getPlayerPosition();
    camera.setTarget(vec3(player_pos.x, 0.5f, player_pos.z));
}
