#include "matmul.h"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>

int main(int argc, char* argv[]) {
    if (argc != 3) {
        std::cerr << "Usage: ./task1 n t\n";
        return 1;
    }

    const std::size_t n = static_cast<std::size_t>(std::atoi(argv[1]));
    const int t = std::atoi(argv[2]);
    const std::size_t nn = n * n;

    float* A = new float[nn];
    float* B = new float[nn];
    float* C = new float[nn];

    std::random_device entropy_source;
    std::mt19937 generator(entropy_source());
    std::uniform_real_distribution<float> dist(
        -1.0f, std::nextafter(1.0f, std::numeric_limits<float>::max()));

    for (std::size_t i = 0; i < nn; i++) {
        A[i] = dist(generator);
        B[i] = dist(generator);
    }

    omp_set_num_threads(t);

    const auto start = std::chrono::high_resolution_clock::now();
    mmul(A, B, C, n);
    const auto end = std::chrono::high_resolution_clock::now();
    const std::chrono::duration<double, std::milli> elapsed =
        std::chrono::duration_cast<std::chrono::duration<double, std::milli>>(end - start);

    std::cout << C[0] << '\n';
    std::cout << C[nn - 1] << '\n';
    std::cout << elapsed.count() << '\n';

    delete[] A;
    delete[] B;
    delete[] C;
    return 0;
}
