#include "log.h"
#include "platform.h"
#include <pthread.h>
#include <stdio.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static std::vector<std::string> lines;

void logAdd(const std::string &line) {
    char t[24];
    snprintf(t, sizeof(t), "[%llu s] ", (unsigned long long)(platMillis() / 1000));
    pthread_mutex_lock(&lock);
    if (lines.size() >= 50) lines.erase(lines.begin());
    lines.push_back(t + line);
    pthread_mutex_unlock(&lock);
}

std::vector<std::string> logLines() {
    pthread_mutex_lock(&lock);
    std::vector<std::string> copy = lines;
    pthread_mutex_unlock(&lock);
    return copy;
}
