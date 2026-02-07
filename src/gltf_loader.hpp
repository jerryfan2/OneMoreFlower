#pragma once

// Configuration for tinygltf
// STB_IMAGE_IMPLEMENTATION is already defined in components.cpp, so we just tell
// tinygltf to not include its own copy and not to re-implement it
#define TINYGLTF_IMPLEMENTATION
#define TINYGLTF_NO_INCLUDE_STB_IMAGE
#define TINYGLTF_NO_INCLUDE_STB_IMAGE_WRITE
#define TINYGLTF_NO_STB_IMAGE_WRITE

// Include stb_image first (already available in ext/, implementation in components.cpp)
#include "stb_image.h"

// Include tinygltf
#include "tiny_gltf.h"

#include <string>
#include <vector>
#include <glm/glm.hpp>

// Forward declaration - will be expanded in later commits
namespace gltf {

// Test that tinygltf is properly linked
bool test_tinygltf_available();

} // namespace gltf
