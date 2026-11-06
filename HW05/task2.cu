#include <cstdio>
#include <cuda_runtime.h>
#include <random>

__global__ void compute(int* dA, int a) {
    int x = threadIdx.x;
    int y = blockIdx.x;
    dA[y * blockDim.x + x] = a * x + y;
}

int main() {
    const int num_blocks = 2;
    const int threads_per_block = 8;
    const int n = num_blocks * threads_per_block;

    std::random_device entropy_source;
    std::mt19937 generator(entropy_source());
    std::uniform_int_distribution<int> dist(1, 10);
    int a = dist(generator);

    int* dA;
    cudaMalloc(&dA, n * sizeof(int));

    compute<<<num_blocks, threads_per_block>>>(dA, a);

    int hA[n];
    cudaMemcpy(hA, dA, n * sizeof(int), cudaMemcpyDeviceToHost);
    cudaFree(dA);

    for (int i = 0; i < n; i++) {
        std::printf(i == 0 ? "%d" : " %d", hA[i]);
    }
    std::printf("\n");
    return 0;
}
