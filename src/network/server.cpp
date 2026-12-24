#include "server.h"
#include "../core/log.h"
#include "../core/platform.h"
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

// En la PS4 (FreeBSD) SIGPIPE se evita con la opcion SO_NOSIGPIPE, no con MSG_NOSIGNAL
#ifdef __FreeBSD__
#define SEND_FLAGS 0
#define BRIDGE_SO_NOSIGPIPE 0x0800
#else
#define SEND_FLAGS MSG_NOSIGNAL
#endif

static const char *JSON = "application/json; charset=utf-8";

static std::string error(int status, const char *code) {
    return http::response(status, JSON, std::string("{\"error\":\"") + code + "\"}");
}

// Solo redes privadas, enlace local y la propia consola
static bool isLocal(uint32_t ip) {
    return (ip >> 24) == 10 || (ip >> 24) == 127 || (ip >> 20) == 0xAC1 ||
           (ip >> 16) == 0xC0A8 || (ip >> 16) == 0xA9FE;
}

static bool readFile(const std::string &path, std::string &out) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    char buf[2048];
    size_t n;
    out.clear();
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0 && out.size() < 512 * 1024) out.append(buf, n);
    fclose(f);
    return !out.empty();
}

bool Server::loadWeb(const std::string &dir) {
    return readFile(dir + "/index.html", html) && readFile(dir + "/style.css", css) &&
           readFile(dir + "/app.js", js);
}

bool Server::start(uint16_t p) {
    if (running()) return true;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return false;
    int on = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(p);
    if (bind(fd, (struct sockaddr *)&a, sizeof(a)) != 0 || listen(fd, 8) != 0) {
        close(fd);
        return false;
    }
    fcntl(fd, F_SETFL, O_NONBLOCK);
    listener = fd;
    port = p;
    startedAt = platMillis();
    logAdd("SERVIDOR INICIADO");
    return true;
}

void Server::stop() {
    for (auto &c : clients) close(c.fd);
    clients.clear();
    if (listener >= 0) {
        close(listener);
        listener = -1;
        logAdd("SERVIDOR DETENIDO");
    }
}

void Server::step(int timeoutMs) {
    if (listener < 0) return;
    std::vector<struct pollfd> fds;
    fds.push_back({listener, POLLIN, 0});
    for (auto &c : clients) fds.push_back({c.fd, (short)(c.out.empty() ? POLLIN : POLLOUT), 0});
    if (poll(fds.data(), fds.size(), timeoutMs) < 0) return;
    uint64_t now = platMillis();

    for (size_t i = clients.size(); i-- > 0;) {
        Client &c = clients[i];
        short ev = fds[i + 1].revents;
        bool done = now - c.since > TIMEOUT_MS || (ev & (POLLERR | POLLNVAL));
        if (!done && c.out.empty() && (ev & (POLLIN | POLLHUP))) {
            char buf[1024];
            ssize_t n = recv(c.fd, buf, sizeof(buf), 0);
            if (n <= 0) done = true;
            else {
                c.in.append(buf, n);
                http::Request r;
                http::Parse p = http::parse(c.in, r);
                if (p == http::READY) c.out = handle(r);
                else if (p == http::BAD) c.out = error(400, "bad_request");
                else if (p == http::TOO_LARGE) c.out = error(413, "too_large");
            }
        } else if (!done && !c.out.empty() && (ev & POLLOUT)) {
            ssize_t n = send(c.fd, c.out.data(), c.out.size(), SEND_FLAGS);
            if (n <= 0) done = true;
            else {
                c.out.erase(0, n);
                done = c.out.empty();
            }
        }
        if (done) {
            close(c.fd);
            clients.erase(clients.begin() + i);
        }
    }

    if (fds[0].revents & POLLIN) {
        struct sockaddr_in a;
        socklen_t len = sizeof(a);
        int fd = accept(listener, (struct sockaddr *)&a, &len);
        if (fd < 0) return;
        if (clients.size() >= MAX_CLIENTS || !isLocal(ntohl(a.sin_addr.s_addr))) {
            close(fd);
            return;
        }
#ifdef BRIDGE_SO_NOSIGPIPE
        int on = 1;
        setsockopt(fd, SOL_SOCKET, BRIDGE_SO_NOSIGPIPE, &on, sizeof(on));
#endif
        fcntl(fd, F_SETFL, O_NONBLOCK);
        clients.push_back({fd, "", "", now});
    }
}

