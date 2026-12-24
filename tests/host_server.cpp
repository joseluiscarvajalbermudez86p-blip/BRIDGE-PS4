// Arranca el servidor real en el PC e imprime el PIN vigente.
#include <stdio.h>
#include "../src/network/server.h"

int main() {
    Auth auth;
    Server server(auth);
    if (!auth.reset() || !server.loadWeb("web") || !server.start(8080)) return 1;
    std::string shown;
    for (;;) {
        if (auth.pin() != shown) { shown = auth.pin(); printf("PIN %s\n", shown.c_str()); fflush(stdout); }
        server.step(50);
    }
}
