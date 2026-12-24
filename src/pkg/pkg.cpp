#include "pkg.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <vector>

namespace pkg {
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[3] << 24 | p[2] << 16 | p[1] << 8 | p[0]; }
static uint16_t le16(const uint8_t *p) { return p[0] | p[1] << 8; }

static bool readAt(FILE *f, uint64_t off, void *out, size_t len) {
    return fseeko(f, off, SEEK_SET) == 0 && fread(out, 1, len, f) == len;
}

// Cada valor se comprueba contra el tamano: el archivo puede estar corrupto
static void parseSfo(const std::vector<uint8_t> &s, Info &o) {
    if (s.size() < 20 || memcmp(s.data(), "\0PSF", 4) != 0) return;
    uint64_t keys = le32(&s[8]), data = le32(&s[12]), count = le32(&s[16]);
    for (uint64_t i = 0; i < count && 20 + (i + 1) * 16 <= s.size(); i++) {
        const uint8_t *e = &s[20 + i * 16];
        uint64_t k = keys + le16(e), len = le32(e + 4), d = data + le32(e + 12);
        if (k >= s.size() || d > s.size() || len > s.size() - d) continue;
        std::string key((const char *)&s[k], strnlen((const char *)&s[k], s.size() - k));
        std::string value((const char *)s.data() + d, strnlen((const char *)s.data() + d, len));
        if (key == "TITLE") o.title = value;
        else if (key == "TITLE_ID") o.titleId = value;
        else if (key == "APP_VER") o.version = value;
        else if (key == "CATEGORY") o.category = value;
    }
}

bool read(const std::string &path, Info &o) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    uint8_t h[0x64];
    bool ok = readAt(f, 0, h, sizeof(h)) && memcmp(h, "\x7f" "CNT", 4) == 0;
    if (ok) {
        o.contentId.assign((const char *)h + 0x40, strnlen((const char *)h + 0x40, 36));
        uint32_t count = be32(h + 0x10), table = be32(h + 0x18);
        for (uint32_t i = 0; i < count && i < 512; i++) {
            uint8_t e[32];
            if (!readAt(f, (uint64_t)table + i * 32, e, sizeof(e))) break;
            if (be32(e) != 0x1000) continue;                  // param.sfo
            uint32_t size = be32(e + 20);
            if (size > 65536) break;
            std::vector<uint8_t> sfo(size);
            if (size && readAt(f, be32(e + 16), sfo.data(), size)) parseSfo(sfo, o);
            break;
        }
    }
    fclose(f);
    return ok;
}
}
