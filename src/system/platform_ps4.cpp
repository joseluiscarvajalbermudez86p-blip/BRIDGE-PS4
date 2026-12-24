#include "../core/platform.h"
#include <fcntl.h>
#include <unistd.h>
#include <orbis/libkernel.h>
#include <orbis/NetCtl.h>

bool platRandom(void *out, size_t len) {
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0) return false;
    size_t got = 0;
    while (got < len) {
        ssize_t n = read(fd, (char *)out + got, len - got);
        if (n <= 0) break;
        got += n;
    }
    close(fd);
    return got == len;
}

std::string platIp() {
    static bool ready = false;
    if (!ready) ready = sceNetCtlInit() >= 0;
    OrbisNetCtlInfo info = {};
    if (sceNetCtlGetInfo(ORBIS_NET_CTL_INFO_IP_ADDRESS, &info) < 0) return "";
    info.ip_address[sizeof(info.ip_address) - 1] = 0;
    return info.ip_address;
}

std::string platFirmware() {
    OrbisKernelSwVersion v = {};
    v.Size = sizeof(v);
    if (sceKernelGetSystemSwVersion(&v) < 0) return "";
    v.VersionString[sizeof(v.VersionString) - 1] = 0;
    const char *s = v.VersionString;
    while (*s == ' ') s++;
    return s;
}

uint64_t platMillis() { return sceKernelGetProcessTime() / 1000; }

std::vector<ProbeResult> platProbe() {
    std::vector<ProbeResult> out;
    for (const char *p : {"/data", "/mnt/usb0", "/user/av_contents", "/user/app", "/app0"}) {
        char buf[4096];
        int fd = open(p, O_RDONLY);
        bool ok = fd >= 0 && sceKernelGetdents(fd, buf, sizeof(buf)) > 0;
        if (fd >= 0) close(fd);
        out.push_back({p, ok});
    }
    return out;
}