std::string Server::handle(const http::Request &r) {
    requests++;
    // Rechaza nombres de dominio ajenos (ataque de DNS rebinding)
    std::string ip = platIp(), withPort = ":" + std::to_string(port);
    if (r.host != ip + withPort && r.host != "127.0.0.1" + withPort) return error(403, "bad_host");

    bool get = r.method == "GET", post = r.method == "POST";
    if (get && r.path == "/") return http::response(200, "text/html; charset=utf-8", html);
    if (get && r.path == "/style.css") return http::response(200, "text/css; charset=utf-8", css);
    if (get && r.path == "/app.js") return http::response(200, "text/javascript; charset=utf-8", js);

    if (r.path == "/api/pair") {
        if (!post) return error(405, "method");
        const std::string pre = "{\"pin\":\"", post_ = "\"}";
        if (r.body.size() != pre.size() + 6 + post_.size() || r.body.compare(0, pre.size(), pre) != 0 ||
            r.body.compare(pre.size() + 6, post_.size(), post_) != 0)
            return error(400, "bad_request");
        std::string token;
        switch (auth.pair(r.body.substr(pre.size(), 6), platMillis(), token)) {
            case Auth::OK:
                logAdd("DISPOSITIVO EMPAREJADO");
                return http::response(200, JSON, "{\"token\":\"" + token + "\"}");
            case Auth::WRONG_PIN: logAdd("PIN INCORRECTO"); return error(401, "wrong_pin");
            case Auth::LOCKED: logAdd("EMPAREJAMIENTO BLOQUEADO"); return error(429, "locked");
            default: return error(500, "no_random");
        }
    }

    if (r.path.compare(0, 5, "/api/") != 0) return error(404, "not_found");
    if (!auth.valid(r.token)) return error(401, "unauthorized");

    if (get && r.path == "/api/status") {
        std::string fw = platFirmware();
        return http::response(200, JSON,
            "{\"app\":\"PS4 BRIDGE\",\"version\":\"0.1.0\",\"firmware\":" +
            (fw.empty() ? std::string("null") : "\"" + http::jsonEscape(fw) + "\"") +
            ",\"ip\":\"" + http::jsonEscape(ip) + "\",\"port\":" + std::to_string(port) +
            ",\"uptime\":" + std::to_string((platMillis() - startedAt) / 1000) +
            ",\"requests\":" + std::to_string(requests.load()) +
            ",\"sessions\":" + std::to_string(auth.sessions()) + "}");
    }
    if (get && r.path == "/api/probe") {
        std::string o = "{\"folders\":[";
        for (auto &p : platProbe()) {
            if (o.back() != '[') o += ',';
            o += "{\"path\":\"" + http::jsonEscape(p.path) + "\",\"readable\":" + (p.readable ? "true}" : "false}");
        }
        return http::response(200, JSON, o + "]}");
    }
    if (get && r.path == "/api/log") {
        std::string o = "{\"lines\":[";
        for (auto &l : logLines()) {
            if (o.back() != '[') o += ',';
            o += "\"" + http::jsonEscape(l) + "\"";
        }
        return http::response(200, JSON, o + "]}");
    }
    if (post && r.path == "/api/logout") {
        auth.logout(r.token);
        logAdd("SESION CERRADA");
        return http::response(200, JSON, "{}");
    }
    return error(404, "not_found");
}
