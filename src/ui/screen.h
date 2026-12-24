#pragma once
#include <stdint.h>
#include <string>

struct ScreenView {
    bool serverOn, webOk, randomOk;
    std::string ip, pin, firmware, lastEvent;
    uint16_t port;
    int sessions;
    unsigned requests;
    uint64_t uptime;
};

void drawScreen(uint32_t *fb, const ScreenView &v);
