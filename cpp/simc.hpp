// 模拟器的 C++ 客户端：每个 Relay 开一个 `celeste-sim serve` 子进程，一行一个 JSON 请求，一行一个 JSON 回复。
// 环境变量：SIMC_EXE 是模拟器程序的位置；SIMC_STDERR=1 时保留它的标准错误。
#pragma once
#include "json.hpp"
#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <atomic>
#include <thread>
#include <chrono>
#include <random>
#include <stdexcept>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <spawn.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cerrno>
#include <filesystem>

extern char **environ;

inline std::string read_file(const std::string &p) {
    std::ifstream f(p, std::ios::binary);
    if (!f)
        throw std::runtime_error("cannot read " + p);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}
inline void write_file(const std::string &p, const std::string &s) {
    std::string tmp = p + ".tmp" + std::to_string(getpid());
    {
        std::ofstream f(tmp, std::ios::binary);
        f << s;
    }
    std::rename(tmp.c_str(), p.c_str());
}

enum St { S_NORMAL = 0, S_CLIMB = 1, S_DASH = 2, S_OTHER = 9, S_NONE = -1 };
inline int st_code(const std::string &s) {
    if (s == "Normal")
        return 0;
    if (s == "Climb")
        return 1;
    if (s == "Dash")
        return 2;
    if (s == "Launch")
        return 7;
    if (s == "Boost")
        return 4;
    if (s == "DreamDash")
        return 9;
    if (s == "RedDash")
        return 5;
    if (s == "HitSquash")
        return 6;
    if (s == "Dummy")
        return 11;
    if (s == "IntroRespawn")
        return 14;
    return 9;
}

struct Fr {
    int frame = 0;
    float x = 0, y = 0, vx = 0, vy = 0;
    int st = -1;
    int dashes = 0;
    bool og = false;
    bool has = false;
    std::string sname;
};
struct Ev {
    int frame;
    std::string kind, detail;
};
struct Res {
    std::string stop, detail, room, digest, digestWorld, digestPlayer;
    bool transitioning = false;
    long long time = 0;
    int count = 0;
    std::vector<long long> times;
    std::vector<Fr> fr;
    std::vector<Ev> ev;
};

inline Res parse_res(const JV &d) {
    Res r;
    if (auto ok = d.get("ok"); ok && !ok->b)
        throw std::runtime_error("sim error: " + (d.get("error") ? d["error"].s : std::string("?")));
    r.stop = d["stop"].s;
    if (auto v = d.get("detail"); v && v->t == JV::STR)
        r.detail = v->s;
    if (auto v = d.get("room"); v && v->t == JV::STR)
        r.room = v->s;
    if (auto v = d.get("transitioning"))
        r.transitioning = v->b;
    if (auto v = d.get("digest"); v && v->t == JV::STR)
        r.digest = v->s;
    if (auto v = d.get("digestWorld"); v && v->t == JV::STR)
        r.digestWorld = v->s;
    if (auto v = d.get("digestPlayer"); v && v->t == JV::STR)
        r.digestPlayer = v->s;
    if (auto v = d.get("time"); v && v->t == JV::NUM)
        r.time = (long long)v->n;
    if (auto v = d.get("count"); v && v->t == JV::NUM)
        r.count = (int)v->n;
    if (auto v = d.get("times"))
        for (auto &t : v->a)
            r.times.push_back((long long)t.n);
    for (auto &row : d["frames"].a) {
        Fr f;
        f.frame = (int)row.a[0].n;
        if (row.a.size() >= 8) {
            f.has = true;
            f.x = (float)row.a[1].n;
            f.y = (float)row.a[2].n;
            f.vx = (float)row.a[3].n;
            f.vy = (float)row.a[4].n;
            f.sname = row.a[5].s;
            f.st = st_code(f.sname);
            f.dashes = (int)row.a[6].n;
            f.og = row.a[7].num() != 0;
        }
        r.fr.push_back(f);
    }
    if (auto ev = d.get("events"))
        for (auto &e : ev->a) {
            Ev x;
            x.frame = (int)e.a[0].n;
            x.kind = e.a[1].t == JV::STR ? e.a[1].s : "";
            if (e.a.size() > 2 && e.a[2].t == JV::STR)
                x.detail = e.a[2].s;
            r.ev.push_back(x);
        }
    return r;
}

