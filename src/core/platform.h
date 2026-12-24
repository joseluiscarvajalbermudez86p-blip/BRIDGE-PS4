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

struct Root { std::string path; bool writable; };
std::vector<Root> platRoots();                   // carpetas autorizadas (se muestran si se pueden abrir)
bool platList(const std::string &dir, std::vector<std::string> &names, size_t max);

struct NetDetails { std::string mask, gateway, ssid; int signal; bool wifi; };
NetDetails platNet();                            // signal -1 si no aplica
