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
    
private:
    struct Client {
        int fd = -1;
        std::string in, out;
        uint64_t since = 0;                      // ultima actividad
        int file = -1;                           // archivo que se envia o se recibe
        uint64_t send = 0, receive = 0;          // bytes que faltan
        bool zeros = false;                      // prueba de velocidad: enviar ceros
        std::string dest;                        // subida en curso (se escribe en dest.part)
        std::string reply;                       // error pendiente hasta recibir todo el cuerpo
    };
    struct Ticket { std::string id, path, owner; uint64_t expires; };
    std::vector<Ticket> tickets;
    void request(Client &c, const http::Request &r);
    void upload(Client &c, const http::Request &r);
    void download(Client &c, const http::Request &r);
    bool readClient(Client &c);
    bool writeClient(Client &c);
    void feed(Client &c, const char *data, size_t n);
    void drop(Client &c);
    void reject(Client &c, const http::Request &r, const std::string &reply);
    std::string api(const http::Request &r);
    static const size_t MAX_CLIENTS = 8;
    static const uint64_t TIMEOUT_MS = 15000, TICKET_MS = 600000;
    Auth &auth;
    int listener = -1;
    uint16_t port = 0;
    uint64_t startedAt = 0;
    std::vector<Client> clients;
    std::string html, css, js;
};
