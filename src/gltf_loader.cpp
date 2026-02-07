#include "gltf_loader.hpp"
#include <iostream>

namespace gltf {

bool test_tinygltf_available() {
    // Simple test - create a tinygltf loader instance
    tinygltf::TinyGLTF loader;
    tinygltf::Model model;
    std::string err;
    std::string warn;
    
    // Just verify we can instantiate the loader
    std::cout << "tinygltf is available and linked correctly!" << std::endl;
    return true;
}

} // namespace gltf
