#include <cstddef>
#include <cuda_runtime.h>

#include "matmul.cuh"

template <typename T> __global__ void matmul_kernel(const T* A, const T* B, T* C, unsigned int n) {
    // Dynamic shared memory; align for the widest type we instantiate (double).
    extern __shared__ __align__(sizeof(double)) unsigned char smem[];
    T* tile_A = reinterpret_cast<T*>(smem);
    T* tile_B = tile_A + blockDim.x * blockDim.y;

    const unsigned int tx = threadIdx.x;
    const unsigned int ty = threadIdx.y;
    const unsigned int row = blockIdx.y * blockDim.y + ty;
    const unsigned int col = blockIdx.x * blockDim.x + tx;
    const unsigned int tile = blockDim.x;

    T sum = static_cast<T>(0);
    const unsigned int num_tiles = (n + tile - 1) / tile;
    for (unsigned int t = 0; t < num_tiles; t++) {
        const unsigned int a_col = t * tile + tx;
        const unsigned int b_row = t * tile + ty;

        tile_A[ty * tile + tx] = (row < n && a_col < n) ? A[row * n + a_col] : static_cast<T>(0);
        tile_B[ty * tile + tx] = (b_row < n && col < n) ? B[b_row * n + col] : static_cast<T>(0);
        __syncthreads();

        for (unsigned int k = 0; k < tile; k++) {
            sum += tile_A[ty * tile + k] * tile_B[k * tile + tx];
        }
        __syncthreads();
    }

    if (row < n && col < n) {
        C[row * n + col] = sum;
    }
}

template <typename T>
static void matmul(const T* A, const T* B, T* C, unsigned int n, unsigned int block_dim) {
    const dim3 block(block_dim, block_dim);
    const dim3 grid((n + block_dim - 1) / block_dim, (n + block_dim - 1) / block_dim);
    const size_t shared_bytes = 2ull * block_dim * block_dim * sizeof(T);
    matmul_kernel<T><<<grid, block, shared_bytes>>>(A, B, C, n);
    cudaDeviceSynchronize();
}

__host__ void matmul_1(const int* A, const int* B, int* C, unsigned int n, unsigned int block_dim) {
    matmul(A, B, C, n, block_dim);
}

__host__ void matmul_2(const float* A, const float* B, float* C, unsigned int n,
                       unsigned int block_dim) {
    matmul(A, B, C, n, block_dim);
}

__host__ void matmul_3(const double* A, const double* B, double* C, unsigned int n,
                       unsigned int block_dim) {
    matmul(A, B, C, n, block_dim);
}
