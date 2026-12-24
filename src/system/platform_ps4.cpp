#include "../core/platform.h"
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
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

std::vector<Root> platRoots() {
    return {{"/data", true}, {"/mnt/usb0", true}, {"/mnt/usb1", true}, {"/user/av_contents", false}};
}

// Formato de directorio de FreeBSD: fileno(4) reclen(2) tipo(1) largo(1) nombre
bool platList(const std::string &dir, std::vector<std::string> &names, size_t max) {
    int fd = open(dir.c_str(), O_RDONLY);
    if (fd < 0) return false;
    static char buf[65536];                      // solo lo usa el hilo de red
    int n;
    while ((n = sceKernelGetdents(fd, buf, sizeof(buf))) > 0 && names.size() < max) {
        for (int pos = 0; pos + 8 <= n && names.size() < max;) {
            uint32_t fileno;
            uint16_t reclen;
            memcpy(&fileno, buf + pos, 4);
            memcpy(&reclen, buf + pos + 4, 2);
            uint8_t len = (uint8_t)buf[pos + 7];
            if (reclen < 8 || pos + reclen > n || 8 + len > reclen) break;
            std::string name(buf + pos + 8, len);
            if (fileno && name != "." && name != "..") names.push_back(name);
            pos += reclen;
        }
    }
    close(fd);
    return n >= 0;
}

NetDetails platNet() {
    NetDetails d = {"", "", "", -1, false};
    platIp();                                    // asegura sceNetCtlInit
    OrbisNetCtlInfo i;
    auto get = [&](int code) { memset(&i, 0, sizeof(i)); return sceNetCtlGetInfo(code, &i) >= 0; };
    if (get(ORBIS_NET_CTL_INFO_NETMASK)) d.mask.assign(i.netmask, strnlen(i.netmask, sizeof(i.netmask)));
    if (get(ORBIS_NET_CTL_INFO_DEFAULT_ROUTE))
        d.gateway.assign(i.default_route, strnlen(i.default_route, sizeof(i.default_route)));
    d.wifi = get(ORBIS_NET_CTL_INFO_DEVICE) && i.device == 1;   // 0 cable, 1 wifi
    if (d.wifi) {
        if (get(ORBIS_NET_CTL_INFO_SSID)) d.ssid.assign(i.ssid, strnlen(i.ssid, sizeof(i.ssid)));
        if (get(ORBIS_NET_CTL_INFO_RSSI_PERCENTAGE)) d.signal = i.rssi_percentage;
    }
    return d;
}
