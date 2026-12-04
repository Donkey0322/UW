#include "matmul.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <limits>
#include <random>
#include <vector>

template <typename Func> void time_and_print(double* C, std::size_t nn, Func func) {
    std::fill(C, C + nn, 0.0);
    const auto start = std::chrono::high_resolution_clock::now();
    func();
    const auto end = std::chrono::high_resolution_clock::now();
    const std::chrono::duration<double, std::milli> elapsed =
        std::chrono::duration_cast<std::chrono::duration<double, std::milli>>(end - start);
    std::cout << elapsed.count() << '\n';
    std::cout << C[nn - 1] << '\n';
}

int main() {
    const unsigned int n = 1024;
    const std::size_t nn = static_cast<std::size_t>(n) * n;

    double* A = new double[nn];
    double* B = new double[nn];
    double* C = new double[nn];

    std::random_device entropy_source;
    std::mt19937 generator(entropy_source());
    std::uniform_real_distribution<double> dist(
        -1.0, std::nextafter(1.0, std::numeric_limits<double>::max()));

    for (std::size_t i = 0; i < nn; i++) {
        A[i] = dist(generator);
        B[i] = dist(generator);
    }

    const std::vector<double> Av(A, A + nn);
    const std::vector<double> Bv(B, B + nn);

    std::cout << n << '\n';
    time_and_print(C, nn, [&] { mmul1(A, B, C, n); });
    time_and_print(C, nn, [&] { mmul2(A, B, C, n); });
    time_and_print(C, nn, [&] { mmul3(A, B, C, n); });
    time_and_print(C, nn, [&] { mmul4(Av, Bv, C, n); });

    delete[] A;
    delete[] B;
    delete[] C;
    return 0;
}