inline std::string simc_tmpdir() {
    const char *t = getenv("TMPDIR");
    std::string d = std::string(t && *t ? t : "/tmp") + "/simc";
    mkdir(d.c_str(), 0700);
    return d;
}

class Relay {  // one serve child process; not thread safe (one per lane)
public:
    pid_t pid = -1;
    int wfd = -1, rfd = -1;
    std::string rbuf, tmpfile;
    Relay() { spawn(); }
    Relay(const Relay &) = delete;
    Relay &operator=(const Relay &) = delete;
    ~Relay() { cleanup(); }
    void spawn() {
        signal(SIGPIPE, SIG_IGN);
        const char *exe = getenv("SIMC_EXE");
        if (!exe || !*exe)
            exe = "celeste-sim";
        int in[2], out[2];
        if (pipe2(in, O_CLOEXEC) || pipe2(out, O_CLOEXEC))
            throw std::runtime_error("pipe failed");
        posix_spawn_file_actions_t fa;
        posix_spawn_file_actions_init(&fa);
        posix_spawn_file_actions_adddup2(&fa, in[0], 0);
        posix_spawn_file_actions_adddup2(&fa, out[1], 1);
        if (!getenv("SIMC_STDERR"))
            posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
        std::vector<std::string> envs;
        for (char **e = environ; *e; e++)
            if (strncmp(*e, "DOTNET_EnableDiagnostics=", 25))
                envs.push_back(*e);
        envs.push_back("DOTNET_EnableDiagnostics=0");
        std::vector<char *> envp;
        for (auto &s : envs)
            envp.push_back(s.data());
        envp.push_back(nullptr);
        char *argv[] = {(char *)exe, (char *)"serve", nullptr};
        int rc = posix_spawn(&pid, exe, &fa, nullptr, argv, envp.data());
        posix_spawn_file_actions_destroy(&fa);
        ::close(in[0]);
        ::close(out[1]);
        if (rc) {
            ::close(in[1]);
            ::close(out[0]);
            pid = -1;
            throw std::runtime_error(std::string("spawn failed: ") + strerror(rc));
        }
        wfd = in[1];
        rfd = out[0];
    }
    void cleanup() {
        if (wfd >= 0)
            ::close(wfd);
        wfd = -1;  // EOF on stdin ends serve
        if (pid > 0) {
            int st;
            bool done = false;
            for (int i = 0; i < 200 && !done; i++) {
                if (waitpid(pid, &st, WNOHANG) == pid)
                    done = true;
                else
                    usleep(10000);
            }
            if (!done) {
                kill(pid, SIGKILL);
                waitpid(pid, &st, 0);
            }
            pid = -1;
        }
        if (rfd >= 0)
            ::close(rfd);
        rfd = -1;
        if (!tmpfile.empty()) {
            unlink(tmpfile.c_str());
            tmpfile.clear();
        }
    }
    std::string state_file() {  // per-relay temp file for inline states
        if (tmpfile.empty()) {
            static std::atomic<long> n{0};
            tmpfile = simc_tmpdir() + "/st_" + std::to_string(getpid()) + "_" + std::to_string(n++) + ".json";
        }
        return tmpfile;
    }
    std::string request(const std::string &line_in) {
        if (pid <= 0)
            throw std::runtime_error("simulator not running");
        std::string conv;
        const std::string *data = &line_in;
        if (line_in.compare(0, 12, "{\"snapshot\":") == 0) {  // relay-only inline snapshot -> file
            size_t e = line_in.find_last_of('}');
            std::string path = state_file();
            {
                std::ofstream f(path, std::ios::binary | std::ios::trunc);
                f.write(line_in.data() + 12, (std::streamsize)(e - 12));
                if (!f)
                    throw std::runtime_error("cannot write " + path);
            }
            conv = "{\"state\":\"" + path + "\"}";
            data = &conv;
        }
        send_line(*data);
        return read_line();
    }
    void send_line(const std::string &s) {
        size_t off = 0;
        while (off < s.size()) {
            ssize_t n = ::write(wfd, s.data() + off, s.size() - off);
            if (n < 0) {
                if (errno == EINTR)
                    continue;
                throw std::runtime_error("simulator write failed (process exited?)");
            }
            off += (size_t)n;
        }
        if (s.empty() || s.back() != '\n') {
            char nl = '\n';
            while (::write(wfd, &nl, 1) < 0)
                if (errno != EINTR)
                    throw std::runtime_error("simulator write failed");
        }
    }
    std::string read_line() {
        size_t scan = 0;
        for (;;) {
            size_t p = rbuf.find('\n', scan);
            if (p != std::string::npos) {
                std::string line = rbuf.substr(0, p);
                rbuf.erase(0, p + 1);
                return line;
            }
            scan = rbuf.size();
            char buf[1 << 16];
            ssize_t n = ::read(rfd, buf, sizeof buf);
            if (n < 0) {
                if (errno == EINTR)
                    continue;
                throw std::runtime_error("simulator read failed");
            }
            if (n == 0)
                throw std::runtime_error("simulator process exited");
            rbuf.append(buf, (size_t)n);
        }
    }
};

