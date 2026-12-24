# API (puerto 8080)
Respuestas JSON. Salvo `/api/pair`, requieren `Authorization: Bearer <token>`.
La cabecera `Host` debe ser la IP de la consola con el puerto.

| Método | Ruta | Respuesta |
|---|---|---|
| POST | /api/pair | cuerpo exacto `{"pin":"123456"}` → `{"token"}`. 401 PIN malo, 429 bloqueado |
| GET | /api/status | `{app,version,firmware,ip,port,uptime,requests,sessions}` (firmware puede ser null) |
| GET | /api/probe | `{folders:[{path,readable}]}` |
| GET | /api/log | `{lines:[]}` |
| POST | /api/logout | `{}` |
| GET | /api/roots | carpetas autorizadas y si admiten escritura |
| GET | /api/files?path= | contenido de una carpeta |
| GET | /api/search?path=&q=&ext= | búsqueda (máx. 200 resultados) |
| POST | /api/mkdir, /api/delete?path= | borrar admite archivos y carpetas vacías |
| POST | /api/move, /api/copy?path=&to= | no sobrescriben; las copias van a una cola |
| GET | /api/jobs | estado de las copias |
| GET | /api/upload?path= | `{offset}` para reanudar |
| POST | /api/upload?path=&offset= | cuerpo binario |
| POST | /api/ticket?path= | enlace de descarga válido 10 min |
| GET | /dl?t= | descarga, admite `Range` (sin cabecera de token) |
| GET | /api/pkginfo?path= | datos del PKG |
| GET | /api/network, /api/ping, /api/speed | red; speed envía 8 MB |
| POST | /api/sink | recibe y descarta (medir subida) |

`path` y `to` van codificados en la URL.

Errores: `{"error":"codigo"}` (400, 401, 403, 404, 405, 409, 413, 416, 429, 500).
Límites: cabeceras 8 KB, cuerpo 1 KB (subidas 8 GB), 8 conexiones, 15 s sin actividad, 4 sesiones, 5 intentos de PIN y 30 s de bloqueo.
