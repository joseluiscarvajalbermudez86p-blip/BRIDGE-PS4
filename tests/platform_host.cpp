// Sustituto de la PS4 para probar el servidor en un PC con Linux.
#include "../src/core/platform.h"
#include <stdio.h>
#include <time.h>

bool platRandom(void *out, size_t len) {
    FILE *f = fopen("/dev/urandom", "rb");
    if (!f) return false;
    bool ok = fread(out, 1, len, f) == len;
    fclose(f);
    return ok;
}
std::string platIp() { return "127.0.0.1"; }
std::string platFirmware() { return ""; }
uint64_t platMillis() {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
std::vector<ProbeResult> platProbe() { return {{"/data", false}}; }
