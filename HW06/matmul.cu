#include <cstddef>
#include <cuda_runtime.h>

#include "matmul.cuh"

__global__ void matmul_kernel(const float* A, const float* B, float* C, size_t n) {
    size_t idx = static_cast<size_t>(blockIdx.x) * blockDim.x + threadIdx.x;
    if (idx >= n * n) {
        return;
    }

    size_t row = idx / n;
    size_t col = idx % n;
    float sum = 0.0f;
    for (size_t k = 0; k < n; k++) {
        sum += A[row * n + k] * B[k * n + col];
    }
    C[idx] = sum;
}

void matmul(const float* A, const float* B, float* C, size_t n, unsigned int threads_per_block) {
    size_t total = n * n;
    unsigned int num_blocks =
        static_cast<unsigned int>((total + threads_per_block - 1) / threads_per_block);
    matmul_kernel<<<num_blocks, threads_per_block>>>(A, B, C, n);
}
