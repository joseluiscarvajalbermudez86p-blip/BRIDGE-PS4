#include "server.h"
#include "../core/log.h"
#include "../core/platform.h"
#include "../filesystem/files.h"
#include "../pkg/pkg.h"
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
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

void Server::drop(Client &c) {
    if (c.file >= 0) close(c.file);              // una subida a medias queda en .part para reanudar
    close(c.fd);
}

void Server::stop() {
    for (auto &c : clients) drop(c);
    clients.clear();
    tickets.clear();
    files::cancelJobs();
    if (listener >= 0) {
        close(listener);
        listener = -1;
        logAdd("SERVIDOR DETENIDO");
    }
}

// Recibe el contenido de una subida
void Server::feed(Client &c, const char *data, size_t n) {
    if (n > c.receive) n = c.receive;
    if (c.file >= 0 && n && write(c.file, data, n) != (ssize_t)n) {
        close(c.file);
        c.file = -1;
        c.reply = error(500, "disk");
        logAdd("ERROR DE ESCRITURA: " + c.dest);
        c.dest.clear();
    }
    c.receive -= n;
    if (c.receive) return;
    if (!c.reply.empty()) { c.out = c.reply; return; }
    if (!c.dest.empty()) {
        close(c.file);
        c.file = -1;
        if (files::exists(c.dest) || rename((c.dest + ".part").c_str(), c.dest.c_str()) != 0) {
            c.out = error(409, "exists");
            return;
        }
        logAdd("ARCHIVO RECIBIDO: " + c.dest);
    }
    c.out = http::response(200, JSON, "{}");
}

// Si se respondiera antes de leer el cuerpo, el navegador veria un corte y no el motivo
void Server::reject(Client &c, const http::Request &r, const std::string &reply) {
    c.reply = reply;
    c.receive = r.length;
    feed(c, r.body.data(), r.body.size());
}

bool Server::readClient(Client &c) {
    static char buf[65536];
    ssize_t n = recv(c.fd, buf, sizeof(buf), 0);
    if (n <= 0) return false;
    c.since = platMillis();
    if (c.receive) { feed(c, buf, n); return true; }
    c.in.append(buf, n);
    http::Request r;
    http::Parse p = http::parse(c.in, r);
    if (p == http::READY) { request(c, r); c.in.clear(); }
    else if (p == http::BAD) c.out = error(400, "bad_request");
    else if (p == http::TOO_LARGE) c.out = error(413, "too_large");
    return true;
}

// Envia cabeceras y despues el archivo por bloques, sin cargarlo entero en memoria
bool Server::writeClient(Client &c) {
    if (c.out.empty() && c.send) {
        static char buf[65536];
        size_t want = c.send < sizeof(buf) ? c.send : sizeof(buf);
        ssize_t n = want;
        if (c.zeros) memset(buf, 0, want);
        else n = read(c.file, buf, want);
        if (n <= 0) return false;
        c.out.assign(buf, n);
        c.send -= n;
    }
    ssize_t n = ::send(c.fd, c.out.data(), c.out.size(), SEND_FLAGS);
    if (n <= 0) return false;
    c.since = platMillis();
    c.out.erase(0, n);
    return !c.out.empty() || c.send;
}

