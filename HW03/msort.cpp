#include "msort.h"

#include <algorithm>

namespace {

void merge(int* arr, int* tmp, std::size_t n, std::size_t mid) {
    std::size_t i = 0;
    std::size_t j = mid;
    std::size_t k = 0;

    while (i < mid && j < n) {
        if (arr[i] <= arr[j]) {
            tmp[k++] = arr[i++];
        } else {
            tmp[k++] = arr[j++];
        }
    }
    while (i < mid) {
        tmp[k++] = arr[i++];
    }
    while (j < n) {
        tmp[k++] = arr[j++];
    }
    for (std::size_t t = 0; t < n; t++) {
        arr[t] = tmp[t];
    }
}

void parallel_msort(int* arr, int* tmp, std::size_t n, std::size_t threshold) {
    if (n < 2) {
        return;
    }
    if (n < threshold) {
        std::sort(arr, arr + n);
        return;
    }

    const std::size_t mid = n / 2;
#pragma omp task
    parallel_msort(arr, tmp, mid, threshold);
#pragma omp task
    parallel_msort(arr + mid, tmp + mid, n - mid, threshold);
#pragma omp taskwait
    merge(arr, tmp, n, mid);
}

} // namespace

void msort(int* arr, const std::size_t n, const std::size_t threshold) {
    int* tmp = new int[n];
#pragma omp parallel
    {
#pragma omp single
        parallel_msort(arr, tmp, n, threshold);
    }
    delete[] tmp;
}
