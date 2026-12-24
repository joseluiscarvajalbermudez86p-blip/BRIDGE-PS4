#include "auth.h"
#include "../core/platform.h"
#include <stdio.h>

namespace {
struct Guard {
    pthread_mutex_t &m;
    Guard(pthread_mutex_t &m) : m(m) { pthread_mutex_lock(&m); }
    ~Guard() { pthread_mutex_unlock(&m); }
};

// Comparacion en tiempo constante
bool same(const std::string &a, const std::string &b) {
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); i++) diff |= a[i] ^ b[i];
    return diff == 0;
}
}

bool Auth::newPin() {
    uint32_t n;
    do {
        if (!platRandom(&n, sizeof(n))) { pin_.clear(); return false; }
    } while (n >= 4294000000u);                  // evita sesgo del modulo
    char s[8];
    snprintf(s, sizeof(s), "%06u", n % 1000000u);
    pin_ = s;
    return true;
}

bool Auth::reset() {
    Guard g(lock);
    tokens.clear();
    fails = 0;
    lockedUntil = 0;
    return newPin();
}

Auth::Result Auth::pair(const std::string &pin, uint64_t nowMs, std::string &token) {
    Guard g(lock);
    if (pin_.empty()) return NO_RANDOM;
    if (nowMs < lockedUntil) return LOCKED;
    if (!same(pin, pin_)) {
        if (++fails >= MAX_FAILS) {
            fails = 0;
            lockedUntil = nowMs + LOCK_MS;
            newPin();
            return LOCKED;
        }
        return WRONG_PIN;
    }
    unsigned char raw[32];
    if (!platRandom(raw, sizeof(raw))) return NO_RANDOM;
    static const char *hex = "0123456789abcdef";
    token.clear();
    for (unsigned char b : raw) { token += hex[b >> 4]; token += hex[b & 15]; }
    if ((int)tokens.size() >= MAX_SESSIONS) tokens.erase(tokens.begin());
    tokens.push_back(token);
    fails = 0;
    newPin();                                    // cada PIN sirve una sola vez
    return OK;
}

bool Auth::valid(const std::string &token) {
    Guard g(lock);
    bool found = false;
    for (auto &t : tokens) found |= same(t, token);
    return found;
}

void Auth::logout(const std::string &token) {
    Guard g(lock);
    for (size_t i = 0; i < tokens.size(); i++)
        if (same(tokens[i], token)) { tokens.erase(tokens.begin() + i); return; }
}

std::string Auth::pin() { Guard g(lock); return pin_; }
int Auth::sessions() { Guard g(lock); return (int)tokens.size(); }
