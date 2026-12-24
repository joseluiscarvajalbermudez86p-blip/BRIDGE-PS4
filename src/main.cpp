// PS4 BRIDGE - punto de entrada: video, mando y arranque del hilo de red.
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <atomic>
#include <orbis/libkernel.h>
#include <orbis/VideoOut.h>
#include <orbis/Pad.h>
#include <orbis/UserService.h>
#include <orbis/SystemService.h>
#include "core/log.h"
#include "core/platform.h"
#include "network/server.h"
#include "ui/gfx.h"
#include "ui/screen.h"

#define BUFFERS 2
#define PORT 8080
#define BTN_CROSS 0x4000
#define BTN_SQUARE 0x8000

static void halt() { for (;;) sceKernelUsleep(1000000); }

static Auth auth;
static Server server(auth);
static std::atomic<bool> wanted{true}, serverOn{false};

// Solo este hilo toca los sockets
static void *netThread(void *) {
    for (;;) {
        if (wanted && !server.running()) {
            if (!server.start(PORT)) { logAdd("NO SE PUDO ABRIR EL PUERTO"); wanted = false; }
        } else if (!wanted && server.running()) {
            server.stop();
        }
        serverOn = server.running();
        if (server.running()) server.step(100);
        else sceKernelUsleep(100000);
    }
    return NULL;
}

int main(void) {
    int video = sceVideoOutOpen(ORBIS_VIDEO_USER_MAIN, ORBIS_VIDEO_OUT_BUS_MAIN, 0, 0);
    if (video < 0) halt();

    OrbisKernelEqueue queue;
    if (sceKernelCreateEqueue(&queue, "flip") < 0) halt();
    sceVideoOutAddFlipEvent(queue, video, 0);

    const size_t align = 0x200000;
    const size_t frameSize = (SCREEN_W * SCREEN_H * 4 + align - 1) / align * align;
    off_t offset;
    void *mem = NULL;
    if (sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), frameSize * BUFFERS, align, 3, &offset) < 0) halt();
    if (sceKernelMapDirectMemory(&mem, frameSize * BUFFERS, 0x33, 0, offset, align) < 0) halt();

    void *frames[BUFFERS];
    for (int i = 0; i < BUFFERS; i++) frames[i] = (char *)mem + i * frameSize;

    OrbisVideoOutBufferAttribute attr;
    sceVideoOutSetBufferAttribute(&attr, 0x80000000, 1, 0, SCREEN_W, SCREEN_H, SCREEN_W);
    if (sceVideoOutRegisterBuffers(video, 0, frames, BUFFERS, &attr) != 0) halt();
    sceVideoOutSetFlipRate(video, 0);

    uint32_t *canvas = (uint32_t *)malloc(SCREEN_W * SCREEN_H * 4);
    if (!canvas) halt();

    int user;
    sceUserServiceInitialize(NULL);
    sceUserServiceGetInitialUser(&user);
    scePadInit();
    int pad = scePadOpen(user, 0, 0, NULL);
    if (pad < 0) pad = scePadGetHandle(user, 0, 0);
    sceSystemServiceHideSplashScreen();

    bool randomOk = auth.reset();
    bool webOk = server.loadWeb("/app0/assets/misc");
    std::string firmware = platFirmware();
    platIp();                                    // inicia la red antes de crear el hilo
    // Sin aleatoriedad segura o sin panel no se abre ningun puerto
    wanted = randomOk && webOk;
    pthread_t thread;
    if (pthread_create(&thread, NULL, netThread, NULL) != 0) halt();

    uint32_t previous = 0;
    std::string ip;
    for (int64_t frame = 0;; frame++) {
        OrbisPadData d;
        memset(&d, 0, sizeof(d));
        uint32_t buttons = scePadReadState(pad, &d) == 0 && d.connected ? d.buttons : 0;
        uint32_t pressed = buttons & ~previous;
        previous = buttons;
        if ((pressed & BTN_CROSS) && randomOk && webOk) wanted = !wanted;
        if (pressed & BTN_SQUARE) { randomOk = auth.reset(); logAdd("SESIONES REVOCADAS"); }

        if (frame % 120 == 0) ip = platIp();
        std::vector<std::string> log = logLines();
        ScreenView v;
        v.serverOn = serverOn; v.webOk = webOk; v.randomOk = randomOk;
        v.ip = ip; v.pin = auth.pin(); v.firmware = firmware;
        v.lastEvent = log.empty() ? "" : log.back();
        v.port = PORT; v.sessions = auth.sessions(); v.requests = server.requests;
        v.uptime = platMillis() / 1000;
        drawScreen(canvas, v);

        int buf = frame % BUFFERS;
        memcpy(frames[buf], canvas, SCREEN_W * SCREEN_H * 4);
        sceVideoOutSubmitFlip(video, buf, ORBIS_VIDEO_OUT_FLIP_VSYNC, frame);
        for (;;) {
            OrbisVideoOutFlipStatus status;
            sceVideoOutGetFlipStatus(video, &status);
            if (status.flipArg >= frame) break;
            OrbisKernelEvent ev;
            int count;
            if (sceKernelWaitEqueue(queue, &ev, 1, &count, 0) != 0) break;
        }
    }
}
