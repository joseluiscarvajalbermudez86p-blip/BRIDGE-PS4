#include "files.h"
#include "../core/log.h"
#include "../core/platform.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

namespace files {
static const size_t MAX_LIST = 2000, MAX_RESULTS = 200, MAX_VISITED = 5000, MAX_JOBS = 20;
static std::vector<Job> queue;
static int in = -1, out = -1;

static bool under(const std::string &p, const std::string &root) {
    return p == root || (p.size() > root.size() && p.compare(0, root.size(), root) == 0 && p[root.size()] == '/');
}

bool isRoot(const std::string &path) {
    for (auto &r : platRoots()) if (path == r.path) return true;
    return false;
}

bool allowed(const std::string &path, bool write) {
    if (path.empty() || path.size() > 1000 || path.back() == '/') return false;
    for (unsigned char c : path) if (c < 32 || c == 127) return false;
    for (auto &r : platRoots()) {
        if (!under(path, r.path) || (write && !r.writable)) continue;
        for (size_t start = r.path.size(); start < path.size();) {
            size_t end = path.find('/', start + 1);
            if (end == std::string::npos) end = path.size();
            std::string part = path.substr(start + 1, end - start - 1);
            if (part.empty() || part == "." || part == "..") return false;
            struct stat st;
            if (lstat(path.substr(0, end).c_str(), &st) == 0 && S_ISLNK(st.st_mode)) return false;
            start = end;
        }
        return true;
    }
    return false;
}

bool exists(const std::string &path) {
    struct stat st;
    return lstat(path.c_str(), &st) == 0;
}

bool info(const std::string &path, Entry &e) {
    struct stat st;
    if (lstat(path.c_str(), &st) != 0 || !(S_ISDIR(st.st_mode) || S_ISREG(st.st_mode))) return false;
    e.path = path;
    e.name = path.substr(path.rfind('/') + 1);
    e.dir = S_ISDIR(st.st_mode);
    e.size = e.dir ? 0 : (uint64_t)st.st_size;
    e.time = st.st_mtime;
    return true;
}

bool list(const std::string &dir, std::vector<Entry> &result) {
    std::vector<std::string> names;
    if (!allowed(dir, false) || !platList(dir, names, MAX_LIST)) return false;
    for (auto &n : names) {
        Entry e;
        if (info(dir + "/" + n, e)) result.push_back(e);
    }
    return true;
}

static std::string lower(std::string s) {
    for (char &c : s) c = tolower((unsigned char)c);
    return s;
}

std::vector<Entry> search(const std::string &dir, const std::string &text, const std::string &suffix) {
    std::vector<Entry> found;
    std::vector<std::string> pending{dir};
    std::string want = lower(text), end = lower(suffix);
    size_t visited = 0;
    for (size_t i = 0; i < pending.size() && found.size() < MAX_RESULTS && visited < MAX_VISITED; i++) {
        std::vector<Entry> entries;
        if (!list(pending[i], entries)) continue;
        for (auto &e : entries) {
            visited++;
            if (e.dir) { if (pending.size() < 500) pending.push_back(e.path); continue; }
            std::string n = lower(e.name);
            if (n.find(want) == std::string::npos || n.size() < end.size() ||
                n.compare(n.size() - end.size(), end.size(), end) != 0) continue;
            if (found.size() < MAX_RESULTS) found.push_back(e);
        }
    }
    return found;
}

const char *makeDir(const std::string &p) {
    if (!allowed(p, true)) return "forbidden";
    if (exists(p)) return "exists";
    return mkdir(p.c_str(), 0777) == 0 ? "" : "io";
}

const char *remove(const std::string &p) {
    Entry e;
    if (!allowed(p, true) || isRoot(p)) return "forbidden";
    if (!info(p, e)) return "not_found";
    if (e.dir) return rmdir(p.c_str()) == 0 ? "" : "not_empty";
    return unlink(p.c_str()) == 0 ? "" : "io";
}

static const char *enqueue(const std::string &from, const std::string &to, uint64_t size, bool removeSource) {
    size_t waiting = 0;
    for (auto &j : queue) {
        bool active = j.state[0] == 'p' || j.state[0] == 'c';
        if (active && (j.to == to)) return "exists";
        waiting += active;
    }
    if (waiting >= MAX_JOBS) return "queue_full";
    if (queue.size() >= MAX_JOBS)
        for (size_t i = 0; i < queue.size(); i++)
            if (queue[i].state[0] != 'p' && queue[i].state[0] != 'c') { queue.erase(queue.begin() + i); break; }
    queue.push_back({from, to, 0, size, removeSource, "pendiente"});
    return "";
}

const char *copy(const std::string &from, const std::string &to) {
    Entry e;
    if (!allowed(from, false) || !allowed(to, true)) return "forbidden";
    if (!info(from, e) || e.dir) return "not_file";
    if (exists(to)) return "exists";
    return enqueue(from, to, e.size, false);
}

const char *move(const std::string &from, const std::string &to) {
    Entry e;
    if (!allowed(from, true) || !allowed(to, true) || isRoot(from)) return "forbidden";
    if (!info(from, e)) return "not_found";
    if (exists(to)) return "exists";
    if (e.dir && under(to, from)) return "forbidden";
    if (rename(from.c_str(), to.c_str()) == 0) return "";
    if (errno != EXDEV || e.dir) return "io";       // otro disco: copiar y borrar
    return enqueue(from, to, e.size, true);
}

const std::vector<Job> &jobs() { return queue; }

static Job *current() {
    for (auto &j : queue) if (j.state[0] == 'c' || j.state[0] == 'p') return &j;
    return nullptr;
}

bool busy() { return current() != nullptr; }

static void finish(Job &j, const char *state) {
    if (in >= 0) close(in);
    if (out >= 0) close(out);
    in = out = -1;
    j.state = state;
    if (state[0] == 'e') unlink((j.to + ".part").c_str());
    logAdd(std::string("COPIA ") + state + ": " + j.to);
}

void work() {
    Job *j = current();
    if (!j) return;
    std::string part = j->to + ".part";
    if (j->state[0] == 'p') {
        in = open(j->from.c_str(), O_RDONLY);
        out = in < 0 ? -1 : open(part.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0666);
        if (out < 0) {                              // no borrar un .part ajeno
            if (in >= 0) close(in);
            in = -1;
            j->state = "error";
            return;
        }
        j->state = "copiando";
    }
    static char buf[256 * 1024];
    ssize_t n = read(in, buf, sizeof(buf));
    if (n < 0 || (n > 0 && write(out, buf, n) != n)) return finish(*j, "error");
    j->done += n;
    if (n > 0) return;
    if (j->done != j->total || exists(j->to) || rename(part.c_str(), j->to.c_str()) != 0) return finish(*j, "error");
    if (j->removeSource) unlink(j->from.c_str());
    finish(*j, "lista");
}

void cancelJobs() {
    Job *j;
    while ((j = current())) {
        if (j->state[0] == 'c') finish(*j, "error");
        else j->state = "error";
    }
}
}
