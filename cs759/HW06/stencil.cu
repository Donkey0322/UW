#include <cuda_runtime.h>

#include "stencil.cuh"

__global__ void stencil_kernel(const float* image, const float* mask, float* output, unsigned int n,
                               unsigned int R) {
    extern __shared__ float shared[];
    float* smask = shared;
    float* simage = smask + (2 * R + 1);
    float* soutput = simage + (blockDim.x + 2 * R);

    if (threadIdx.x < 2 * R + 1) {
        smask[threadIdx.x] = mask[threadIdx.x];
    }

    unsigned int start = blockIdx.x * blockDim.x;
    unsigned int image_count = blockDim.x + 2 * R;
    for (unsigned int t = threadIdx.x; t < image_count; t += blockDim.x) {
        int g = static_cast<int>(start) - static_cast<int>(R) + static_cast<int>(t);
        float val = 1.0f;
        if (g >= 0 && g < static_cast<int>(n)) {
            val = image[g];
        }
        simage[t] = val;
    }
    __syncthreads();

    unsigned int i = start + threadIdx.x;
    if (i < n) {
        float sum = 0.0f;
        for (unsigned int j = 0; j <= 2 * R; j++) {
            sum += simage[threadIdx.x + j] * smask[j];
        }
        soutput[threadIdx.x] = sum;
    }
    __syncthreads();

    if (i < n) {
        output[i] = soutput[threadIdx.x];
    }
}

void stencil(const float* image, const float* mask, float* output, unsigned int n, unsigned int R,
             unsigned int threads_per_block) {
    unsigned int num_blocks = (n + threads_per_block - 1) / threads_per_block;
    unsigned int shared_floats = (2 * R + 1) + (threads_per_block + 2 * R) + threads_per_block;
    stencil_kernel<<<num_blocks, threads_per_block, shared_floats * sizeof(float)>>>(image, mask,
                                                                                     output, n, R);
}
