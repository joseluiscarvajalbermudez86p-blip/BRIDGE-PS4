// Lectura de peticiones HTTP/1.1 (lo justo para la API) y armado de respuestas.
#pragma once
#include <string>

namespace http {
const size_t MAX_HEADER = 8192, MAX_BODY = 1024;

struct Request { std::string method, path, host, token, body; };
enum Parse { INCOMPLETE, READY, BAD, TOO_LARGE };

Parse parse(const std::string &raw, Request &out);
std::string response(int status, const char *type, const std::string &body);
std::string jsonEscape(const std::string &s);
}
