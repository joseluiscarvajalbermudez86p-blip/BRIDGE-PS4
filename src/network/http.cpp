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
    out.path = out.path.substr(0, out.path.find('?'));

    size_t length = 0;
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
        } else if (name == "transfer-encoding") {
            return BAD;
        } else if (name == "content-length") {
            if (haveLength || value.empty()) return BAD;
            haveLength = true;
            for (char c : value) {
                if (c < '0' || c > '9') return BAD;
                length = length * 10 + (c - '0');
                if (length > MAX_BODY) return TOO_LARGE;
            }
        }
    }
    if (raw.size() < end + 4 + length) return INCOMPLETE;
    out.body = raw.substr(end + 4, length);
    return READY;
}

std::string response(int status, const char *type, const std::string &body) {
    const char *text = status == 200 ? "OK" : status == 400 ? "Bad Request" :
        status == 401 ? "Unauthorized" : status == 403 ? "Forbidden" :
        status == 404 ? "Not Found" : status == 405 ? "Method Not Allowed" :
        status == 413 ? "Payload Too Large" : status == 429 ? "Too Many Requests" : "Error";
    char head[512];
    snprintf(head, sizeof(head),
        "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nConnection: close\r\n"
        "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\n"
        "Content-Security-Policy: default-src 'self'\r\nReferrer-Policy: no-referrer\r\n\r\n",
        status, text, type, body.size());
    return head + body;
}

std::string jsonEscape(const std::string &s) {
    std::string o;
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += c; }
        else if (c < 32) { char u[8]; snprintf(u, sizeof(u), "\\u%04x", c); o += u; }
        else o += c;
    }
    return o;
}

}
