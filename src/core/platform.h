// Todo lo que depende del sistema. PS4: src/system/platform_ps4.cpp. PC: tests/platform_host.cpp
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>

struct ProbeResult { const char *path; bool readable; };

bool platRandom(void *out, size_t len);          // false si no hay aleatoriedad segura
std::string platIp();                            // "" si no hay red
std::string platFirmware();                      // "" si no se puede consultar
uint64_t platMillis();
std::vector<ProbeResult> platProbe();            // que carpetas puede abrir la app
