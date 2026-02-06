#include "components.hpp"
#include "render_system.hpp" // for gl_has_errors

#define STB_IMAGE_IMPLEMENTATION
#include "../ext/stb_image/stb_image.h"

// Assimp for 3D model loading
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

// stlib
#include <iostream>
#include <sstream>

Debug debugging;
float death_timer_counter_ms = 3000;

// Very, VERY simple OBJ loader from https://github.com/opengl-tutorials/ogl tutorial 7
// (modified to also read vertex color and omit uv and normals)
bool Mesh::loadFromOBJFile(std::string obj_path, std::vector<ColoredVertex>& out_vertices, std::vector<uint16_t>& out_vertex_indices, vec2& out_size)
{
	// disable warnings about fscanf and fopen on Windows
#ifdef _MSC_VER
#pragma warning(disable:4996)
#endif

	printf("Loading OBJ file %s...\n", obj_path.c_str());
	// Note, normal and UV indices are not loaded/used, but code is commented to do so
	std::vector<uint16_t> out_uv_indices, out_normal_indices;
	std::vector<glm::vec2> out_uvs;
	std::vector<glm::vec3> out_normals;

	FILE* file = fopen(obj_path.c_str(), "r");
	if (file == NULL) {
		printf("Impossible to open the file ! Are you in the right path ? See Tutorial 1 for details\n");
		getchar();
		return false;
	}

	while (1) {
		char lineHeader[128];
		// read the first word of the line
		int res = fscanf(file, "%s", lineHeader);
		if (res == EOF)
			break; // EOF = End Of File. Quit the loop.

		if (strcmp(lineHeader, "v") == 0) {
			ColoredVertex vertex;
			int matches = fscanf(file, "%f %f %f %f %f %f\n", &vertex.position.x, &vertex.position.y, &vertex.position.z,
				&vertex.color.x, &vertex.color.y, &vertex.color.z);
			if (matches == 3)
				vertex.color = { 1,1,1 };
			out_vertices.push_back(vertex);
		}
		else if (strcmp(lineHeader, "vt") == 0) {
			glm::vec2 uv;
			fscanf(file, "%f %f\n", &uv.x, &uv.y);
			uv.y = -uv.y; // Invert V coordinate since we will only use DDS texture, which are inverted. Remove if you want to use TGA or BMP loaders.
			out_uvs.push_back(uv);
		}
		else if (strcmp(lineHeader, "vn") == 0) {
			glm::vec3 normal;
			fscanf(file, "%f %f %f\n", &normal.x, &normal.y, &normal.z);
			out_normals.push_back(normal);
		}
		else if (strcmp(lineHeader, "f") == 0) {
			std::string vertex1, vertex2, vertex3;
			unsigned int vertexIndex[3], normalIndex[3], uvIndex[3];

			int matches = fscanf(file, "%d %d %d\n", &vertexIndex[0], &vertexIndex[1], &vertexIndex[2]);
			if (matches == 1) // try again
			{
				// Note first vertex index is already consumed by the first fscanf call (match ==1) since it aborts on the first error
				matches = fscanf(file, "//%d %d//%d %d//%d\n", &normalIndex[0], &vertexIndex[1], &normalIndex[1], &vertexIndex[2], &normalIndex[2]);
				if (matches != 5) // try again
				{
					matches = fscanf(file, "%d/%d %d/%d/%d %d/%d/%d\n", &uvIndex[0], &normalIndex[0], &vertexIndex[1], &uvIndex[1], &normalIndex[1], &vertexIndex[2], &uvIndex[2], &normalIndex[2]);
					if (matches != 8)
					{
						printf("File can't be read by our simple parser :-( Try exporting with other options\n");
						fclose(file);
						return false;
					}
				}
			}

			// -1 since .obj starts counting at 1 and OpenGL starts at 0
			out_vertex_indices.push_back((uint16_t)vertexIndex[0] - 1);
			out_vertex_indices.push_back((uint16_t)vertexIndex[1] - 1);
			out_vertex_indices.push_back((uint16_t)vertexIndex[2] - 1);
			//out_uv_indices.push_back(uvIndex[0] - 1);
			//out_uv_indices.push_back(uvIndex[1] - 1);
			//out_uv_indices.push_back(uvIndex[2] - 1);
			out_normal_indices.push_back((uint16_t)normalIndex[0] - 1);
			out_normal_indices.push_back((uint16_t)normalIndex[1] - 1);
			out_normal_indices.push_back((uint16_t)normalIndex[2] - 1);
		}
		else {
			// Probably a comment, eat up the rest of the line
			char stupidBuffer[1000];
			fgets(stupidBuffer, 1000, file);
		}
	}
	fclose(file);

	// Compute bounds of the mesh
	vec3 max_position = { -99999,-99999,-99999 };
	vec3 min_position = { 99999,99999,99999 };
	for (ColoredVertex& pos : out_vertices)
	{
		max_position = glm::max(max_position, pos.position);
		min_position = glm::min(min_position, pos.position);
	}
	if(abs(max_position.z - min_position.z)<0.001)
		max_position.z = min_position.z+1;

	vec3 size3d = max_position - min_position;
	out_size = size3d;

	for (ColoredVertex& pos : out_vertices)
		pos.position = ((pos.position - min_position) / size3d) - vec3(0.5f, 0.5f, 0.5f);

	return true;
}

