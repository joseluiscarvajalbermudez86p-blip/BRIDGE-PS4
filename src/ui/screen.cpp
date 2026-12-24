#include "screen.h"
#include "gfx.h"
#include <stdio.h>

// Formato de pixel 0x80RRGGBB
#define C_BG    0x80070C18
#define C_CARD  0x80101A30
#define C_BLUE  0x801E6BFF
#define C_CYAN  0x8022D3EE
#define C_TEXT  0x80EAF2FF
#define C_DIM   0x807F8FB0
#define C_BAD   0x80FF5470

static void card(uint32_t *fb, int x, const char *title) {
    rect(fb, x, 300, 560, 360, C_CARD);
    rect(fb, x, 300, 560, 6, C_BLUE);
    text(fb, x + 36, 336, title, 3, C_DIM);
}

void drawScreen(uint32_t *fb, const ScreenView &v) {
    char s[128];
    rect(fb, 0, 0, SCREEN_W, SCREEN_H, C_BG);
    textCenter(fb, 960, 80, "PS4 BRIDGE", 12, C_TEXT);
    textCenter(fb, 960, 200, "YOUR CONSOLE, CONNECTED.", 3, C_CYAN);

    card(fb, 90, "SERVIDOR");
    textCenter(fb, 370, 430, v.serverOn ? "ACTIVO" : "DETENIDO", 7, v.serverOn ? C_CYAN : C_BAD);
    snprintf(s, sizeof(s), "PETICIONES: %u", v.requests);
    text(fb, 126, 540, s, 3, C_TEXT);
    snprintf(s, sizeof(s), "SESIONES: %d", v.sessions);
    text(fb, 126, 590, s, 3, C_TEXT);

    card(fb, 680, "ABRE EN TU CELULAR");
    if (v.ip.empty()) {
        textCenter(fb, 960, 450, "SIN RED", 6, C_BAD);
    } else {
        textCenter(fb, 960, 440, v.ip.c_str(), 5, C_TEXT);
        snprintf(s, sizeof(s), "PUERTO %u", v.port);
        textCenter(fb, 960, 520, s, 4, C_TEXT);
        snprintf(s, sizeof(s), "HTTP://%s:%u", v.ip.c_str(), v.port);
        textCenter(fb, 960, 600, s, 2, C_DIM);
    }

    card(fb, 1270, "PIN DE EMPAREJAMIENTO");
    if (!v.randomOk) textCenter(fb, 1550, 450, "NO DISPONIBLE", 5, C_BAD);
    else textCenter(fb, 1550, 440, v.serverOn ? v.pin.c_str() : "------", 11, C_CYAN);
    textCenter(fb, 1550, 580, "SIRVE UNA SOLA VEZ", 3, C_DIM);

    if (!v.webOk) textCenter(fb, 960, 720, "ERROR: NO SE PUDO CARGAR EL PANEL WEB", 3, C_BAD);
    snprintf(s, sizeof(s), "FIRMWARE: %s    ACTIVA: %llu MIN",
             v.firmware.empty() ? "NO DISPONIBLE" : v.firmware.c_str(), (unsigned long long)(v.uptime / 60));
    textCenter(fb, 960, 780, s, 3, C_DIM);
    textCenter(fb, 960, 850, v.lastEvent.c_str(), 3, C_DIM);
    textCenter(fb, 960, 1000, "X: INICIAR O DETENER   CUADRADO: REVOCAR SESIONES   BOTON PS: SALIR", 3, C_TEXT);
}
