#pragma once

#include "bounding_volume.h"
#include <glm/glm.hpp>

namespace physics {

inline bool Intersects(const bounding_volume_t &boxA,
                       const bounding_volume_t &boxB) {
    // Write a simple AABB/OOBB intersection test
    const glm::vec3 dist = glm::abs(boxA.center - boxB.center);

    return dist.x <= boxA.sizes.x + boxB.sizes.x &&
        dist.y <= boxA.sizes.y + boxB.sizes.y &&
        dist.z <= boxA.sizes.z + boxB.sizes.z;
}

} // namespace physics