inline std::string compact_json(std::string s) {
    for (auto &c : s)
        if (c == '\n' || c == '\r')
            c = ' ';
    while (!s.empty() && (s.back() == ' '))
        s.pop_back();
    return s;
}

inline std::string inputs_json(const std::vector<std::string> &in) {
    std::string o = "[";
    for (size_t i = 0; i < in.size(); i++) {
        if (i)
            o += ',';
        o += '"';
        o += in[i];
        o += '"';
    }
    return o + "]";
}

inline std::string abs_path(const std::string &p) {
    std::error_code ec;
    auto a = std::filesystem::absolute(p, ec);
    return ec ? p : a.string();
}

class Sim {
public:
    Relay relay;
    JV info;
    std::string state_text;  // only set by load_text
    Sim() {}
    explicit Sim(const std::string &path) { load(path); }
    void load(const std::string &path) {  // file loads go straight to serve (no copy)
        std::string r = relay.request("{\"state\":\"" + abs_path(path) + "\"}");
        JV d = jparse(r);
        if (!d["ok"].b)
            throw std::runtime_error("load failed: " + r.substr(0, 500));
        info = d["info"];
    }
    void load_text(const std::string &txt) {
        state_text = compact_json(txt);
        std::string r = relay.request("{\"snapshot\":" + state_text + "}");
        JV d = jparse(r);
        if (!d["ok"].b)
            throw std::runtime_error("load failed: " + r.substr(0, 500));
        info = d["info"];
    }
    Res run(const std::vector<std::string> &in, bool stopDeath = true, bool stopRoom = true) {
        std::string req = "{\"inputs\":" + inputs_json(in) + ",\"stop_on_death\":" + (stopDeath ? "true" : "false") +
                          ",\"stop_on_room\":" + (stopRoom ? "true" : "false") + "}";
        return parse_res(jparse(relay.request(req)));
    }
    std::vector<Res> batch(const std::vector<std::vector<std::string>> &ins, bool stopDeath = true,
                           bool stopRoom = true) {
        std::string req = "{\"batch\":[";
        for (size_t i = 0; i < ins.size(); i++) {
            if (i)
                req += ',';
            req += "{\"inputs\":" + inputs_json(ins[i]) + ",\"stop_on_death\":" + (stopDeath ? "true" : "false") +
                   ",\"stop_on_room\":" + (stopRoom ? "true" : "false") + "}";
        }
        req += "]}";
        std::string resp = relay.request(req);
        JV d = jparse(resp);
        if (!d["ok"].b)
            throw std::runtime_error("batch failed: " + resp.substr(0, 500));
        std::vector<Res> out;
        for (auto &r : d["results"].a)
            out.push_back(parse_res(r));
        return out;
    }
};
