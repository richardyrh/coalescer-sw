#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CUDA_CHECK(call)                                                    \
    {                                                                       \
        call;                                                               \
        cudaError err = cudaGetLastError();                                 \
        if (cudaSuccess != err) {                                           \
            fprintf(                                                        \
                stderr,                                                     \
                "CUDA error: %s:%i: %s(): %s\n",                            \
                __FILE__, __LINE__, #call, cudaGetErrorString(err));        \
            fflush(stderr);                                                 \
            exit(EXIT_FAILURE);                                             \
        }                                                                   \
    }


__global__ void vector_add(float *a, float *b, float *c, int n) {
    int id = blockIdx.x * blockDim.x + threadIdx.x;
    if (id >= n) return;
    c[id] = a[id] + b[id];
}

int main(int argc, char *argv[]) {
    size_t n = 100000;

    if (argc > 1) {
        n = strtol(argv[1], NULL, 10);
    }
    printf("Input: n = %zu\n", n);

    float *host_a = nullptr;
    float *host_b = nullptr;
    float *host_c = nullptr;
    size_t bytes = n * sizeof(*host_a);
    host_a = reinterpret_cast<float *>(malloc(bytes));
    host_b = reinterpret_cast<float *>(malloc(bytes));
    host_c = reinterpret_cast<float *>(malloc(bytes));

    for (size_t i = 0; i < n; i++) {
        host_a[i] = sin(i) * sin(i);
        host_b[i] = cos(i) * cos(i);
        // golden value
        host_c[i] = 0;
    }

    float *device_a = nullptr;
    float *device_b = nullptr;
    float *device_c = nullptr;
    cudaMalloc(&device_a, bytes);
    cudaMalloc(&device_b, bytes);
    cudaMalloc(&device_c, bytes);

    cudaMemcpy(device_a, host_a, bytes, cudaMemcpyHostToDevice);
    cudaMemcpy(device_b, host_b, bytes, cudaMemcpyHostToDevice);
    cudaMemcpy(device_c, host_c, bytes, cudaMemcpyHostToDevice);

    int blockSize = 1024;
    int gridSize = static_cast<int>(ceil(static_cast<float>(n) / blockSize));
    CUDA_CHECK(
        (vector_add<<<gridSize, blockSize>>>(device_a, device_b, device_c, n)));

    cudaMemcpy(host_c, device_c, bytes, cudaMemcpyDeviceToHost);

    // Check correctness: sin^2 + cos^2 = 1
    double sum = 0;
    for (size_t i = 0; i < n; i++) {
        sum += host_c[i];
    }
    printf("Final sum = %f; sum/n = %f (should be ~1)\n", sum, sum / n);

    cudaFree(device_a);
    cudaFree(device_b);
    cudaFree(device_c);

    free(host_a);
    free(host_b);
    free(host_c);

    return 0;
}
