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

Errores: `{"error":"codigo"}` (400, 401, 403, 404, 405, 413, 429, 500).
Límites: cabeceras 8 KB, cuerpo 1 KB, 8 conexiones, 5 s, 4 sesiones, 5 intentos de PIN y 30 s de bloqueo.
