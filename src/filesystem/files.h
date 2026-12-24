// Acceso a archivos limitado a las carpetas autorizadas. Lo usa solo el hilo de red.
#pragma once
#include <stdint.h>
#include <string>
#include <vector>

namespace files {
struct Entry { std::string path, name; bool dir; uint64_t size; int64_t time; };

// Dentro de una raiz, sin "..", sin enlaces simbolicos. write exige una raiz con escritura
bool allowed(const std::string &path, bool write);
bool isRoot(const std::string &path);
bool exists(const std::string &path);
bool info(const std::string &path, Entry &out);
bool list(const std::string &dir, std::vector<Entry> &out);
// Busca por nombre sin distinguir mayusculas; suffix filtra por terminacion
std::vector<Entry> search(const std::string &dir, const std::string &text, const std::string &suffix);

// Las funciones de cambio devuelven "" si salio bien, o un codigo de error
const char *makeDir(const std::string &path);
const char *remove(const std::string &path);       // archivos y carpetas vacias
const char *move(const std::string &from, const std::string &to);
const char *copy(const std::string &from, const std::string &to);

struct Job { std::string from, to; uint64_t done, total; bool removeSource; const char *state; };
const std::vector<Job> &jobs();
bool busy();
void work();                                       // avanza un bloque de la copia actual
void cancelJobs();
}