static vec3 assignNaturalColor(const std::string& name)
{
	std::string name_lower = name;
	for (char& c : name_lower) c = tolower(c);
	
	if (name_lower.find("bush") != std::string::npos) {
		return vec3(0.25f, 0.55f, 0.2f);
	} else if (name_lower.find("tree") != std::string::npos) {
		if (name_lower.find("_01") != std::string::npos || 
		    name_lower.find("mat_01") != std::string::npos ||
		    name_lower.find("bark") != std::string::npos) {
			return vec3(0.35f, 0.22f, 0.12f);
		} else {
			return vec3(0.2f, 0.55f, 0.2f);
		}
	} else if (name_lower.find("grass") != std::string::npos) {
		return vec3(0.3f, 0.6f, 0.25f);
	} else if (name_lower.find("stump") != std::string::npos) {
		return vec3(0.4f, 0.28f, 0.15f);
	} else if (name_lower.find("default") != std::string::npos ||
	           name_lower.find("metal") != std::string::npos ||
	           name_lower.find("steel") != std::string::npos ||
	           name_lower.find("iron") != std::string::npos) {
		// Metallic silver color for blades, metal parts
		return vec3(0.7f, 0.7f, 0.75f);
	}
	
	return vec3(0.5f, 0.5f, 0.5f); // default gray
}

