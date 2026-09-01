#pragma once

#include <cstddef>
#include <vector>

#include <glm/glm.hpp>

#include "physics_object.h"

namespace physics {

    struct CollisionInfo_ {
        bool isValid{ false };
        size_t indexA{ 0 };
        size_t indexB{ 0 };
        glm::vec3 normal{ 0.0f };
        float penetration{ 0.0f };
    };

    typedef CollisionInfo_ CollisionInfo;


    class GPUCollisionDetector {
    public:
        GPUCollisionDetector() = default;
        ~GPUCollisionDetector();

        GPUCollisionDetector(const GPUCollisionDetector&) = delete;
        GPUCollisionDetector& operator=(const GPUCollisionDetector&) = delete;

        bool Initialize();

        std::vector<CollisionInfo> DetectCollisions(
            const std::vector<PhysicsObject>& objects
        );

    private:
        void Release();

        bool EnsureCapacity(std::size_t objectCount);

    private:
        bool m_initialized{ false };

        std::size_t m_capacity{ 0 };

        void* m_gpuBoxes{ nullptr };
        void* m_gpuMarkers{ nullptr };

        void* m_gpuPairs{ nullptr };
        void* m_gpuPairCount{ nullptr };

        void* m_gpuCollisions{ nullptr };
        void* m_gpuCollisionCount{ nullptr };
    };

} // namespace physics