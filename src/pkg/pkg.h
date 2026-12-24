// Lee los datos publicos de un PKG (cabecera y param.sfo). No instala ni descifra nada.
#pragma once
#include <string>

namespace pkg {
struct Info { std::string contentId, titleId, title, version, category; };
bool read(const std::string &path, Info &out);
}
