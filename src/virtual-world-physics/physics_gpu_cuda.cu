#include "physics_gpu.h"
#include <cuda_runtime.h>
#include <thrust/device_ptr.h>
#include <thrust/sort.h>
#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <vector>


// Bounding Box for GPU
struct GPUBox {
    glm::vec3 center;
    glm::vec3 sizes;
};

// Pair of boxes for GPU
struct GPUPair {
    int index0;
    int index1;
};

// Marker for GPU
struct GPUMarker {
    float x;
    int index;
    int type;
};

// Error Helpers
static void CheckCuda(cudaError_t error,const char* operation) {
    if (error != cudaSuccess) {
        throw std::runtime_error(std::string(operation) + ": " + cudaGetErrorString(error));
    }
}

static void CheckKernel(const char* kernelName) {
    cudaError_t error = cudaGetLastError();

    if (error != cudaSuccess) {
        throw std::runtime_error(std::string(kernelName) + ": " + cudaGetErrorString(error));
    }
}

// Intersects GPU version
__device__
bool IntersectsGPU(const GPUBox& boxA, const GPUBox& boxB) {
    const glm::vec3 dist = glm::abs(boxA.center - boxB.center);

    return dist.x <= boxA.sizes.x + boxB.sizes.x &&
            dist.y <= boxA.sizes.y + boxB.sizes.y &&
            dist.z <= boxA.sizes.z + boxB.sizes.z;
}

// Create 2 markers for each object
__global__
void CreateMarkers(const GPUBox* boxes, GPUMarker* markers, int objectCount){
    const int index = blockIdx.x * blockDim.x + threadIdx.x;

    if (index >= objectCount) {
        return;
    }

    const GPUBox box = boxes[index];
    const int markerIndex = index * 2;

    markers[markerIndex].x = box.center.x - box.sizes.x;
    markers[markerIndex].index = index;
    markers[markerIndex].type = 0;
    markers[markerIndex + 1].x = box.center.x + box.sizes.x;
    markers[markerIndex + 1].index = index;
    markers[markerIndex + 1].type = 1;
}

// function for sorting markers
struct MarkerComparator {

    __host__ __device__
        bool operator()(const GPUMarker& a, const GPUMarker& b) const {
        if (a.x != b.x) {
            return a.x < b.x;
        }
        return a.type < b.type;
    }
};


__global__
void BuildCollisionPairs(const GPUMarker* markers, GPUPair* pairs, int markerCount, int* pairCount) {
    // Get marker for each thread
    const int markerIndex = blockIdx.x * blockDim.x + threadIdx.x;
    if (markerIndex >= markerCount) {
        return;
    }
    const GPUMarker marker = markers[markerIndex];
    // Only start markers
    if (marker.type != 0) {
        return;
    }
    // Get current object and iterate backwards
    const int currentObject = marker.index;
    for (int i = markerIndex - 1; i >= 0; --i) {
        const GPUMarker previous = markers[i];
        // Break when finding current object's end
        if (previous.index == currentObject && previous.type == 1) {
            break;
        }
        // Find active objects and add pairs
        if (previous.type == 0) {
            const int position = atomicAdd(pairCount, 1);
            pairs[position].index0 = previous.index;
            pairs[position].index1 = currentObject;
        }
    }
}

__global__
void DetectCollisionsKernel(const GPUBox* boxes, const GPUPair* pairs, int pairCount, GPUPair* collisions, int* collisionCount) {
    // Get pair for each thread
    const int index = blockIdx.x * blockDim.x + threadIdx.x;
    if (index >= pairCount) {
        return;
    }
    // Test collision
    const GPUPair pair = pairs[index];
    const GPUBox& boxA = boxes[pair.index0];
    const GPUBox& boxB = boxes[pair.index1];
    if (!IntersectsGPU(boxA, boxB)) {
        return;
    }
    // Save collision
    const int outputIndex = atomicAdd(collisionCount, 1);
    collisions[outputIndex] = pair;
}

