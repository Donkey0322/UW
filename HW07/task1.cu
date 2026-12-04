#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cuda_runtime.h>
#include <limits>
#include <random>
#include <type_traits>

#include "matmul.cuh"

template <typename T> static void fill_matrix(T* data, size_t total, std::mt19937& generator) {
    if constexpr (std::is_integral_v<T>) {
        std::uniform_int_distribution<int> dist(-1, 1);
        for (size_t i = 0; i < total; i++) {
            data[i] = static_cast<T>(dist(generator));
        }
    } else {
        std::uniform_real_distribution<T> dist(
            static_cast<T>(-1), std::nextafter(static_cast<T>(1), std::numeric_limits<T>::max()));
        for (size_t i = 0; i < total; i++) {
            data[i] = dist(generator);
        }
    }
}

template <typename T>
static void run_one(unsigned int n, unsigned int block_dim, std::mt19937& generator) {
    const size_t total = static_cast<size_t>(n) * n;
    const size_t bytes = total * sizeof(T);

    T* A = nullptr;
    T* B = nullptr;
    T* C = nullptr;
    cudaMallocManaged(&A, bytes);
    cudaMallocManaged(&B, bytes);
    cudaMallocManaged(&C, bytes);

    fill_matrix(A, total, generator);
    fill_matrix(B, total, generator);

    cudaEvent_t start;
    cudaEvent_t stop;
    cudaEventCreate(&start);
    cudaEventCreate(&stop);

    cudaEventRecord(start);
    if constexpr (std::is_same_v<T, int>) {
        matmul_1(A, B, C, n, block_dim);
    } else if constexpr (std::is_same_v<T, float>) {
        matmul_2(A, B, C, n, block_dim);
    } else {
        matmul_3(A, B, C, n, block_dim);
    }
    cudaEventRecord(stop);
    cudaEventSynchronize(stop);

    float ms = 0.0f;
    cudaEventElapsedTime(&ms, start, stop);

    if constexpr (std::is_integral_v<T>) {
        std::printf("%d\n%d\n%f\n", C[0], C[total - 1], ms);
    } else {
        std::printf("%f\n%f\n%f\n", static_cast<double>(C[0]), static_cast<double>(C[total - 1]),
                    ms);
    }

    cudaEventDestroy(start);
    cudaEventDestroy(stop);
    cudaFree(A);
    cudaFree(B);
    cudaFree(C);
}

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: %s n block_dim\n", argv[0]);
        return 1;
    }

    const unsigned int n = static_cast<unsigned int>(std::strtoul(argv[1], nullptr, 10));
    const unsigned int block_dim = static_cast<unsigned int>(std::strtoul(argv[2], nullptr, 10));

    std::random_device entropy_source;
    std::mt19937 generator(entropy_source());

    run_one<int>(n, block_dim, generator);
    run_one<float>(n, block_dim, generator);
    run_one<double>(n, block_dim, generator);
    return 0;
}