// 3D model loader
bool Mesh3D::loadFromOBJFile(std::string obj_path, std::string mtl_path,
                              std::vector<Vertex3D>& out_vertices,
                              std::vector<uint16_t>& out_vertex_indices,
                              vec3& out_size)
{
	Assimp::Importer importer;
	
	const aiScene* scene = importer.ReadFile(obj_path,
		aiProcess_Triangulate |
		aiProcess_GenSmoothNormals |
		aiProcess_JoinIdenticalVertices | 
		aiProcess_FlipUVs);              

	if (!scene || scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE || !scene->mRootNode) {
		printf("Assimp Error: %s\n", importer.GetErrorString());
		return false;
	}

	// Process all meshes in the scene
	vec3 min_position = vec3(99999);
	vec3 max_position = vec3(-99999);
	
	for (unsigned int m = 0; m < scene->mNumMeshes; m++) {
		aiMesh* mesh = scene->mMeshes[m];
		
		// Track the vertex offset for this mesh's indices
		uint16_t vertex_offset = (uint16_t)out_vertices.size();
		
		// Get material color for this mesh
		vec3 mesh_color = vec3(0.5f, 0.5f, 0.5f); // Default gray
		
		if (mesh->mMaterialIndex >= 0) {
			aiMaterial* material = scene->mMaterials[mesh->mMaterialIndex];
			aiString mat_name;
			material->Get(AI_MATKEY_NAME, mat_name);
			
			printf("  Mesh %u: material '%s'\n", m, mat_name.C_Str());
			
			// First try to use natural color assignment
			mesh_color = assignNaturalColor(std::string(mat_name.C_Str()));
			
			// Check if material has a diffuse color
			aiColor3D diffuse_color;
			if (material->Get(AI_MATKEY_COLOR_DIFFUSE, diffuse_color) == AI_SUCCESS) {
				printf("    Diffuse color: (%.2f, %.2f, %.2f)\n", diffuse_color.r, diffuse_color.g, diffuse_color.b);
				// Only use the material color if it's not grayscale (foliage pack uses grayscale)
				float diff = abs(diffuse_color.r - diffuse_color.g) + abs(diffuse_color.g - diffuse_color.b);
				if (diff > 0.05f) {
					mesh_color = vec3(diffuse_color.r, diffuse_color.g, diffuse_color.b);
				}
			}
			
			// Also try base color (for PBR/GLTF materials)
			aiColor4D base_color;
			if (material->Get(AI_MATKEY_BASE_COLOR, base_color) == AI_SUCCESS) {
				printf("    Base color: (%.2f, %.2f, %.2f, %.2f)\n", base_color.r, base_color.g, base_color.b, base_color.a);
				mesh_color = vec3(base_color.r, base_color.g, base_color.b);
			}
		}
		
		// Process vertices
		for (unsigned int i = 0; i < mesh->mNumVertices; i++) {
			Vertex3D vertex;
			
			// Position
			vertex.position = vec3(mesh->mVertices[i].x, mesh->mVertices[i].y, mesh->mVertices[i].z);
			
			// Normal
			if (mesh->HasNormals()) {
				vertex.normal = vec3(mesh->mNormals[i].x, mesh->mNormals[i].y, mesh->mNormals[i].z);
			} else {
				vertex.normal = vec3(0, 1, 0); // Default up
			}
			
			// Color
			vertex.color = mesh_color;
			
			// Update bounds
			min_position = glm::min(min_position, vertex.position);
			max_position = glm::max(max_position, vertex.position);
			
			out_vertices.push_back(vertex);
		}
		
		// Process indices (with offset for multiple meshes)
		for (unsigned int i = 0; i < mesh->mNumFaces; i++) {
			aiFace face = mesh->mFaces[i];
			for (unsigned int j = 0; j < face.mNumIndices; j++) {
				out_vertex_indices.push_back(vertex_offset + (uint16_t)face.mIndices[j]);
			}
		}
	}
	
	// Compute size
	out_size = max_position - min_position;
	
	// Normalize the mesh: center it and scale to reasonable size if it's too large
	float max_dim = glm::max(out_size.x, glm::max(out_size.y, out_size.z));
	if (max_dim > 100.f) {
		// Center the mesh at origin
		vec3 center = (min_position + max_position) * 0.5f;
		// Scale to fit in a ~10 unit box
		float scale_factor = 10.f / max_dim;
		
		for (auto& vertex : out_vertices) {
			vertex.position = (vertex.position - center) * scale_factor;
		}
		
		// Update size
		out_size *= scale_factor;
		printf("Normalized large mesh: centered and scaled by %.6f\n", scale_factor);
	}
	
	printf("Loaded %zu vertices, %zu indices from %u meshes, size: (%.2f, %.2f, %.2f)\n",
		out_vertices.size(), out_vertex_indices.size(), scene->mNumMeshes,
		out_size.x, out_size.y, out_size.z);

	return true;
}

