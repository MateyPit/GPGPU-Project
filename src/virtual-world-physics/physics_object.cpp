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
	boundingVolume.center = position;
}

void PhysicsObject::ApplyForce(const glm::vec3 &force) {
	// F = m * a
	if (!isStatic && mass > 0) {
		acceleration += force / mass;
	}
}

void PhysicsObject::ApplyImpulse(const glm::vec3 &impulse) {
	// J = m * v
	if (!isStatic && mass > 0) {
		velocity += impulse / mass;
	}
}

void PhysicsObject::Integrate(float deltaTime) {
	// No movement for static objects
	if (isStatic) {
		acceleration = glm::vec3(0.0f);
		velocity = glm::vec3(0.0f);
		UpdateBoundingVolume();
		return;
	}
	// v = a * dt
	velocity += acceleration * deltaTime;
	// x = v * dt
	position += velocity * deltaTime;
	// Reset acceleration
	acceleration = glm::vec3(0.0f);
	// Update position
	UpdateBoundingVolume();
}
} // namespace physics
