// Lectura de peticiones HTTP/1.1 (lo justo para la API) y armado de respuestas.
#pragma once
#include <stdint.h>
#include <string>

namespace http {
const size_t MAX_HEADER = 8192, MAX_BODY = 1024;

const uint64_t MAX_UPLOAD = 8ull << 30;        // /api/upload y /api/sink se leen por bloques

struct Request {
    std::string method, path, query, host, token, range, body;
    uint64_t length = 0;
    bool stream = false;                         // body trae solo lo ya recibido
};
enum Parse { INCOMPLETE, READY, BAD, TOO_LARGE };

Parse parse(const std::string &raw, Request &out);
std::string response(int status, const char *type, const std::string &body);
std::string param(const Request &r, const char *name);  // decodifica %XX
std::string urlEncode(const std::string &s);
std::string head(int status, const char *type, uint64_t length, const std::string &extra = "");
std::string jsonEscape(const std::string &s);
}
