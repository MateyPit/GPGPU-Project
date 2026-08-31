#include "physics_object.h"
#include <glm/gtc/matrix_transform.hpp>

namespace physics {
glm::mat4 PhysicsObject::GetModelMatrix() const {
  glm::mat4 modelMatrix = glm::mat4(1.0f);
  modelMatrix = glm::translate(modelMatrix, position);
  modelMatrix = glm::scale(modelMatrix, scale);
  return modelMatrix;
}

void PhysicsObject::UpdateBoundingVolume() {
  // TODO
	boundingVolume.center = position;
}

void PhysicsObject::ApplyForce(const glm::vec3 &force) {
  // TODO
	if (!isStatic && mass > 0) {
		acceleration += force / mass;
	}
}

void PhysicsObject::ApplyImpulse(const glm::vec3 &impulse) {
  // TODO
	if (!isStatic && mass > 0) {
		velocity += impulse / mass;
	}
}

void PhysicsObject::Integrate(float deltaTime) {
  // TODO
	if (isStatic) {
		acceleration = glm::vec3(0.0f);
		velocity = glm::vec3(0.0f);
		UpdateBoundingVolume();
		return;
	}

	// Semi-implicit Euler.
	velocity += acceleration * deltaTime;
	position += velocity * deltaTime;

	// Acceleration represents forces accumulated for this timestep.
	acceleration = glm::vec3(0.0f);

	UpdateBoundingVolume();
}
} // namespace physics
