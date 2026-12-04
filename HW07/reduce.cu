#include <cuda_runtime.h>

#include "reduce.cuh"

__global__ void reduce_kernel(float* g_idata, float* g_odata, unsigned int n) {
    extern __shared__ float sdata[];

    const unsigned int tid = threadIdx.x;
    const unsigned int i = blockIdx.x * (blockDim.x * 2) + threadIdx.x;

    // Reduction #4: first add during global load.
    float sum = (i < n) ? g_idata[i] : 0.0f;
    if (i + blockDim.x < n) {
        sum += g_idata[i + blockDim.x];
    }
    sdata[tid] = sum;
    __syncthreads();

    // Sequential addressing in shared memory. Also fold the leftover element when
    // the current active length is odd so non-power-of-2 block sizes stay correct.
    for (unsigned int active = blockDim.x; active > 1; active >>= 1) {
        const unsigned int half = active >> 1;
        if (tid < half) {
            sdata[tid] += sdata[tid + half];
        }
        if ((active & 1u) && tid == 0) {
            sdata[0] += sdata[active - 1];
        }
        __syncthreads();
    }

    if (tid == 0) {
        g_odata[blockIdx.x] = sdata[0];
    }
}

__host__ void reduce(float** input, float** output, unsigned int N,
                     unsigned int threads_per_block) {
    unsigned int n = N;
    while (n > 1) {
        unsigned int blocks = (n + (threads_per_block * 2) - 1) / (threads_per_block * 2);
        if (blocks == 0) {
            blocks = 1;
        }

        reduce_kernel<<<blocks, threads_per_block, threads_per_block * sizeof(float)>>>(*input,
                                                                                        *output, n);

        // Next pass reduces the partial sums; swap so *input holds them.
        float* tmp = *input;
        *input = *output;
        *output = tmp;
        n = blocks;
    }
    cudaDeviceSynchronize();
}
