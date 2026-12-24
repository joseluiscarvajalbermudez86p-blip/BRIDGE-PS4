// Emparejamiento por PIN y sesiones por token. Nada se guarda en disco.
#pragma once
#include <pthread.h>
#include <stdint.h>
#include <string>
#include <vector>

class Auth {
public:
    enum Result { OK, WRONG_PIN, LOCKED, NO_RANDOM };

    bool reset();                                // PIN nuevo y cierra todas las sesiones
    Result pair(const std::string &pin, uint64_t nowMs, std::string &token);
    bool valid(const std::string &token);
    void logout(const std::string &token);
    std::string pin();
    int sessions();

private:
    static const int MAX_FAILS = 5, MAX_SESSIONS = 4, LOCK_MS = 30000;
    bool newPin();
    pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    std::string pin_;
    std::vector<std::string> tokens;
    int fails = 0;
    uint64_t lockedUntil = 0;
};
