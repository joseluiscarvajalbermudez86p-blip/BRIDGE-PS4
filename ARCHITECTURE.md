# Arquitectura y viabilidad

## A. Viabilidad
| Módulo | Viabilidad | Nota |
|---|---|---|
| Interfaz nativa y mando | Alta | Probado en la consola con Doctor del Mando |
| Servidor HTTP y panel | Alta | Sockets BSD (hay ejemplo oficial en OpenOrbis) |
| Explorador y transferencias | Media | Depende de las carpetas que el sandbox deje abrir |
| Diagnóstico de red | Media-alta | IP por NetCtl; latencia y velocidad LAN medidas desde el navegador |
| Multimedia | Media | Las miniaturas las genera el navegador |
| PKG Manager | Media | Listar y copiar. Leer param.sfo del PKG hay que implementarlo. Instalar: a mano |
| Espacio libre | Por confirmar | No hay `statfs`; `statvfs` solo está en libSceLibcInternal |

## B. APIs verificadas (OpenOrbis v0.5.4, símbolos revisados en sus bibliotecas)
- libkernel: socket, accept, poll, pthread_create, sceKernelGetdents, sceKernelGetSystemSwVersion, sceKernelGetProcessTime.
- libSceNetCtl: sceNetCtlInit, sceNetCtlGetInfo.
- VideoOut, Pad, UserService, SystemService.
- Empaquetado: create-fself, create-gp4, PkgTool.Core (LibOrbisPkg).

## C. Limitaciones
- La app corre en un sandbox. Qué carpetas puede leer se mide en la consola con "Comprobar".
- create-gp4 solo admite carpetas fijas; el panel web viaja en `assets/misc`.
- En las cabeceras, `sceRandomGetRandomNumber` está declarada sin parámetros: se usa `/dev/urandom`.
- FreeBSD: se usa SO_NOSIGPIPE en lugar de MSG_NOSIGNAL.
- No se usa ninguna API de GoldHEN. Para salir del sandbox haría falta investigarlo aparte.

## D. Diseño
    src/core      registro y contrato con la plataforma
    src/security  PIN y sesiones
    src/network   HTTP y rutas de la API
    src/filesystem  acceso limitado a archivos y cola de copias
    src/pkg       lectura de datos de PKG
    src/system    implementación PS4
    src/ui        pantalla del televisor
    web/          panel
    tests/        plataforma simulada y pruebas en PC

Dos hilos: el principal (pantalla y mando) y el de red (`poll`, único que toca sockets). Solo C++, sin librerías externas.
OpenGL ES se descarta por ahora: el dibujo por software basta.

Seguridad: solo IPs privadas, comprobación de `Host`, PIN de un solo uso con bloqueo, token en cabecera (sin cookies), límites de tamaño, tiempo y conexiones, archivos web en lista fija.

## E. Riesgos
1. El sandbox impide ver `/data` o el USB: limitaría las fases 5 a 7.
2. `/dev/urandom` o NetCtl no responden en la consola: la app lo muestra en pantalla.
3. El sistema puede cerrar o suspender la app al salir de ella: las transferencias requieren tenerla abierta.
4. HTTP sin TLS: quien espíe la red podría ver el token.
5. Operaciones con carpetas enormes frenan por un momento el hilo de red (topes: 2000 entradas, 5000 en búsquedas).

## F. MVP (v0.1)
Pantalla nativa + servidor + emparejamiento + estado + prueba de carpetas.

## H. Plan
v0.1 MVP → v0.2 explorador (lectura y descargas) → v0.3 subidas y escritura → v0.4 PKG y multimedia → v0.5 red → v1.0 endurecimiento.
Una versión por sesión, siempre compilable.
