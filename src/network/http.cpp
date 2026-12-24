#include "http.h"
#include <ctype.h>
#include <stdio.h>

namespace http {

Parse parse(const std::string &raw, Request &out) {
    size_t end = raw.find("\r\n\r\n");
    if (end == std::string::npos) return raw.size() > MAX_HEADER ? TOO_LARGE : INCOMPLETE;
    if (end > MAX_HEADER) return TOO_LARGE;

    size_t eol = raw.find("\r\n");
    std::string line = raw.substr(0, eol);
    size_t a = line.find(' '), b = line.rfind(' ');
    if (a == std::string::npos || a == b || line.compare(b + 1, 7, "HTTP/1.") != 0) return BAD;
    out = Request();
    out.method = line.substr(0, a);
    out.path = line.substr(a + 1, b - a - 1);
    if (out.path.empty() || out.path[0] != '/') return BAD;
    size_t q = out.path.find('?');
    if (q != std::string::npos) { out.query = out.path.substr(q + 1); out.path.resize(q); }
    out.stream = out.method == "POST" && (out.path == "/api/upload" || out.path == "/api/sink");

    uint64_t length = 0;
    bool haveLength = false, haveHost = false;
    for (size_t pos = eol + 2; pos < end + 2;) {
        size_t next = raw.find("\r\n", pos);
        std::string h = raw.substr(pos, next - pos);
        pos = next + 2;
        size_t colon = h.find(':');
        if (colon == std::string::npos) return BAD;
        std::string name = h.substr(0, colon), value = h.substr(colon + 1);
        for (char &c : name) c = tolower((unsigned char)c);
        while (!value.empty() && value[0] == ' ') value.erase(0, 1);
        while (!value.empty() && value.back() == ' ') value.pop_back();

        if (name == "host") {
            if (haveHost) return BAD;
            haveHost = true;
            out.host = value;
        } else if (name == "authorization" && value.compare(0, 7, "Bearer ") == 0) {
            out.token = value.substr(7);
        } else if (name == "range") {
            out.range = value;
        } else if (name == "transfer-encoding") {
            return BAD;
        } else if (name == "content-length") {
            if (haveLength || value.empty()) return BAD;
            haveLength = true;
            for (char c : value) {
                if (c < '0' || c > '9') return BAD;
                length = length * 10 + (c - '0');
                if (length > (out.stream ? MAX_UPLOAD : MAX_BODY)) return TOO_LARGE;
            }
        }
    }
    out.length = length;
    if (!out.stream && raw.size() < end + 4 + length) return INCOMPLETE;
    out.body = raw.substr(end + 4, length);
    return READY;
}

std::string head(int status, const char *type, uint64_t length, const std::string &extra) {
    const char *text = status == 200 ? "OK" : status == 206 ? "Partial Content" : status == 400 ? "Bad Request" :
        status == 401 ? "Unauthorized" : status == 403 ? "Forbidden" : status == 404 ? "Not Found" :
        status == 405 ? "Method Not Allowed" : status == 409 ? "Conflict" : status == 413 ? "Payload Too Large" :
        status == 416 ? "Range Not Satisfiable" : status == 429 ? "Too Many Requests" : "Error";
    char h[512];
    snprintf(h, sizeof(h),
        "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %llu\r\nConnection: close\r\n"
        "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\n"
        "Content-Security-Policy: default-src 'self'\r\nReferrer-Policy: no-referrer\r\n",
        status, text, type, (unsigned long long)length);
    return h + extra + "\r\n";
}

std::string response(int status, const char *type, const std::string &body) {
    return head(status, type, body.size()) + body;
}

static int hexValue(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 :
           c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

std::string param(const Request &r, const char *name) {
    std::string key = std::string(name) + "=", out;
    for (size_t pos = 0; pos < r.query.size();) {
        size_t end = r.query.find('&', pos);
        if (end == std::string::npos) end = r.query.size();
        if (r.query.compare(pos, key.size(), key) == 0) {
            for (size_t i = pos + key.size(); i < end; i++) {
                if (r.query[i] == '%' && i + 2 < end && hexValue(r.query[i + 1]) >= 0 && hexValue(r.query[i + 2]) >= 0) {
                    out += (char)(hexValue(r.query[i + 1]) * 16 + hexValue(r.query[i + 2]));
                    i += 2;
                } else out += r.query[i];
            }
            return out;
        }
        pos = end + 1;
    }
    return "";
}

std::string urlEncode(const std::string &s) {
    std::string o;
    for (unsigned char c : s) {
        if (isalnum(c) || c == '-' || c == '.' || c == '_') o += c;
        else { char x[4]; snprintf(x, sizeof(x), "%%%02X", c); o += x; }
    }
    return o;
}

// Largo de la secuencia UTF-8 que empieza en i, o 0 si no es valida
static size_t utf8Length(const std::string &s, size_t i) {
    unsigned char c = s[i];
    size_t n = c >= 0xC2 && c <= 0xDF ? 2 : c >= 0xE0 && c <= 0xEF ? 3 : c >= 0xF0 && c <= 0xF4 ? 4 : 0;
    if (!n || i + n > s.size()) return 0;
    for (size_t k = 1; k < n; k++)
        if (((unsigned char)s[i + k] & 0xC0) != 0x80) return 0;
    unsigned char d = s[i + 1];
    if ((c == 0xE0 && d < 0xA0) || (c == 0xED && d > 0x9F) || (c == 0xF0 && d < 0x90) || (c == 0xF4 && d > 0x8F)) return 0;
    return n;
}

std::string jsonEscape(const std::string &s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        unsigned char c = s[i];
        if (c == '"' || c == '\\') { o += '\\'; o += c; }
        else if (c < 32) { char u[8]; snprintf(u, sizeof(u), "\\u%04x", c); o += u; }
        else if (c < 128) o += c;
        else if (size_t n = utf8Length(s, i)) { o.append(s, i, n); i += n - 1; }
        else o += '?';
    }
    return o;
}

}
