// CPU-only CUDA discovery fixture. Deliberately stop at module loading
// so the test can see exactly which physical device the worker requested.
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern "C" {
int cuInit(unsigned) { return 0; }
int cuDeviceGetCount(int* n) { *n = std::getenv("REMOVE") ? 2 : 3; return 0; }
int cuDeviceGet(int* id, int index) {
    *id = index && std::getenv("REVERSE") ? 3 - index : index;
    return 0;
}
int cuDeviceGetAttribute(int* value, int attr, int id) {
    *value = attr == 75 ? (id ? 8 : 5) : 0;
    return 0;
}
int cuDeviceGetName(char* out, int size, int) {
    std::snprintf(out, size, "Same model");
    return 0;
}
int cuDeviceGetUuid_v2(unsigned char* data, int id) {
    std::memset(data, std::getenv("DUPLICATE") ? 1 : id, 16);
    return 0;
}
int cuDeviceGetPCIBusId(char* out, int size, int id) {
    std::snprintf(out, size, "0000:%02d:00.0", id);
    return 0;
}
static int active = 0;
int cuCtxCreate_v2(void** out, unsigned, int id) {
    if (active || !id) std::abort();
    if (auto* busy = std::getenv("BUSY"); busy && std::strchr(busy, '0' + id)) return 200 + id;
    active = id;
    *out = &active;
    return 0;
}
int cuGetErrorString(int n, const char** message) {
    *message = n == 101 ? "opened first card" : n == 102 ? "opened second card" :
               n == 201 ? "first card busy" : n == 202 ? "second card busy" : "unsupported card";
    return 0;
}
// Required by the production loader. The fixture can never start a kernel.
int cuCtxDestroy_v2(void* context) {
    if (!active || context != &active) std::abort();
    active = 0;
    return 0;
}
int cuModuleLoadData(void**, const void*) { return 100 + active; }
void cuModuleGetFunction() { std::abort(); }
void cuMemAlloc_v2() { std::abort(); }
void cuMemcpyHtoD_v2() { std::abort(); }
void cuMemcpyDtoH_v2() { std::abort(); }
void cuLaunchKernel() { std::abort(); }
}
