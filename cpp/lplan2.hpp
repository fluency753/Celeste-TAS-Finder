// lplan.hpp: 计划 <-> 逐帧键；从模拟器读取某一计划下标处 Madeline 的内部字段，装进 lite::S
#pragma once
#include "simc.hpp"
#include "lite2.hpp"
typedef std::vector<std::string> Keys;
inline Keys expandK(const std::vector<std::string> &segs) {
    Keys k;
    for (auto &s : segs) {
        size_t p = s.find(',');
        int n = atoi(s.c_str());
        std::string key = p == std::string::npos ? "" : s.substr(p + 1);
        for (int i = 0; i < n; i++)
            k.push_back(key);
    }
    return k;
}
inline std::vector<std::string> compressK(const Keys &k) {
    std::vector<std::string> o;
    for (size_t i = 0; i < k.size();) {
        size_t j = i;
        while (j < k.size() && k[j] == k[i])
            j++;
        o.push_back(std::to_string(j - i) + (k[i].empty() ? "" : "," + k[i]));
        i = j;
    }
    return o;
}
inline Keys planKeys(const std::string &f) {
    JV p = jparse(read_file(f));
    std::vector<std::string> in;
    for (auto &s : p["inputs"].a)
        in.push_back(s.s);
    return expandK(in);
}
inline void anaXY(unsigned n, float &x, float &y) {
    double a = (n >> 1 & 16383) * (2 * 3.14159265358979323846 / 16384), c = std::sin(a), d = -std::cos(a),
           m = std::max(std::fabs(c), std::fabs(d));
    if (n & 1)
        m /= 0.69;
    x = (float)(c / m);
    y = (float)(d / m);
}
inline unsigned anaIdx(float x, float y) {
    double a = std::atan2((double)x, (double)-y);
    long i = std::lround(a * 16384 / (2 * 3.14159265358979323846));
    return (unsigned)(i & 16383) << 1;
}
inline void setAna(lite::In &i, float x, float y) {
    i.an = 1;
    i.fx = x;
    i.fy = y;
    i.mx = x > 0.7f ? 1 : x < -0.7f ? -1 : 0;
    i.my = y > 0.7f ? 1 : y < -0.7f ? -1 : 0;
}
inline unsigned kmask(const std::string &k) {
    unsigned m = 0;
    if (!k.empty() && k[0] == '@')
        return 0x8000u | (unsigned)atoi(k.c_str() + 1);
    if (size_t p = k.find("A:"); p != std::string::npos)
        return kmask(k.substr(0, p)) & ~15u;
    for (char c : k) {
        const char *q = "LRUDJKXYZVG";
        const char *p = strchr(q, c);
        if (c != ',' && p)
            m |= 1u << (p - q);
    }
    return m;
}
inline lite::In toIn(unsigned m, unsigned pm) {
    lite::In i;
    if (m & 0x8000) {
        float x, y;
        anaXY(m & 0x7FFF, x, y);
        setAna(i, x, y);
        return i;
    }
    if (pm & 0x8000)
        pm = 0;
    i.mx = (m >> 1 & 1) - (m & 1);
    i.my = (m >> 3 & 1) - (m >> 2 & 1);
    unsigned pr = m & ~pm;
    i.jc = m & (3 << 4);
    i.jp = pr & (3 << 4);
    i.xc = m & (3 << 6);
    i.xp = pr & (3 << 6);
    i.zc = m & (3 << 8);
    i.zp = pr & (3 << 8);
    i.gc = m >> 10 & 1;
    i.fx = i.mx;
    i.fy = i.my;
    return i;
}
inline lite::In toInK(const std::string &k, unsigned pm) {
    size_t p = k.find("A:");
    if (p == std::string::npos) {
        lite::In i = toIn(kmask(k), pm);
        i.tk = k.find('N') != std::string::npos;
        return i;
    }
    lite::In i = toIn(kmask(k), pm);
    float x = 0, y = 0;
    sscanf(k.c_str() + p, "A:%f:%f", &x, &y);
    setAna(i, x, -y);
    return i;
}
inline std::string anaStr(const std::string &k) {
    if (!k.empty() && k[0] == '!')
        return k.substr(1);
    if (k.empty() || k[0] != '@')
        return k;
    float x, y;
    anaXY(atoi(k.c_str() + 1), x, y);
    char b[64];
    snprintf(b, 64, "A:%.9g:%.9g", x, -y);
    return b;
}
inline void loadPlayer(lite::S &s, const JV &p) {
    auto N = [&](const char *k) {
        return (float)p.get(k)->num();
    };
    auto V = [&](const char *k, int i) {
        return (float)p.get(k)->a[i].num();
    };
    auto B = [&](const char *k) {
        auto q = p.get(k);
        return q->t == JV::BOOL ? q->b : q->n != 0;
    };
    s.x = (int)V("Position", 0);
    s.y = (int)V("Position", 1);
    s.rx = V("movementCounter", 0);
    s.ry = V("movementCounter", 1);
    s.vx = V("Speed", 0);
    s.vy = V("Speed", 1);
    s.st = (int)N("StateMachine.State");
    s.face = p.get("Facing")->s == "Left" ? -1 : 1;
    s.dashes = N("Dashes");
    s.moveX = N("moveX");
    s.duck = B("wasDucking");
    s.og = B("onGround");
    s.wasOg = B("wasOnGround");
    s.autoJ = B("AutoJump");
    s.stam = N("Stamina");
    s.grace = N("jumpGraceTimer");
    s.varT = N("varJumpTimer");
    s.varS = N("varJumpSpeed");
    s.autoT = N("AutoJumpTimer");
    s.dcd = N("dashCooldownTimer");
    s.drcd = N("dashRefillCooldownTimer");
    s.datk = N("dashAttackTimer");
    s.ddx = V("DashDir", 0);
    s.ddy = V("DashDir", 1);
    s.bdx = V("beforeDashSpeed", 0);
    s.maxFall = N("maxFall");
    s.wsT = N("wallSlideTimer");
    s.wsDir = N("wallSlideDir");
    s.wrT = N("wallSpeedRetentionTimer");
    s.wr = N("wallSpeedRetained");
    s.hopW = N("hopWaitX");
    s.hopS = N("hopWaitXSpeed");
    s.fmT = N("forceMoveXTimer");
    s.fmx = N("forceMoveX");
    s.cnm = N("climbNoMoveTimer");
    s.wbT = N("wallBoostTimer");
    s.wbDir = N("wallBoostDir");
    s.lastClimb = N("lastClimbMove");
    s.clx = V("currentLiftSpeed", 0);
    s.cly = V("currentLiftSpeed", 1);
    s.llx = V("lastLiftSpeed", 0);
    s.lly = V("lastLiftSpeed", 1);
    s.lT = N("liftSpeedTimer");
    s.minHold = N("minHoldTimer");
    s.jb = N("Input.Jump.bufferCounter");
    s.xb = N("Input.Dash.bufferCounter");
    s.zb = N("Input.CrouchDash.bufferCounter");
    s.dashOg = B("dashStartedOnGround");
    if (auto q = p.get("JustRespawned"))
        s.jr = q->t == JV::BOOL ? q->b : q->n != 0;
    if (auto q = p.get("Engine.FreezeTimer")) {
        double z = q->num();
        s.freeze = z > 1e-6 ? (int)std::ceil(z / 0.0166667 - 1e-3) : 0;
    }  // 进房时还没走完的冻结帧
    if (auto q = p.get("launchApproachX"))
        if (q->t == JV::NUM) {
            s.laOn = true;
            s.lax = (float)q->n;
        }
    if (s.st == 19) {
        s.sfT = N("starFlyTimer");
        s.sfL = N("starFlySpeedLerp");
        s.sfdx = V("starFlyLastDir", 0);
        s.sfdy = V("starFlyLastDir", 1);
        s.sfN = B("starFlyTransforming") ? 1 : 100;
    }  // 羽毛里进房
    if (lite::S::SK)
        if (auto q = p.get("Engine.TimeRate"))
            s.sk9.tr = (float)q->num();
    if (lite::S::SN9)
        s.sn9 = lite::SNB();
    if (lite::S::OS) {
        s.os9 = lite::OSB();
        if (auto q = p.get("Engine.TimeRate"))
            s.os9.tr = (float)q->num();
    }
    if (s.datk == 0)
        s.datk = -1e-20f;
    if (auto q = p.get("gliderBoostTimer")) {
        s.gbT = std::max(0.f, (float)q->num());
        s.gby = V("gliderBoostDir", 1);
        s.hcd = B("holdCannotDuck");
        s.wmu = B("windMovedUp");
    }
    if (auto q = p.get("dreamDashCanEndTimer"))
        s.ddT = (float)q->num();
    if (auto q = p.get("dreamJump"))
        s.dj = q->t == JV::BOOL ? q->b : q->n != 0;
    // 冲刺走到第几帧没有字段可读，从冲刺冷却倒推：起冲那帧冷却 0.2，下一帧给速度并开始计 0.15 秒
    if (s.st == 5 && (s.ddx != 0 || s.ddy != 0)) {
        s.coph = 3;
        s.cow = 0;
    } else if (s.st == 2 || s.st == 5) {
        int m = (int)std::lround((0.2 - s.dcd) * 60);
        if (m <= 0) {
            s.coph = 2;
            s.cow = 0;
        } else {
            s.coph = 3;
            s.cow = 0.15f;
            for (int i = 1; i < m; i++)
                s.cow -= 0.0166667f;
        }
    }
}
inline JV simPlayer(const std::string &state, const Keys &pre) {
    Relay r;
    r.request("{\"snapshot\":{\"format\":\"celeste-sim-checkpoint/1\",\"inputs\":" + inputs_json(compressK(pre)) +
              ",\"base\":" + compact_json(read_file(state)) + "}}");
    return jparse(r.request("{\"inputs\":[],\"player\":true,\"time\":true}"));
}
inline void initWorld(lite::S &s, const lite::World &W) {
    if (getenv("HOT"))
        s.hot = atoi(getenv("HOT"));
    for (size_t i = 0; i < W.snk.size(); i++)
        s.spy[i] = (int)W.snk[i].y;
    for (size_t i = 0; i < W.mps.size(); i++)
        s.mp[i] = W.mpA[i];
    for (size_t i = 0; i < W.flb.size(); i++) {
        s.F(i).x = (int)W.flb[i].r.x;
        s.F(i).y = (int)W.flb[i].r.y;
    }
    s.tsi = W.tsOff;
    for (int i = 0; i < W.pfN; i++)
        s.pf[i] = W.pfA[i];
    if (W.casN)
        s.cs = W.casA;
    if (W.skN)
        s.sk9 = W.skA;
    if (W.fbSet) {
        s.fbM = W.fbA.M;
        for (int i = 0; i < 10; i++) {
            s.fbP[i] = W.fbA.P[i];
            s.fbB[i] = W.fbA.B[i];
        }
    }
    for (size_t i = 0; i < W.mbs.size(); i++) {
        s.mb[i].x = (int)W.mbs[i].r.x;
        s.mb[i].y = (int)W.mbs[i].r.y;
    }
    for (size_t i = 0; i < W.bbs.size(); i++) {
        s.bb[i].x = (int)W.bbs[i].r.x;
        s.bb[i].y = (int)W.bbs[i].r.y;
    }
    for (size_t i = 0; i < W.sbs.size(); i++) {
        s.sb[i].x = W.sbs[i].r.x;
        s.sb[i].y = W.sbs[i].r.y;
    }
    for (size_t i = 0; i < W.gates.size(); i++) {
        s.g[i].h = W.gates[i].h;
        s.g[i].dh = W.gates[i].h;
    }
    for (size_t i = 0; i < W.zips.size(); i++) {
        s.z[i].x = (int)W.zips[i].r.x;
        s.z[i].y = (int)W.zips[i].r.y;
    }
    for (size_t i = 0; i < W.kev.size(); i++) {
        s.k[i].x = (int)W.kev[i].r.x;
        s.k[i].y = (int)W.kev[i].r.y;
    }
    s.wx = W.wtx == 0 ? 0 : W.w0;
    s.wto = W.wtx;
}
