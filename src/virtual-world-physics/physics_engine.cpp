#include "physics_engine.h"
#include "virtual-world-physics/bounding_volume.h"
#include "virtual-world-physics/collision.h"
#include "virtual-world-physics/physics_gpu.h"
#include <algorithm>
#include <vector>
#include <chrono>
#include <cstddef>
#include <iostream>
#include <stdexcept>

namespace physics {
void PhysicsEngine::ClearObjects() { m_objects.clear(); }

void PhysicsEngine::Update(float deltaTime) {
  // Reset statistics
  m_stats.detectedCollisions = 0;
  m_stats.objectCount = static_cast<int>(m_objects.size());

  auto startTime = std::chrono::high_resolution_clock::now();

  // Fixed timestep with accumulator
  m_accumulator += deltaTime;
  int subSteps = 0;
  while (m_accumulator >= m_fixedDeltaTime && subSteps < m_maxSubSteps) {
    ApplyGravity(m_fixedDeltaTime);
    for (auto &object : m_objects) {
      object.Integrate(m_fixedDeltaTime);
    }
    if (m_useGPU && m_gpuDetector) {
      try {
        auto collisions = m_gpuDetector->DetectCollisions(m_objects);

        m_stats.detectedCollisions = collisions.size();

        for (const auto &collision : collisions) {
          ResolveCollision(collision.indexA, collision.indexB, collision);
        }
      } catch (const std::exception &ex) {
        std::cerr << "CUDA collision backend failed, falling back to CPU: "
                  << ex.what() << std::endl;
        m_useGPU = false;
        BroadPhase();
        NarrowPhase();
      }
    } else {
      BroadPhase();
      NarrowPhase();
    }

    m_accumulator -= m_fixedDeltaTime;
    subSteps++;
  }
  if (m_accumulator > m_fixedDeltaTime) {
    m_accumulator = 0.0f;
  }

  auto endTime = std::chrono::high_resolution_clock::now();
  m_stats.collisionDetectionTime =
      std::chrono::duration<float, std::milli>(endTime - startTime).count();
}

void PhysicsEngine::ApplyGravity(float deltaTime) {
  // TODO
    (void)deltaTime;

    for (auto& object : m_objects) {
        if (!object.isStatic) {
            const glm::vec3 gravityForce = m_gravity * object.mass;
            object.ApplyForce(gravityForce);
        }
    }
}

void PhysicsEngine::BroadPhase() {  
  // TODO
    m_potentialCollisionPairs.clear();

    struct Marker {
        float x;
        size_t index;
        int type;
    };

    size_t n = m_objects.size();

    std::vector<Marker> markers;

    for (size_t index = 0; index < n; ++index) {
        auto& vol = m_objects[index].boundingVolume;
        markers.push_back({vol.center.x - vol.sizes.x, index, 0});
        markers.push_back({vol.center.x + vol.sizes.x, index, 1});
    }

    std::sort(markers.begin(), markers.end(), [](const Marker& m1, const Marker& m2) {
        if (m1.x != m2.x) { return m1.x < m2.x; }
        return m1.type == 0 && m2.type == 1;
        });

    std::vector<size_t> activeObjects;

    for (const auto& marker : markers) {

        if (marker.type == 0) {

            const size_t crt = marker.index;

            for (const size_t obj : activeObjects) {
                m_potentialCollisionPairs.push_back({obj, crt});
            }
            activeObjects.push_back(crt);

        }
        else {
            const size_t crt = marker.index;

           
            auto it = std::find(activeObjects.begin(), activeObjects.end(), crt);

            if (it != activeObjects.end()) {
                activeObjects.erase(it);
            }
        }
    }
}


std::vector<std::pair<size_t, size_t>>
PhysicsEngine::GetPotentialCollisionPairs() {
  // TODO
  return m_potentialCollisionPairs;
}

void PhysicsEngine::NarrowPhase() {
  // TODO
    for (const auto& [boxA, boxB] : m_potentialCollisionPairs) {

        CollisionInfo collision = DetectCollision(boxA, boxB);

        if (collision.isValid) {
            m_stats.detectedCollisions++;

            ResolveCollision(boxA, boxB, collision);
        }
    }
}

CollisionInfo PhysicsEngine::DetectCollision(size_t indexA, size_t indexB) {
  // TODO
    const auto& boxA = m_objects[indexA].boundingVolume;

    const auto& boxB = m_objects[indexB].boundingVolume;

    if (!Intersects(boxA, boxB)) {
        return CollisionInfo{};
    }

    return ComputeBoxBoxCollision(indexA, indexB, boxA,boxB);
}

CollisionInfo
PhysicsEngine::ComputeBoxBoxCollision(size_t indexA, size_t indexB,
                                      const bounding_volume_t &boxA,
                                      const bounding_volume_t &boxB) {
  // TODO
    CollisionInfo col;
    const glm::vec3 dist = boxB.center - boxA.center;
    const glm::vec3 overlap = boxA.sizes + boxB.sizes - glm::abs(dist);
    if (overlap.x <= overlap.y && overlap.x <= overlap.z) {
        float x;
        if (dist.x >= 0) {
            x = 1;
        }
        else {
            x = -1;
        }
        col.normal = glm::vec3(x, 0.0f, 0.0f);
        col.penetration = overlap.x;
    }
    else if (overlap.y <= overlap.z) {
        float y;
        if (dist.y >= 0) {
            y = 1;
        }
        else {
            y = -1;
        }
        col.normal = glm::vec3(0.0f, y, 0.0f);
        col.penetration = overlap.y;
    }
    else {
        float z;
        if (dist.z >= 0) {
            z = 1;
        }
        else {
            z = -1;
        }
        col.normal =glm::vec3(0.0f, 0.0f, z);
        col.penetration = overlap.z;
    }
    col.indexA = indexA;
    col.indexB = indexB;
    col.isValid = true;
    return col;
}

void PhysicsEngine::ResolveCollision(size_t indexA, size_t indexB,
                                     const CollisionInfo &collision) {
  // TODO
    if (!collision.isValid) {
        return;
    }

    PhysicsObject& boxA = m_objects[indexA];
    PhysicsObject& boxB = m_objects[indexB];

    if (boxA.isStatic && boxB.isStatic) {
        return;
    }

    float invMassA = 0.0f, invMassB = 0.0f;

    if (!boxA.isStatic) {
        invMassA = 1 / boxA.mass;
    }
    if (!boxB.isStatic) {
        invMassB = 1 / boxB.mass;
    }

    float totalInvMass = invMassA + invMassB;
    float separation = collision.penetration / totalInvMass;
    glm::vec3 separationDir = separation * collision.normal;

    if (!boxA.isStatic) {
        boxA.position -= separationDir * invMassA;
    }

    if (!boxB.isStatic) {
        boxB.position += separationDir * invMassB;
    }

    boxA.UpdateBoundingVolume();
    boxB.UpdateBoundingVolume();

    glm::vec3 relativeVelocity = boxB.velocity - boxA.velocity;
    float normalComp = glm::dot(relativeVelocity, collision.normal);

    if (normalComp > 0.0f) {
        return;
    }

    float restitution = std::min(boxA.restitution, boxB.restitution);

    float impulse = -(1.0f + restitution) * normalComp / totalInvMass;

    glm::vec3 normalImpulse = impulse * collision.normal;

    if (!boxA.isStatic) {
        boxA.ApplyImpulse(-normalImpulse);
    }

    if (!boxB.isStatic) {
        boxB.ApplyImpulse(normalImpulse);
    }

    relativeVelocity = boxB.velocity - boxA.velocity;
    glm::vec3 normalCompVec = collision.normal * glm::dot(relativeVelocity, collision.normal);

    glm::vec3 tangentComp = relativeVelocity - normalCompVec;

    float tangentLen = glm::length(tangentComp);

    if (tangentLen > 0.0001f) {

        tangentComp /= tangentLen;

        const float friction = (boxA.friction + boxB.friction) / 2;

        float frictionImpulse = -tangentLen / totalInvMass;

        const float maxFrictionImpulse = friction * impulse;

        frictionImpulse = glm::clamp(frictionImpulse, -maxFrictionImpulse, maxFrictionImpulse);

        const glm::vec3 tangentImpulse = frictionImpulse * tangentComp;

        if (!boxA.isStatic) {
            boxA.ApplyImpulse(-tangentImpulse);
        }

        if (!boxB.isStatic) {
            boxB.ApplyImpulse(tangentImpulse);
        }
    }


    boxA.UpdateBoundingVolume();
    boxB.UpdateBoundingVolume();

}

void PhysicsEngine::Init(const glm::vec3 &gravity, bool useGpu) {
  m_gravity = gravity;
  m_useGPU = false;

  delete m_gpuDetector;
  m_gpuDetector = nullptr;

  if (useGpu) {
    m_gpuDetector = new GPUCollisionDetector();
    if (m_gpuDetector->Initialize()) {
      m_useGPU = true;
    } else {
      delete m_gpuDetector;
      m_gpuDetector = nullptr;
      std::cerr << "CUDA collision backend unavailable; using CPU backend."
                << std::endl;
    }
  }
}

PhysicsEngine::~PhysicsEngine() { delete m_gpuDetector; }
} // namespace physics