void Server::step(int timeoutMs) {
    if (listener < 0) return;
    std::vector<struct pollfd> fds;
    fds.push_back({listener, POLLIN, 0});
    for (auto &c : clients) fds.push_back({c.fd, (short)(c.out.empty() && !c.send ? POLLIN : POLLOUT), 0});
    if (poll(fds.data(), fds.size(), files::busy() ? 0 : timeoutMs) < 0) return;
    files::work();
    uint64_t now = platMillis();

    for (size_t i = clients.size(); i-- > 0;) {
        Client &c = clients[i];
        short ev = fds[i + 1].revents;
        bool keep = !(ev & (POLLERR | POLLNVAL)) && (now < c.since || now - c.since <= TIMEOUT_MS);
        bool writing = !c.out.empty() || c.send;
        if (keep && !writing && (ev & (POLLIN | POLLHUP))) keep = readClient(c);
        else if (keep && writing && (ev & (POLLOUT | POLLHUP))) keep = writeClient(c);
        if (!keep) {
            drop(c);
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
        Client c;
        c.fd = fd;
        c.since = now;
        clients.push_back(c);
    }
}

static std::string fail(const char *code) {
    if (!*code) return http::response(200, JSON, "{}");
    std::string c = code;
    return error(c == "forbidden" ? 403 : c == "not_found" ? 404 : c == "io" ? 500 : 409, code);
}

static std::string entryJson(const files::Entry &e) {
    return "{\"name\":\"" + http::jsonEscape(e.name) + "\",\"path\":\"" + http::jsonEscape(e.path) +
           "\",\"dir\":" + (e.dir ? "true" : "false") + ",\"size\":" + std::to_string(e.size) +
           ",\"time\":" + std::to_string(e.time) + "}";
}

static std::string entriesJson(const std::vector<files::Entry> &v) {
    std::string o = "{\"entries\":[";
    for (auto &e : v) {
        if (o.back() != '[') o += ',';
        o += entryJson(e);
    }
    return o + "]}";
}

// Subida: ?path=destino&offset=N. El offset debe coincidir con lo que ya hay en .part
void Server::upload(Client &c, const http::Request &r) {
    std::string path = http::param(r, "path"), part = path + ".part";
    if (!files::allowed(path, true) || !files::allowed(part, true) || files::isRoot(path)) { reject(c, r, fail("forbidden")); return; }
    if (files::exists(path)) { reject(c, r, fail("exists")); return; }
    for (auto &other : clients)
        if (&other != &c && other.dest == path && other.file >= 0) { reject(c, r, fail("busy")); return; }
    files::Entry e;
    uint64_t have = files::info(part, e) ? e.size : 0;
    uint64_t offset = strtoull(http::param(r, "offset").c_str(), nullptr, 10);
    if (offset && offset != have) { reject(c, r, fail("bad_offset")); return; }
    c.file = open(part.c_str(), O_WRONLY | O_CREAT | (offset ? O_APPEND : O_TRUNC), 0666);
    if (c.file < 0) { reject(c, r, fail("io")); return; }
    c.dest = path;
    c.receive = r.length;
    if (!c.receive) feed(c, "", 0);
    else feed(c, r.body.data(), r.body.size());
}

// Descarga con un ticket (los enlaces del navegador no pueden mandar el token)
void Server::download(Client &c, const http::Request &r) {
    std::string id = http::param(r, "t");
    const Ticket *t = nullptr;
    for (auto &k : tickets) if (k.id == id && platMillis() < k.expires && auth.valid(k.owner)) t = &k;
    files::Entry e;
    if (!t) { c.out = error(401, "unauthorized"); return; }
    if (!files::allowed(t->path, false) || !files::info(t->path, e) || e.dir) { c.out = fail("not_found"); return; }

    uint64_t from = 0, to = e.size ? e.size - 1 : 0;
    bool partial = r.range.compare(0, 6, "bytes=") == 0 && r.range.size() > 6 && r.range[6] != '-';
    if (partial) {
        char *end = nullptr;
        from = strtoull(r.range.c_str() + 6, &end, 10);
        if (*end == '-' && end[1]) { uint64_t v = strtoull(end + 1, nullptr, 10); if (v < to) to = v; }
        if (from >= e.size || from > to) { c.out = error(416, "range"); return; }
    }
    c.file = open(t->path.c_str(), O_RDONLY);
    if (c.file < 0 || lseek(c.file, from, SEEK_SET) < 0) { c.out = fail("io"); return; }

    std::string ext = e.name.substr(e.name.rfind('.') + 1);
    for (char &ch : ext) ch = tolower((unsigned char)ch);
    const char *type = ext == "png" ? "image/png" : ext == "jpg" || ext == "jpeg" ? "image/jpeg" : "application/octet-stream";
    std::string extra = "Accept-Ranges: bytes\r\nContent-Disposition: ";
    extra += type[0] == 'i' ? "inline" : "attachment";
    extra += "; filename*=UTF-8''" + http::urlEncode(e.name) + "\r\n";
    if (partial)
        extra += "Content-Range: bytes " + std::to_string(from) + "-" + std::to_string(to) + "/" + std::to_string(e.size) + "\r\n";
    c.send = e.size ? to - from + 1 : 0;
    c.out = http::head(partial ? 206 : 200, type, c.send, extra);
}

void Server::request(Client &c, const http::Request &r) {
    requests++;
    // Rechaza nombres de dominio ajenos (ataque de DNS rebinding)
    std::string ip = platIp(), withPort = ":" + std::to_string(port);
    if (r.host != ip + withPort && r.host != "127.0.0.1" + withPort) { c.out = error(403, "bad_host"); return; }

    bool get = r.method == "GET";
    if (get && r.path == "/") c.out = http::response(200, "text/html; charset=utf-8", html);
    else if (get && r.path == "/style.css") c.out = http::response(200, "text/css; charset=utf-8", css);
    else if (get && r.path == "/app.js") c.out = http::response(200, "text/javascript; charset=utf-8", js);
    else if (get && r.path == "/dl") download(c, r);
    else if (r.stream && !auth.valid(r.token)) c.out = error(401, "unauthorized");
    else if (r.stream && r.path == "/api/upload") upload(c, r);
    else if (r.stream) {                                     // prueba de velocidad de subida
        c.receive = r.length;
        feed(c, r.body.data(), r.body.size());
    } else if (get && r.path == "/api/speed") {
        if (!auth.valid(r.token)) { c.out = error(401, "unauthorized"); return; }
        c.zeros = true;
        c.send = 8 * 1024 * 1024;
        c.out = http::head(200, "application/octet-stream", c.send);
    } else c.out = api(r);
}

std::string Server::api(const http::Request &r) {
    bool get = r.method == "GET", post = r.method == "POST";
    std::string ip = platIp();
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
            "{\"app\":\"PS4 BRIDGE\",\"version\":\"0.5.0\",\"firmware\":" +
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
    if (get && r.path == "/api/ping") return http::response(200, JSON, "{}");
    if (get && r.path == "/api/roots") {
        std::string o = "{\"roots\":[";
        for (auto &root : platRoots()) {
            std::vector<files::Entry> ignored;
            if (!files::list(root.path, ignored)) continue;
            if (o.back() != '[') o += ',';
            o += "{\"path\":\"" + http::jsonEscape(root.path) + "\",\"writable\":" + (root.writable ? "true}" : "false}");
        }
        return http::response(200, JSON, o + "]}");
    }
    std::string path = http::param(r, "path"), to = http::param(r, "to");
    if (get && r.path == "/api/files") {
        std::vector<files::Entry> v;
        if (!files::list(path, v)) return fail("not_found");
        return http::response(200, JSON, entriesJson(v));
    }
    if (get && r.path == "/api/search") {
        if (!files::allowed(path, false)) return fail("forbidden");
        return http::response(200, JSON, entriesJson(files::search(path, http::param(r, "q"), http::param(r, "ext"))));
    }
    if (get && r.path == "/api/pkginfo") {
        pkg::Info i;
        if (!files::allowed(path, false) || !pkg::read(path, i)) return fail("not_found");
        return http::response(200, JSON, "{\"contentId\":\"" + http::jsonEscape(i.contentId) + "\",\"titleId\":\"" +
            http::jsonEscape(i.titleId) + "\",\"title\":\"" + http::jsonEscape(i.title) + "\",\"version\":\"" +
            http::jsonEscape(i.version) + "\",\"category\":\"" + http::jsonEscape(i.category) + "\"}");
    }
    if (get && r.path == "/api/upload") {                    // cuanto hay para reanudar
        files::Entry e;
        if (!files::allowed(path, true)) return fail("forbidden");
        return http::response(200, JSON, "{\"offset\":" +
            std::to_string(files::info(path + ".part", e) ? e.size : 0) + "}");
    }
    if (post && r.path == "/api/ticket") {
        files::Entry e;
        if (!files::allowed(path, false) || !files::info(path, e) || e.dir) return fail("not_found");
        unsigned char raw[16];
        if (!platRandom(raw, sizeof(raw))) return error(500, "no_random");
        std::string id;
        for (unsigned char b : raw) { char x[3]; snprintf(x, sizeof(x), "%02x", b); id += x; }
        if (tickets.size() >= 200) tickets.erase(tickets.begin());
        tickets.push_back({id, path, r.token, platMillis() + TICKET_MS});
        return http::response(200, JSON, "{\"url\":\"/dl?t=" + id + "\"}");
    }
    if (post && (r.path == "/api/mkdir" || r.path == "/api/delete" || r.path == "/api/move" || r.path == "/api/copy")) {
        const char *code = r.path == "/api/mkdir" ? files::makeDir(path) : r.path == "/api/delete" ? files::remove(path) :
                           r.path == "/api/move" ? files::move(path, to) : files::copy(path, to);
        if (!*code) logAdd(r.path.substr(5) + ": " + path);
        return fail(code);
    }
    if (get && r.path == "/api/jobs") {
        std::string o = "{\"jobs\":[";
        for (auto &j : files::jobs()) {
            if (o.back() != '[') o += ',';
            o += "{\"to\":\"" + http::jsonEscape(j.to) + "\",\"done\":" + std::to_string(j.done) +
                 ",\"total\":" + std::to_string(j.total) + ",\"state\":\"" + j.state + "\"}";
        }
        return http::response(200, JSON, o + "]}");
    }
    if (get && r.path == "/api/network") {
        NetDetails n = platNet();
        return http::response(200, JSON, "{\"ip\":\"" + http::jsonEscape(ip) + "\",\"mask\":\"" + http::jsonEscape(n.mask) +
            "\",\"gateway\":\"" + http::jsonEscape(n.gateway) + "\",\"wifi\":" + (n.wifi ? "true" : "false") +
            ",\"ssid\":\"" + http::jsonEscape(n.ssid) + "\",\"signal\":" + std::to_string(n.signal) + "}");
    }
    return error(404, "not_found");
}