namespace physics {

    // Destructor
    GPUCollisionDetector::~GPUCollisionDetector()
    {
        Release();
    }
    // Free buffers
    void GPUCollisionDetector::Release()
    {
        if (m_gpuBoxes != nullptr) {
            cudaFree(m_gpuBoxes);
            m_gpuBoxes = nullptr;
        }

        if (m_gpuMarkers != nullptr) {
            cudaFree(m_gpuMarkers);
            m_gpuMarkers = nullptr;
        }

        if (m_gpuPairs != nullptr) {
            cudaFree(m_gpuPairs);
            m_gpuPairs = nullptr;
        }

        if (m_gpuPairCount != nullptr) {
            cudaFree(m_gpuPairCount);
            m_gpuPairCount = nullptr;
        }

        if (m_gpuCollisions != nullptr) {
            cudaFree(m_gpuCollisions);
            m_gpuCollisions = nullptr;
        }

        if (m_gpuCollisionCount != nullptr) {
            cudaFree(m_gpuCollisionCount);
            m_gpuCollisionCount = nullptr;
        }

        m_capacity = 0;
    }

    bool GPUCollisionDetector::Initialize()
    {
        int deviceCount = 0;
        const cudaError_t error = cudaGetDeviceCount(&deviceCount);

        if (error != cudaSuccess || deviceCount <= 0) {
            m_initialized = false;
            return false;
        }

        m_initialized = true;
        return true;
    }

    // Memory helper
    bool GPUCollisionDetector::EnsureCapacity(std::size_t objectCount) {
        if (objectCount <= m_capacity) {
            return true;
        }

        Release();

        const std::size_t capacity = std::max<std::size_t>(objectCount, 1024);
        const std::size_t markerCount = capacity * 2;
        const std::size_t maxPairs = capacity * (capacity - 1) / 2;


        CheckCuda(cudaMalloc(&m_gpuBoxes, capacity * sizeof(GPUBox)), "cudaMalloc GPU boxes");
        CheckCuda(cudaMalloc(&m_gpuMarkers, markerCount * sizeof(GPUMarker)), "cudaMalloc GPU markers");
        CheckCuda(cudaMalloc(&m_gpuPairs, maxPairs * sizeof(GPUPair)), "cudaMalloc GPU pairs");
        CheckCuda(cudaMalloc(&m_gpuPairCount, sizeof(int)), "cudaMalloc pair count");
        CheckCuda(cudaMalloc(&m_gpuCollisions, maxPairs * sizeof(GPUPair)), "cudaMalloc GPU collisions");
        CheckCuda(cudaMalloc(&m_gpuCollisionCount, sizeof(int)), "cudaMalloc collision count");
        m_capacity = capacity;
        return true;
    }

