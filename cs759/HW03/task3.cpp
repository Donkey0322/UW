#include "msort.h"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <random>

int main(int argc, char* argv[]) {
    if (argc != 4) {
        std::cerr << "Usage: ./task3 n t ts\n";
        return 1;
    }

    const std::size_t n = static_cast<std::size_t>(std::atoi(argv[1]));
    const int t = std::atoi(argv[2]);
    const std::size_t ts = static_cast<std::size_t>(std::atoi(argv[3]));

    int* arr = new int[n];

    std::random_device entropy_source;
    std::mt19937 generator(entropy_source());
    std::uniform_int_distribution<int> dist(-1000, 1000);

    for (std::size_t i = 0; i < n; i++) {
        arr[i] = dist(generator);
    }

    omp_set_num_threads(t);

    const auto start = std::chrono::high_resolution_clock::now();
    msort(arr, n, ts);
    const auto end = std::chrono::high_resolution_clock::now();
    const std::chrono::duration<double, std::milli> elapsed =
        std::chrono::duration_cast<std::chrono::duration<double, std::milli>>(end - start);

    std::cout << arr[0] << '\n';
    std::cout << arr[n - 1] << '\n';
    std::cout << elapsed.count() << '\n';

    delete[] arr;
    return 0;
}
