#define TINYGLTF_IMPLEMENTATION
#define TINYGLTF_NO_INCLUDE_STB_IMAGE
#define TINYGLTF_NO_INCLUDE_STB_IMAGE_WRITE
#define TINYGLTF_NO_STB_IMAGE_WRITE

#include "stb_image.h"

#include "tiny_gltf.h"

#include "gltf_loader.hpp"
#include <iostream>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/quaternion.hpp>

namespace gltf {

// helper to extract a mat4 from a glTF node
static mat4 getNodeTransform(const tinygltf::Node& node) {
    mat4 transform(1.0f);
    
    if (node.matrix.size() == 16) {
        transform = glm::make_mat4(node.matrix.data());
    } else {
        vec3 translation(0.0f);
        quat rotation(1.0f, 0.0f, 0.0f, 0.0f); // w, x, y, z
        vec3 scale(1.0f);
        
        if (node.translation.size() == 3) {
            translation = vec3(node.translation[0], node.translation[1], node.translation[2]);
        }
        if (node.rotation.size() == 4) {
            rotation = quat((float)node.rotation[3], (float)node.rotation[0], 
                           (float)node.rotation[1], (float)node.rotation[2]);
        }
        if (node.scale.size() == 3) {
            scale = vec3(node.scale[0], node.scale[1], node.scale[2]);
        }
        
        mat4 T = glm::translate(mat4(1.0f), translation);
        mat4 R = glm::mat4_cast(rotation);
        mat4 S = glm::scale(mat4(1.0f), scale);
        
        transform = T * R * S;
    }
    
    return transform;
}

// helper to get accessor data pointer and stride
template<typename T>
static const T* getAccessorData(const tinygltf::Model& model, int accessorIndex, size_t& count) {
    if (accessorIndex < 0) {
        count = 0;
        return nullptr;
    }
    
    const tinygltf::Accessor& accessor = model.accessors[accessorIndex];
    const tinygltf::BufferView& bufferView = model.bufferViews[accessor.bufferView];
    const tinygltf::Buffer& buffer = model.buffers[bufferView.buffer];
    
    count = accessor.count;
    return reinterpret_cast<const T*>(&buffer.data[bufferView.byteOffset + accessor.byteOffset]);
}

// process a single mesh primitive
static bool processPrimitive(const tinygltf::Model& model, 
                             const tinygltf::Primitive& primitive,
                             Mesh3D& outMesh,
                             int& out_texture_index) {
    // Extract material color and texture from glTF
    vec3 material_color = vec3(0.8f, 0.8f, 0.8f);
    out_texture_index = -1;
    
    if (primitive.material >= 0 && primitive.material < (int)model.materials.size()) {
        const tinygltf::Material& mat = model.materials[primitive.material];
        const auto& pbr = mat.pbrMetallicRoughness;
        if (pbr.baseColorFactor.size() >= 3) {
            material_color = vec3(
                (float)pbr.baseColorFactor[0],
                (float)pbr.baseColorFactor[1],
                (float)pbr.baseColorFactor[2]
            );
        }
        if (pbr.baseColorTexture.index >= 0) {
            out_texture_index = pbr.baseColorTexture.index;
            std::cout << "  Material '" << mat.name << "' has texture index: " << out_texture_index << std::endl;
        } else {
            std::cout << "  Material '" << mat.name << "' color: (" 
                      << material_color.r << ", " << material_color.g << ", " << material_color.b << ")" << std::endl;
        }
    } else {
        std::cout << "  No material assigned, using default gray" << std::endl;
    }
    
    auto posIt = primitive.attributes.find("POSITION");
    if (posIt == primitive.attributes.end()) {
        std::cerr << "Mesh primitive missing POSITION attribute" << std::endl;
        return false;
    }
    
    size_t vertexCount;
    const float* positions = getAccessorData<float>(model, posIt->second, vertexCount);
    if (!positions) {
        std::cerr << "Failed to get position data" << std::endl;
        return false;
    }
    
    size_t normalCount = 0;
    const float* normals = nullptr;
    auto normIt = primitive.attributes.find("NORMAL");
    if (normIt != primitive.attributes.end()) {
        normals = getAccessorData<float>(model, normIt->second, normalCount);
        std::cout << "  Has normals: " << (normals ? "YES" : "NO") << " (" << normalCount << " normals)" << std::endl;
    } else {
        std::cout << "  Has normals: NO (using default up)" << std::endl;
    }
    
    // Check for per-vertex colors in glTF
    size_t colorCount;
    const float* colors = nullptr;
    auto colorIt = primitive.attributes.find("COLOR_0");
    if (colorIt != primitive.attributes.end()) {
        colors = getAccessorData<float>(model, colorIt->second, colorCount);
    }
    
    // Check for texture coordinates
    size_t uvCount = 0;
    const float* uvs = nullptr;
    auto uvIt = primitive.attributes.find("TEXCOORD_0");
    if (uvIt != primitive.attributes.end()) {
        uvs = getAccessorData<float>(model, uvIt->second, uvCount);
        std::cout << "  Has UVs: YES (" << uvCount << " coords)" << std::endl;
    }
    
    outMesh.vertices.resize(vertexCount);
    
    // fill vertex data
    for (size_t i = 0; i < vertexCount; i++) {
        Vertex3D& v = outMesh.vertices[i];
        
        v.position = vec3(positions[i * 3], positions[i * 3 + 1], positions[i * 3 + 2]);
        
        if (normals) {
            v.normal = vec3(normals[i * 3], normals[i * 3 + 1], normals[i * 3 + 2]);
        } else {
            v.normal = vec3(0.0f, 1.0f, 0.0f);
        }
        
        // Use per-vertex color if available, otherwise use material color
        if (colors) {
            v.color = vec3(colors[i * 3], colors[i * 3 + 1], colors[i * 3 + 2]);
        } else {
            v.color = material_color;
        }
        
        // UV coordinates
        if (uvs) {
            v.texcoord = vec2(uvs[i * 2], uvs[i * 2 + 1]);
        } else {
            v.texcoord = vec2(0.0f);
        }
        
        // update bounding box
        if (i == 0) {
            outMesh.bounding_box_min = v.position;
            outMesh.bounding_box_max = v.position;
        } else {
            outMesh.bounding_box_min = glm::min(outMesh.bounding_box_min, v.position);
            outMesh.bounding_box_max = glm::max(outMesh.bounding_box_max, v.position);
        }
    }
    
    // Get indices
    if (primitive.indices >= 0) {
        const tinygltf::Accessor& accessor = model.accessors[primitive.indices];
        const tinygltf::BufferView& bufferView = model.bufferViews[accessor.bufferView];
        const tinygltf::Buffer& buffer = model.buffers[bufferView.buffer];
        
        outMesh.indices.resize(accessor.count);
        
        const void* dataPtr = &buffer.data[bufferView.byteOffset + accessor.byteOffset];
        
        // Handle different index types
        switch (accessor.componentType) {
            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: {
                const uint16_t* indices = static_cast<const uint16_t*>(dataPtr);
                for (size_t i = 0; i < accessor.count; i++) {
                    outMesh.indices[i] = indices[i];
                }
                break;
            }
            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT: {
                const uint32_t* indices = static_cast<const uint32_t*>(dataPtr);
                for (size_t i = 0; i < accessor.count; i++) {
                    outMesh.indices[i] = indices[i];
                }
                break;
            }
            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE: {
                const uint8_t* indices = static_cast<const uint8_t*>(dataPtr);
                for (size_t i = 0; i < accessor.count; i++) {
                    outMesh.indices[i] = indices[i];
                }
                break;
            }
            default:
                std::cerr << "Unsupported index component type: " << accessor.componentType << std::endl;
                return false;
        }
    } else {
        outMesh.indices.resize(vertexCount);
        for (size_t i = 0; i < vertexCount; i++) {
            outMesh.indices[i] = static_cast<uint32_t>(i);
        }
    }
    
    return true;
}

// recursively compute world transforms for all nodes
static void computeWorldTransforms(Scene3D& scene, int nodeIndex, const mat4& parentTransform) {
    SceneNode& node = scene.nodes[nodeIndex];
    node.world_transform = parentTransform * node.local_transform;
    
    for (int childIndex : node.children) {
        computeWorldTransforms(scene, childIndex, node.world_transform);
    }
}

bool loadScene(const std::string& filepath, Scene3D& out_scene) {
    tinygltf::TinyGLTF loader;
    tinygltf::Model model;
    std::string err;
    std::string warn;
    
    bool success = false;
    
    if (filepath.length() >= 4 && filepath.substr(filepath.length() - 4) == ".glb") {
        success = loader.LoadBinaryFromFile(&model, &err, &warn, filepath);
    } else {
        success = loader.LoadASCIIFromFile(&model, &err, &warn, filepath);
    }
    
    if (!warn.empty()) {
        std::cout << "glTF Warning: " << warn << std::endl;
    }
    
    if (!err.empty()) {
        std::cerr << "glTF Error: " << err << std::endl;
    }
    
    if (!success) {
        std::cerr << "Failed to load glTF file: " << filepath << std::endl;
        return false;
    }
    
    std::cout << "Loading glTF scene: " << filepath << std::endl;
    std::cout << "  Meshes: " << model.meshes.size() << std::endl;
    std::cout << "  Nodes: " << model.nodes.size() << std::endl;
    
    out_scene = Scene3D();
    
    // Load textures from glTF
    std::cout << "  Textures: " << model.textures.size() << std::endl;
    for (size_t texIdx = 0; texIdx < model.textures.size(); texIdx++) {
        const tinygltf::Texture& tex = model.textures[texIdx];
        if (tex.source >= 0 && tex.source < (int)model.images.size()) {
            const tinygltf::Image& img = model.images[tex.source];
            Texture3D texture;
            texture.width = img.width;
            texture.height = img.height;
            texture.channels = img.component;
            texture.data = img.image;
            out_scene.textures.push_back(std::move(texture));
            std::cout << "    Loaded texture " << texIdx << ": " << img.width << "x" << img.height 
                      << " (" << img.component << " channels)" << std::endl;
        }
    }
    
    // Initialize the mapping array
    out_scene.gltf_mesh_to_mesh3d.resize(model.meshes.size());
    
    for (size_t meshIdx = 0; meshIdx < model.meshes.size(); meshIdx++) {
        const tinygltf::Mesh& gltfMesh = model.meshes[meshIdx];
        
        for (size_t primIdx = 0; primIdx < gltfMesh.primitives.size(); primIdx++) {
            Mesh3D mesh;
            mesh.name = gltfMesh.name;
            if (gltfMesh.primitives.size() > 1) {
                mesh.name += "_prim" + std::to_string(primIdx);
            }
            
            int tex_index = -1;
            if (processPrimitive(model, gltfMesh.primitives[primIdx], mesh, tex_index)) {
                mesh.texture_index = tex_index;
                std::cout << "  Loaded mesh: " << mesh.name 
                          << " (" << mesh.vertices.size() << " vertices, " 
                          << mesh.indices.size() << " indices)"
                          << (tex_index >= 0 ? " [textured]" : "") << std::endl;
                int mesh3d_index = static_cast<int>(out_scene.meshes.size());
                out_scene.gltf_mesh_to_mesh3d[meshIdx].push_back(mesh3d_index);
                out_scene.meshes.push_back(std::move(mesh));
            }
        }
    }
    
    out_scene.nodes.resize(model.nodes.size());
    for (size_t nodeIdx = 0; nodeIdx < model.nodes.size(); nodeIdx++) {
        const tinygltf::Node& gltfNode = model.nodes[nodeIdx];
        SceneNode& sceneNode = out_scene.nodes[nodeIdx];
        
        sceneNode.name = gltfNode.name;
        sceneNode.local_transform = getNodeTransform(gltfNode);
        sceneNode.mesh_index = gltfNode.mesh;
        
        for (int child : gltfNode.children) {
            sceneNode.children.push_back(child);
            out_scene.nodes[child].parent = static_cast<int>(nodeIdx);
        }
    }
    
    for (size_t i = 0; i < out_scene.nodes.size(); i++) {
        if (out_scene.nodes[i].parent == -1) {
            out_scene.root_nodes.push_back(static_cast<int>(i));
        }
    }
    
    for (int rootIdx : out_scene.root_nodes) {
        computeWorldTransforms(out_scene, rootIdx, mat4(1.0f));
    }
    
    std::cout << "  Root nodes: " << out_scene.root_nodes.size() << std::endl;
    
    // Debug: Print node transforms including scale
    for (size_t i = 0; i < out_scene.nodes.size(); i++) {
        const SceneNode& node = out_scene.nodes[i];
        vec3 pos = vec3(node.world_transform[3]);
        // Extract scale from the transform matrix
        vec3 scale = vec3(
            glm::length(vec3(node.world_transform[0])),
            glm::length(vec3(node.world_transform[1])),
            glm::length(vec3(node.world_transform[2]))
        );
        std::cout << "  Node '" << node.name << "' mesh_idx=" << node.mesh_index
                  << " pos: (" << pos.x << ", " << pos.y << ", " << pos.z << ")"
                  << " scale: (" << scale.x << ", " << scale.y << ", " << scale.z << ")" << std::endl;
    }
    
    return true;
}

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
