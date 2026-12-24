// Sustituto de la PS4 para probar el servidor en un PC con Linux.
#include "../src/core/platform.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
std::vector<Root> platRoots() {
    const char *w = getenv("BRIDGE_ROOT"), *r = getenv("BRIDGE_RO");
    std::vector<Root> out;
    if (w) out.push_back({w, true});
    if (r) out.push_back({r, false});
    return out;
}
bool platList(const std::string &dir, std::vector<std::string> &names, size_t max) {
    DIR *d = opendir(dir.c_str());
    if (!d) return false;
    while (struct dirent *e = readdir(d)) {
        if (names.size() >= max) break;
        if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) names.push_back(e->d_name);
    }
    closedir(d);
    return true;
}
NetDetails platNet() { return {"255.0.0.0", "", "", -1, false}; }
