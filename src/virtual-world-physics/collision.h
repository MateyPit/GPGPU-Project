#pragma once

#include "bounding_volume.h"
#include <glm/glm.hpp>

#ifdef __CUDACC__
#define PHYSICS_HOST_DEVICE __host__ __device__
#else
#define PHYSICS_HOST_DEVICE
#endif

namespace physics {

    PHYSICS_HOST_DEVICE
        inline bool Intersects(const bounding_volume_t& boxA, const bounding_volume_t& boxB) {

        // AABB Collision Detection
        const glm::vec3 dist = glm::abs(boxA.center - boxB.center);
        return dist.x <= boxA.sizes.x + boxB.sizes.x &&
            dist.y <= boxA.sizes.y + boxB.sizes.y &&
            dist.z <= boxA.sizes.z + boxB.sizes.z;
    }

} // namespace physics