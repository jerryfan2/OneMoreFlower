#pragma once

#include "tinyECS/components.hpp"
#include <string>
#include <vector>
#include <glm/glm.hpp>

namespace gltf {

// Load a glTF/GLB file and return a Scene3D structure
// Returns true on success, false on failure
bool loadScene(const std::string& filepath, Scene3D& out_scene);

// Test that tinygltf is properly linked
bool test_tinygltf_available();

} // namespace gltf
