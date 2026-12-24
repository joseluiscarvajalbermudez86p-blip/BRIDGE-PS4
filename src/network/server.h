// Servidor HTTP en un solo hilo con poll(). Solo atiende a la red local.
#pragma once
#include <stdint.h>
#include <atomic>
#include <string>
#include <vector>
#include "http.h"
#include "../security/auth.h"

class Server {
public:
    Server(Auth &auth) : auth(auth) {}
    bool loadWeb(const std::string &dir);
    bool start(uint16_t port);
    void step(int timeoutMs);                    // llamar en bucle desde el hilo de red
    void stop();
    bool running() const { return listener >= 0; }
    std::atomic<unsigned> requests{0};
    std::string handle(const http::Request &r);  // publico para las pruebas

private:
    struct Client { int fd; std::string in, out; uint64_t since; };
    static const size_t MAX_CLIENTS = 8;
    static const uint64_t TIMEOUT_MS = 5000;
    Auth &auth;
    int listener = -1;
    uint16_t port = 0;
    uint64_t startedAt = 0;
    std::vector<Client> clients;
    std::string html, css, js;
};