    std::vector<CollisionInfo>GPUCollisionDetector::DetectCollisions(const std::vector<PhysicsObject>& objects)
    {
        if (!m_initialized || objects.empty()) {
            return {};
        }

        const int objectCount = static_cast<int>(objects.size());
        const int markerCount = objectCount * 2;

        if (!EnsureCapacity(objectCount)) {
            throw std::runtime_error("Failed to allocate GPU collision buffers");
        }

        // Copy boxes from CPU to GPU
        std::vector<GPUBox> boxes(objectCount);
        for (int i = 0; i < objectCount; ++i){
            boxes[i].center = objects[i].boundingVolume.center;
            boxes[i].sizes = objects[i].boundingVolume.sizes;
        }
        CheckCuda(cudaMemcpy(m_gpuBoxes, boxes.data(), objectCount * sizeof(GPUBox), cudaMemcpyHostToDevice), "cudaMemcpy boxes");

        // Compute blocks
        constexpr int threadsPerBlock = 256;
        const int objectBlocks = (objectCount + threadsPerBlock - 1) / threadsPerBlock;
        const int markerBlocks = (markerCount + threadsPerBlock - 1) / threadsPerBlock;

        // Create markers
        CreateMarkers <<<objectBlocks,threadsPerBlock>>> (static_cast<const GPUBox*>(m_gpuBoxes), static_cast<GPUMarker*>(m_gpuMarkers), objectCount);
        CheckKernel("CreateMarkers");

        // Sort
        thrust::device_ptr<GPUMarker> markerBegin(static_cast<GPUMarker*>(m_gpuMarkers));
        thrust::device_ptr<GPUMarker> markerEnd = markerBegin + markerCount;
        thrust::sort(markerBegin, markerEnd, MarkerComparator());
        CheckCuda(cudaMemset(m_gpuPairCount, 0, sizeof(int)), "cudaMemset pair count");

        // Build potential collision pairs (Broad Phase)
        BuildCollisionPairs <<<markerBlocks, threadsPerBlock>>>(static_cast<const GPUMarker*>(m_gpuMarkers), static_cast<GPUPair*>(m_gpuPairs), markerCount, 
            static_cast<int*>(m_gpuPairCount));
        CheckKernel("BuildCollisionPairs");
        int pairCount = 0;
        CheckCuda(cudaMemcpy(&pairCount,m_gpuPairCount, sizeof(int), cudaMemcpyDeviceToHost), "cudaMemcpy pair count");
        if (pairCount <= 0) {
            return {};
        }

        // Detect collisions (Narrow Phase)
        const int collisionBlocks = (pairCount + threadsPerBlock - 1) / threadsPerBlock;
        CheckCuda(cudaMemset(m_gpuCollisionCount, 0, sizeof(int)), "cudaMemset collision count");
        DetectCollisionsKernel <<<collisionBlocks, threadsPerBlock>>>(static_cast<const GPUBox*>(m_gpuBoxes), static_cast<const GPUPair*>(m_gpuPairs),
                pairCount, static_cast<GPUPair*>(m_gpuCollisions), static_cast<int*>(m_gpuCollisionCount));
        CheckKernel("DetectCollisionsKernel");
        int collisionCount = 0;
        CheckCuda(cudaMemcpy(&collisionCount, m_gpuCollisionCount, sizeof(int), cudaMemcpyDeviceToHost), "cudaMemcpy collision count");
        if (collisionCount <= 0) {
            return {};
        }
        // Copy collisions GPU to CPU
        std::vector<GPUPair> gpuCollisions(collisionCount);
        CheckCuda(cudaMemcpy(gpuCollisions.data(), m_gpuCollisions, collisionCount * sizeof(GPUPair), cudaMemcpyDeviceToHost), "cudaMemcpy collisions");
        std::vector<CollisionInfo> collisions;
        collisions.reserve(collisionCount);

        // Compute separation info for CPU
        for (const GPUPair& pair : gpuCollisions) {
            const GPUBox& boxA = boxes[pair.index0];
            const GPUBox& boxB = boxes[pair.index1];
            CollisionInfo collision;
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
                collision.normal = glm::vec3(x, 0.0f, 0.0f);
                collision.penetration = overlap.x;
            }
            else if (overlap.y <= overlap.z) {
                float y;
                if (dist.y >= 0) {
                    y = 1;
                }
                else {
                    y = -1;
                }
                collision.normal = glm::vec3(0.0f, y, 0.0f);
                collision.penetration = overlap.y;
            }
            else {
                float z;
                if (dist.z >= 0) {
                    z = 1;
                }
                else {
                    z = -1;
                }
                collision.normal = glm::vec3(0.0f, 0.0f, z);
                collision.penetration = overlap.z;
            }

            collision.indexA = static_cast<std::size_t>(pair.index0);
            collision.indexB = static_cast<std::size_t>(pair.index1);
            collision.isValid = true;
            collisions.push_back(collision);
        }

        // Return collision info for resolveCollision
        return collisions;
    }

} // namespace physics