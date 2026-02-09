// internal
#include "physics_system.hpp"
#include "tinyECS/registry.hpp"

#include <glm/glm.hpp>
#include <iostream>
#include <utility>

void PhysicsSystem::init(RenderSystem* renderer_arg) {
    this->renderer = renderer_arg;
}

void PhysicsSystem::resolve_collision(Motion& m1, Motion& m2, float ox, float oy, float oz) {
    // Find the axis of least penetration
    if (ox < oy && ox < oz) {
		m1.position.x -= (m1.velocity.x > 0) ? ox : -ox;
        m1.velocity.x = 0;
    } else if (oy < oz) {
        m1.position.y -= (m1.velocity.y > 0) ? oy : -oy;
        m1.velocity.y = 0;
    } else {
        m1.position.z -= (m1.velocity.z > 0) ? oz : -oz;
        m1.velocity.z = 0;
    }
}

void PhysicsSystem::step(float elapsed_ms) {
  float dt = elapsed_ms / 1000.f;
  for (uint i = 0; i < registry.motions.size(); i++) {
    Motion& motion = registry.motions.components[i];
	Entity entity = registry.motions.entities[i];

    if (registry.players.has(entity)) {
		float vel_magnitude = glm::length(motion.velocity);
        if (vel_magnitude > 0.f) {
            motion.velocity = glm::normalize(motion.velocity) * motion.speed;
        }
    }

    motion.position += motion.velocity * dt;

    if (!registry.collidables.has(entity)) continue;
	// Only check collisions for player entities for now
	if (!registry.players.has(entity)) continue;
	Collidable& collidable = registry.collidables.get(entity);

    std::pair<vec3, vec3> bounding_boxes = renderer->getPlayerBoundingBoxes();
    collidable.bounding_box_min = bounding_boxes.first;
    collidable.bounding_box_max = bounding_boxes.second;

	for (uint j = 0; j < registry.collidables.size(); j++) {
      Entity other_entity = registry.collidables.entities[j];
      if (entity == other_entity) {
        continue;
      }

      Collidable& other_collidable = registry.collidables.components[j];
      if (registry.motions.has(other_entity)) {
        Motion& other_motion = registry.motions.get(other_entity);

        vec3 min_a = collidable.bounding_box_min;
        vec3 max_a = collidable.bounding_box_max;
        vec3 min_b = other_collidable.bounding_box_min;
        vec3 max_b = other_collidable.bounding_box_max;

        bool overlap_x = !(max_a.x < min_b.x || max_b.x < min_a.x);
        bool overlap_y = !(max_a.y < min_b.y || max_b.y < min_a.y);
        bool overlap_z = !(max_a.z < min_b.z || max_b.z < min_a.z);

        if (overlap_x && overlap_y && overlap_z) {
          float ox = std::min(max_a.x, max_b.x) - std::max(min_a.x, min_b.x);
          float oy = std::min(max_a.y, max_b.y) - std::max(min_a.y, min_b.y);
          float oz = std::min(max_a.z, max_b.z) - std::max(min_a.z, min_b.z);

		  std::cout << "Collision detected between entity " << entity << " and entity " << other_entity << std::endl;
          // first collision object needs to be resolved rather than the second one, as that is the one that attempts to move
	      resolve_collision(motion, other_motion, ox, oy, oz);

          std::pair<vec3, vec3> bounding_boxes = renderer->getPlayerBoundingBoxes();
          collidable.bounding_box_min = bounding_boxes.first;
          collidable.bounding_box_max = bounding_boxes.second;
          // Colliding into two objects at once causes duplication error
          //registry.collisions.emplace(entity, other_entity;
        }
      }
    }
  }
}

