// beam.hpp: 在 lite 模型上的逐帧束搜索（按格子留多样性），结果转成计划键。
#pragma once
#include "lplan2.hpp"
#include <functional>
#include <thread>
#include <atomic>
#include <mutex>
#include <chrono>
#include <unordered_map>
#include "mem2.hpp"
namespace beam2 {
using namespace lite;
// 动作 1 字节对齐成 16 位：mx+1 (2) my+1 (2) j(2: 0 松 1 按住 2 新按) g(1) x(1) z(1)
typedef uint32_t Act;
inline Act mk(int mx, int my, int j, int g, int x = 0, int z = 0) {
    return (mx + 1) | (my + 1) << 2 | j << 4 | g << 6 | x << 7 | z << 8;
}
struct Node {
    bool pj = false;
    S s;
};  // pj 放前面：状态按房间截短存的时候它还在
inline In dec(Act a, bool pj) {
    In i;
    if (a & 0x8000) {
        float x, y;
        anaXY(a & 0x7FFF, x, y);
        setAna(i, x, y);
        return i;
    }
    i.mx = (a & 3) - 1;
    i.my = (a >> 2 & 3) - 1;
    int j = a >> 4 & 3;
    i.jc = j > 0;
    i.jp = j == 2 || (j == 1 && !pj);
    i.gc = a >> 6 & 1;
    i.xp = i.xc = a >> 7 & 1;
    i.zp = i.zc = a >> 8 & 1;
    i.tk = a >> 9 & 1;
    i.fx = i.mx;
    i.fy = i.my;
    return i;
}
inline bool paused(const World &W, const S &s) {
    return !W.pz.empty() && s.freeze <= 0 && s.igt + 1 >= 0 && s.igt + 1 < (int)W.pz.size() && W.pz[s.igt + 1];
}
inline void apply(const LSim &m, Node &n, Act a) {
    if (paused(m.W, n.s)) {
        m.step(n.s, In());
        n.pj = false;
        return;
    }
    In i = dec(a, n.pj);
    m.step(n.s, i);
    n.pj = i.jc; /* 原来恒为假：“按住”会被当成重新按下，贴墙时按住跳就变成蹬墙 */
    if (n.s.freeze) {
        In h = i;
        h.jp = h.xp = h.zp = false;
        while (n.s.freeze)
            m.step(n.s, h);
    }
}
// 换房那一帧游戏改写的字段：向上 横速清零、竖速 -105；向下 竖速不小于 0（Player.BeforeUpTransition / BeforeDownTransition）
inline void fixExit(S &s) {
    const bool kp = s.st == RDASH || s.st == 18 || s.st == STAR;  // 红泡泡、羽毛里换房不改状态
    if (s.exit == 3 && kp) {
        if (s.st != RDASH)
            s.vx = 0;
        s.dcd = 0.2f;
    } else if (kp) {
    } else if (s.exit == 3) {
        s.vx = 0;
        s.vy = s.varS = -105;
        s.st = NORMAL;
        s.autoJ = true;
        s.autoT = 0;
        s.varT = 0.2f;
        s.dcd = 0.2f;
        s.coph = 0;
        s.cow = 0;
    } else if (s.exit == 4) {
        s.st = NORMAL;
        s.vy = std::max(0.f, s.vy);
        s.autoJ = false;
        s.varT = 0;
        s.coph = 0;
        s.cow = 0;
    }
}
#define HAS(a) (S::CP > offsetof(S, a))  // 这间房的状态存不存这一项；没有的不许读（那里是别的状态的内存）
inline bool glNear(const S &s, int pad) {
    if (!HAS(gl))
        return false;
    for (auto &g : s.gl)
        if ((g.ph == 1 || g.ph == 3) && g.cT <= DT &&
            hit(s.x - 4 - pad, s.y - 11 - pad, 8 + 2 * pad, 11 + 2 * pad, g.x - 10, g.y - 16, 20, 22))
            return true;
    return false;
}  // 水母够得着
inline bool thNear(const S &s, int pad) {
    if (!s.hold && glNear(s, pad))
        return true;
    return s.th && !s.hold && s.tcT <= DT &&
           hit(s.x - 4 - pad, s.y - 11 - pad, 8 + 2 * pad, 11 + 2 * pad, s.tx - 8, s.ty - 16, 16, 22);
}
struct Opt {
    bool nd = false;
    bool climb = true, up = false, duck = false, demo = true, neutralJ = true;
};
inline void genStar(const S &s, std::vector<Act> &o) {
    if (s.sfN < SFN - 1) {
        o.push_back(mk(0, 0, 0, 0));
        return;
    }
    if (s.sfN == SFN - 1) {
        for (int a = -1; a <= 1; a++)
            for (int b = -1; b <= 1; b++)
                if (a || b)
                    o.push_back(mk(a, b, 0, 0));
        for (int i = 0; i < 64; i++)
            if (i % 8)
                o.push_back(0x8000 | (i * 256) << 1);
        return;
    }
    double th = std::atan2((double)s.vx, (double)-s.vy);
    static const double F = 5.5850534 * 0.0166667, d[] = {0, F / 4, -F / 4, F / 2, -F / 2, 0.3, -0.3};
    bool last = s.sfT <= DT * 1.5f;
    for (double q : d) {
        long i = std::lround((th + q) * 16384 / (2 * 3.14159265358979323846));
        o.push_back(0x8000 | (unsigned)(i & 16383) << 1 | (last ? 1 : 0));
    }
    if (s.dashes > 0 && s.dcd <= DT) {
        o.push_back(mk(0, 0, 0, 0, 1));
        o.push_back(mk(0, 0, 0, 0, 0, 1));
    }
}
// 手里拿着水母：上下键管落得快慢，松手 = 扔（按着下是放下）；不能冲不能爬
inline void genGl(const LSim &m, const Node &n, std::vector<Act> &o) {
    const S &s = n.s;
    bool og = s.vy >= 0 && m.onGr(s, s.x, s.y), jc = s.varT > 0 || (std::fabs(s.vy) < 40 && !s.autoJ),
         jp = og || s.grace > DT || m.wjc(s, -1) || m.wjc(s, 1) || m.wat(s, 3), sl = !og && s.vy > -45,
         rel = s.minHold <= DT;
    for (int mx = -1; mx <= 1; mx++)
        for (int j = 0; j <= 2; j++) {
            if (j == 1 && (!jc || og))
                continue;
            if (j == 2 && !jp)
                continue;
            o.push_back(mk(mx, 0, j, 1));
            if (sl) {
                o.push_back(mk(mx, 1, j, 1));
                o.push_back(mk(mx, -1, j, 1));
            }
            if (rel) {
                o.push_back(mk(mx, 0, j, 0));
                o.push_back(mk(mx, 1, j, 0));
            }
        }
    if (og && !rel)
        for (int mx = -1; mx <= 1; mx++)
            o.push_back(mk(mx, 1, 0, 1));
}
static const bool FACE = getenv("FACE") != nullptr;
inline void gen(const LSim &m, const Node &n, std::vector<Act> &o, const Opt &op) {
    const S &s = n.s;
    o.clear();
    if (m.W.skS || m.W.osS || !m.W.dts.empty())
        m.setDT(s); /* 有慢动作的房间：各个状态的一帧不一样长，拿来比之前先定好 */
    bool near = thNear(s, 8);
    if (s.st == PICKUP) {
        o.push_back(mk(0, 0, 0, 1));
        if (n.pj)
            o.push_back(mk(0, 0, 1, 1));
        return;
    }
    bool wl = m.wjc(s, -1), wr = m.wjc(s, 1), wall = wl || wr;
    if (s.st == DASH) {
        bool can = s.grace > DT || wall || m.onGr(s, s.x, s.y);
        if (s.coph == 2 && s.cow <= 0) {
            for (int mx = -1; mx <= 1; mx++)
                for (int my = -1; my <= 1; my++)
                    if (mx || my) {
                        o.push_back(mk(mx, my, 0, 0));
                        if (mx && m.W.hasSwap && !s.hold)
                            for (size_t q = 0; q < m.W.sbs.size(); q++)
                                if (hit(s.x + mx - 4, s.y - m.ph(s), 8, m.ph(s), s.sb[q].x, s.sb[q].y, m.W.sbs[q].r.w,
                                        m.W.sbs[q].r.h)) {
                                    o.push_back(mk(mx, my, 0, 1));
                                    break;
                                }
                        if (s.grace > DT || m.onGr(s, s.x, s.y))
                            if (my == 0 || my == 1) {
                                if (mx)
                                    o.push_back(mk(mx, 0, 2, 0));
                            }
                    }
            return;
        }
        o.push_back(mk(0, 0, 0, 0));
        for (int mx = -1; mx <= 1; mx += 2)
            if (mx != s.face && (m.climbChk(s, mx, 0) || m.climbChk(s, mx, 4) || m.wjc(s, mx) || FACE))
                o.push_back(mk(mx, 0, 0, 0));
        if (near)
            o.push_back(mk(0, 0, 0, 1));
        if (n.pj)
            o.push_back(mk(0, 0, 1, 0));
        if (can)
            for (int mx = -1; mx <= 1; mx++) {
                o.push_back(mk(mx, 0, 2, 0));
                if (wall && op.climb)
                    o.push_back(mk(mx, 0, 2, 1));
                if (near)
                    o.push_back(mk(mx, 0, 2, 1));
            }
        return;
    }
    if (s.st == CLIMB) {
        for (int my = -1; my <= 1; my++)
            o.push_back(mk(0, my, 0, 1));
        o.push_back(mk(0, 0, 0, 0));
        for (int mx = -1; mx <= 1; mx++)
            o.push_back(mk(mx, 0, 2, 1));
        if (s.dashes > 0 && s.dcd <= DT) {
            o.push_back(mk(0, 0, 0, 1, 1));
            if (op.demo)
                o.push_back(mk(0, 0, 0, 1, 0, 1));
        }
        return;
    }
    if (s.st == ATTRACT || s.st == DUM) {
        o.push_back(mk(0, 0, 0, 0));
        if (s.lk == 9 && !s.og && (s.varT > 0 || std::fabs(s.vy) < 55))
            o.push_back(mk(0, 0, 1, 0));
        return;
    }  // 按下杂物开关以后那 91 帧：按不按住跳，窜得多高、落得多快不一样
    if (s.st == SWIM) {
        for (int mx = -1; mx <= 1; mx++)
            for (int my = -1; my <= 1; my++)
                o.push_back(mk(mx, my, 0, 0));
        for (int mx = -1; mx <= 1; mx++)
            o.push_back(mk(mx, 0, 2, 0));
        if (s.dcd <= DT) {
            o.push_back(mk(0, 0, 0, 0, 1));
            if (op.demo)
                o.push_back(mk(0, 0, 0, 0, 0, 1));
        }
        return;
    }
    if (s.st == BOOST) {
        o.push_back(mk(0, 0, 0, 0));
        o.push_back(mk(0, 0, 0, 0, 1));
        if (op.demo)
            o.push_back(mk(0, 0, 0, 0, 0, 1));
        return;
    }
    if (s.st == RDASH) {
        if (s.coph == 2) {
            for (int mx = -1; mx <= 1; mx++)
                for (int my = -1; my <= 1; my++)
                    if (mx || my)
                        o.push_back(mk(mx, my, 0, 0));
            return;
        }
        o.push_back(mk(0, 0, 0, 0));
        if (wall || s.grace > DT)
            for (int mx = -1; mx <= 1; mx++) {
                o.push_back(mk(mx, 0, 2, 0));
                if (wall)
                    o.push_back(mk(mx, 0, 2, 1));
            }
        if (s.dashes > 0 && s.dcd <= DT) {
            o.push_back(mk(0, 0, 0, 0, 1));
            if (op.demo)
                o.push_back(mk(0, 0, 0, 0, 0, 1));
        }
        return;
    }
    if (s.st == SQUASH) {
        for (int mx = -1; mx <= 1; mx++) {
            o.push_back(mk(mx, 0, 0, 0));
            o.push_back(mk(mx, 0, 0, 1));
            o.push_back(mk(mx, 0, 2, 0));
            if (wall)
                o.push_back(mk(mx, 0, 2, 1));
        }
        if (s.dashes > 0 && s.dcd <= DT) {
            o.push_back(mk(0, 0, 0, 0, 1));
            if (op.demo)
                o.push_back(mk(0, 0, 0, 0, 0, 1));
        }
        return;
    }
    if (s.st == STAR) {
        genStar(s, o);
        return;
    }
    if (s.st == DREAM) {
        o.push_back(mk(0, 0, 0, 0));
        if (n.pj)
            o.push_back(mk(0, 0, 1, 0));
        if (s.ddT <= DT * 5 && s.ddx != 0)
            for (int mx = -1; mx <= 1; mx++)
                o.push_back(mk(mx, 0, 2, 0));
        if (s.ddT <= DT)
            for (int mx = -1; mx <= 1; mx += 2) {
                o.push_back(mk(mx, 0, 0, 0));
                o.push_back(mk(mx, 0, 0, 1));
            }
        return;
    }
    if (s.gh >= 0) {
        genGl(m, n, o);
        return;
    }
    int gl[2], gn = 0;
    if (s.hold) {
        gl[gn++] = 1;
        if (s.minHold <= DT)
            gl[gn++] = 0;
    } else {
        gl[gn++] = 0;
        if (near || (op.climb && s.vy >= -15 &&
                     (m.climbChk(s, 1, 0) || m.climbChk(s, -1, 0) || m.climbChk(s, 1, 4) || m.climbChk(s, -1, 4) ||
                      m.climbChk(s, 1, -1) || m.climbChk(s, -1, -1) || m.climbChk(s, 1, -2) || m.climbChk(s, -1, -2))))
            gl[gn++] = 1;
    }
    bool og = s.vy >= 0 && m.onGr(s, s.x, s.y);
    bool jc = s.varT > 0 || (std::fabs(s.vy) < 40 && !s.autoJ), jp = og || s.grace > DT || wall || m.wat(s, 3);
    bool ff = !og && s.vy > 140;
    if (op.duck && og && !s.hold)
        for (int mx = -1; mx <= 1; mx++) {
            o.push_back(mk(mx, 1, 0, 0));
            o.push_back(mk(mx, 1, 2, 0));
        }
    for (int k = 0; k < gn; k++)
        for (int mx = -1; mx <= 1; mx++) {
            if (wall && !s.hold && gn == 1)
                o.push_back(mk(mx, 0, 2, 1));
            o.push_back(mk(mx, 0, 0, gl[k]));
            if (ff)
                o.push_back(mk(mx, 1, 0, gl[k]));
            if (op.nd && !og && jp && s.vy > 120) {
                o.push_back(mk(mx, 1, 2, gl[k]));
                if (wall && !s.hold && gn == 1)
                    o.push_back(mk(mx, 1, 2, 1));
            }
            if (jc && !og)
                o.push_back(mk(mx, 0, 1, gl[k]));
            if (jp)
                o.push_back(mk(mx, 0, 2, gl[k]));
        }
    if (og && !s.lk)
        for (auto &q : m.W.look)
            if (std::fabs(q.first - s.x) < 30 && std::fabs(q.second - s.y) < 14) {
                for (int mx = -1; mx <= 1; mx++)
                    o.push_back(mk(mx, 0, 0, 0) | 1 << 9);
                break;
            }  // 瞭望镜：按一下对话能把横速清零
    if (!s.hold && (s.dashes > 0 || (og && s.drcd <= DT)) && s.dcd <= DT) {
        o.push_back(mk(0, 0, 0, 0, 1));
        if (op.demo)
            o.push_back(mk(0, 0, 0, 0, 0, 1));
    }
}
// 会动的实心块是不是在身边（它们先动、人后动，这一帧就可能够得着，所以放宽几像素）
#ifdef CHKSC
inline bool mvNearF(const LSim &m, const S &s, int px, int py);
inline bool mvNear(const LSim &m, const S &s, int px, int py) {
    return m.two9("mvNear", [&] { return mvNearF(m, s, px, py); });
}
#define MVN9 mvNearF
#else
#define MVN9 mvNear
#endif
inline bool MVN9(const LSim &m, const S &s, int px, int py) {
    const World &W = m.W;
    float x = s.x - 4 - px, y = s.y - m.ph(s) - py, w = 8 + 2 * px, h = m.ph(s) + 2 * py;
    if (m.noR(Far::SOL, x, y, w, h))
        return false;
    for (size_t i = 0; i < W.flb.size(); i++)
        if (s.F(i).ph != 9 && hit(x, y, w, h, s.F(i).x, s.F(i).y, W.flb[i].r.w, W.flb[i].r.h))
            return true;
    for (size_t i = 0; i < W.mbs.size(); i++)
        if (s.mb[i].ph != 4 && hit(x, y, w, h, s.mb[i].x, s.mb[i].y, W.mbs[i].r.w, W.mbs[i].r.h))
            return true;
    for (size_t i = 0; i < W.bbs.size(); i++)
        if (s.bb[i].st != 4 && hit(x, y, w, h, s.bb[i].x, s.bb[i].y, W.bbs[i].r.w, W.bbs[i].r.h))
            return true;
    for (size_t i = 0; i < W.kev.size(); i++)
        if (hit(x, y, w, h, s.k[i].x, s.k[i].y, W.kev[i].r.w, W.kev[i].r.h))
            return true;
    for (size_t i = 0; i < W.zips.size(); i++)
        if (hit(x, y, w, h, s.z[i].x, s.z[i].y, W.zips[i].r.w, W.zips[i].r.h))
            return true;
    for (size_t i = 0; i < W.sbs.size(); i++)
        if (hit(x, y, w, h, s.sb[i].x, s.sb[i].y, W.sbs[i].r.w, W.sbs[i].r.h))
            return true;
    for (int i = 0; i < W.casN; i++)
        if ((s.cs.on >> i & 1) || W.cas[i].ix == s.cs.ci) {
            const R &r = W.tsb[W.casB + i];
            if (hit(x, y, w, h, r.x, r.y + LSim::casO(s, i), r.w, r.h))
                return true;
        }  // 马上要变实的也算
    if (!W.tsb.empty() && !W.tsT.empty()) {
        const World::TP *q = W.tsT[std::min<size_t>(std::max<int>(s.tsi, 0), W.tsT.size() - 1)].data();
        for (size_t i = 0; i < W.tsK(); i++)
            if (q[i].on && hit(x, y, w, h, q[i].x, q[i].y, W.tsb[i].w, q[i].h >= 0 ? q[i].h : W.tsb[i].h))
                return true;
    }
    if (W.trK == 3 && hit(x, y, w, h, W.trX, W.trY + s.dsm, 32, 16))
        return true;
    return W.hasSG && hit(x, y, w, h, W.sg.x + (W.sgV ? 0 : s.sgx), W.sg.y + (W.sgV ? s.sgx : 0), W.sg.w, W.sg.h);
}
// 一帧里在人物之前动人的那几样（风、下沉平台）：动作表要按它们动完以后的位置算，不然刚好够得着的那一帧蹬不了墙
inline bool windy(const World &W) {
    return W.dynW || W.wind != 0 || W.wtx != 0 || W.hasSink;
}
inline void preMove(const LSim &m, S &s) {
    const World &W = m.W;
    if (s.freeze > 0)
        return;
    s.igt++;
    if (W.dynW && !W.windLate)
        m.windStep(s);
    if (!W.dynW && !W.wts.empty() && W.wtx != 0) {
        float d = 1000.f * DT;
        s.wx = s.wx < s.wto ? std::min(s.wx + d, s.wto) : std::max(s.wx - d, s.wto);
    }
    if (W.hasSink)
        m.sinkUpd(s);
    if (!W.dynW && W.wind != 0 && !W.windLate)
        m.windMove(s);
    if (!W.dynW && W.wtx != 0 && !W.windLate)
        m.windMoveX(s);
    s.igt--;
    if (s.chs && s.fmT > 0) {
        int X = 0, Y = 0;
        if (m.chPos(s, s.chs, X, Y) && (X != s.chx || Y != s.chy)) {
            if (X != s.chx)
                m.moveHx(s, X - s.chx);
            if (Y != s.chy)
                m.moveVx(s, Y - s.chy);
        }
    }
}
// 站在地上还缺的几样：变高跳没用完就落了地，按着跳会再弹起来；抱着西奥按下 = 放下来并且蹲下
inline void genHeld(const Node &n, std::vector<Act> &o) {
    const S &s = n.s;
    const bool rel = s.minHold <= DT;
    auto add = [&](Act a) {
        for (Act q : o)
            if (q == a)
                return;
        o.push_back(a);
    };
    if (s.varT > 0)
        for (int mx = -1; mx <= 1; mx++) {
            if (s.hold)
                add(mk(mx, 0, 1, 1));
            if (!s.hold || rel)
                add(mk(mx, 0, 1, 0));
        }
    if (s.hold && s.gh < 0)
        for (int mx = -1; mx <= 1; mx++) {
            add(mk(mx, 1, 0, !rel));
            add(mk(mx, 1, 2, !rel));
        }
}
// 动作表的补充：拿人类路线逐步对出来的漏项（贴墙时按住下不滑墙、蹲着冲、冲着撞弹跳球时按住方向多两成速度、操纵箭头块、从会动的块上蹬）
inline void genMore(const LSim &m, const Node &n, std::vector<Act> &o, const Opt &op) {
    const S &s = n.s;
    const World &W = m.W;
    if (s.st != NORMAL && s.st != DASH && s.st != CLIMB && s.st != RDASH && s.st != SQUASH && s.st != LAUNCH)
        return;
    auto add = [&](Act a) {
        for (Act q : o)
            if (q == a)
                return;
        o.push_back(a);
    };
    bool og = s.vy >= 0 && m.onGr(s, s.x, s.y);
    int dx = sgn(s.ddx);
    if (s.st == NORMAL && og)
        genHeld(n, o);
    if (s.st == NORMAL && !og && !s.hold && s.vy >= -15)
        for (int mx = -1; mx <= 1; mx += 2)
            if (m.sol(s, s.x + mx, s.y))
                add(mk(mx, 1, 0, 0));
    if (s.st == DASH && s.coph > 2 && (s.ddy > .1f || s.duck))
        add(mk(dx, 1, 0, 0));
    if (s.st == NORMAL && s.duck && !s.hold) {
        if ((og || s.grace > DT) && s.dcd <= DT && (s.dashes > 0 || (og && s.drcd <= DT)))
            add(mk(0, 1, 0, 0, 1));
        if (og || s.grace > DT)
            for (int mx = -1; mx <= 1; mx++) {
                add(mk(mx, 1, 2, 0));
                add(mk(mx, 1, 0, 0));
            }
    }
    if (s.st == DASH && (!W.bump.empty() || W.pfN)) {
        float cx = s.x + s.rx, cy = s.y + s.ry - 5.5f, R = 26 + (std::fabs(s.vx) + std::fabs(s.vy)) * DT;
        bool nb = false;
        for (size_t i = 0; i < W.bump.size() && !nb; i++) {
            auto b = m.bNow(s, (int)i);
            nb = std::fabs(b.first - cx) < R && std::fabs(b.second - cy) < R;
        }
        for (int i = 0; i < W.pfN && !nb; i++)
            nb = std::fabs(s.pf[i].x - cx) < R + 32 && std::fabs(s.pf[i].y - cy) < R + 32;
        if (nb) {
            add(mk(1, 0, 0, 0));
            add(mk(-1, 0, 0, 0));
        }
    }
    if (s.duck && s.st != CLIMB && m.canUn(s)) {
        S &u = const_cast<S &>(s);
        u.duck = false;
        const bool w9 = m.wjc(u, -1) || m.wjc(u, 1);
        u.duck = true; /* 临时站起来看一眼，省一次整状态拷贝 */
        if (w9)
            for (int mx = -1; mx <= 1; mx++) {
                add(mk(mx, 0, 2, 0));
                if (!s.hold && op.climb)
                    add(mk(mx, 0, 2, 1));
            }
    }  // 蹲着冲：站起来才碰得到墙
    bool steer = false;
    for (auto &b : W.mbs)
        steer |= b.steer;
    if (steer && mvNear(m, s, 3, 3)) {
        if (s.st == CLIMB) {
            for (int mx = -1; mx <= 1; mx += 2)
                for (int my = -1; my <= 1; my++)
                    add(mk(mx, my, 0, 1));
        } else if (og && s.st == NORMAL)
            for (int mx = -1; mx <= 1; mx++)
                for (int my = -1; my <= 1; my += 2)
                    add(mk(mx, my, 0, 0));
    }
    if (s.st != CLIMB && mvNear(m, s, 9, 6)) {
        for (int mx = -1; mx <= 1; mx++) {
            add(mk(mx, 0, 2, 0));
            if (!s.hold && op.climb)
                add(mk(mx, 0, 2, 1));
        }
        if (s.st == NORMAL && !s.hold && op.climb && s.vy >= -15) {
            add(mk(1, 0, 0, 1));
            add(mk(-1, 0, 0, 1));
        }
    }
}
inline uint64_t mix(uint64_t h, uint64_t v) {
    h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
    h *= 0xff51afd7ed558ccdull;
    h ^= h >> 32;
    return h;
}
inline uint64_t fb(float f) {
    uint32_t u;
    memcpy(&u, &f, 4);
    return u;
}
// 一排数里有没有大于 0 的、不是 0 的：一次看一整排，省得逐个查（多数时候全是空的）
#ifdef __AVX2__
template <int N>
inline bool pos(const float *p) {
    if (N <= 4)
        return _mm_movemask_ps(_mm_cmpgt_ps(_mm_loadu_ps(p), _mm_setzero_ps()));
    const __m256 z = _mm256_setzero_ps();
    __m256 a = _mm256_cmp_ps(_mm256_loadu_ps(p), z, _CMP_GT_OQ);
    return _mm256_movemask_ps(_mm256_or_ps(a, _mm256_cmp_ps(_mm256_loadu_ps(p + N - 8), z, _CMP_GT_OQ)));
}  // N 只有 4、10、16
inline bool nz20(const uint8_t *p) {
    uint32_t t;
    memcpy(&t, p + 16, 4);
    __m128i a = _mm_loadu_si128((const __m128i *)p);
    return t || !_mm_testz_si128(a, a);
}
#else
template <int N>
inline bool pos(const float *p) {
    return true;
}
inline bool nz20(const uint8_t *p) {
    return true;
}
#endif
#define ON(a, b) (HAS(a) && (S::on >> b & 1))      // 这间房里真有这种机关
inline uint64_t exactGl(const S &s, uint64_t h) {  // 水母：每只的位置、速度、计时；加速计时只在还没用掉时算进去
    h = mix(h, (uint64_t)(uint8_t)(s.gh + 1) | (uint64_t)s.hcd << 8 | (uint64_t)s.wmu << 9);
    if (s.datk != 0 && s.gbT > 0)
        h = mix(h, fb(s.gbT) << 32 | fb(s.gby));
    for (auto &g : s.gl)
        if (g.ph) {
            h = mix(h, g.ph);
            if (g.ph == 2) {
                h = mix(h, fb(g.rx) << 32 | fb(g.ry));
                continue;
            }
            h = mix(h, fb(g.x) << 32 | fb(g.y));
            h = mix(h, fb(g.rx) << 32 | fb(g.ry));
            h = mix(h, fb(g.vx) << 32 | fb(g.vy));
            h = mix(h, fb(std::max(0.f, g.cT)) << 32 ^ fb(std::max(0.f, g.nT)) << 8 ^ fb(std::max(0.f, g.fT)));
            if (g.px != 0 || g.py != 0)
                h = mix(h, fb(g.px) << 32 | fb(g.py));
        }
    return h;
}
inline uint64_t exactOs(
    const S &s, uint64_t h,
    bool
        co) {  // 大堂经理：走到哪一步、还等几帧、在哪；慢动作倍率；关卡时钟错开多少。co：只看个大概（分格用），但早来几帧、晚来几帧分得开
    auto &o = s.os9;
    const int w = (int)std::lround(std::max(0.f, o.wt) * 60);
    if (co) {
        h = mix(h, (uint64_t)(uint8_t)o.st << 40 | (uint64_t)(uint8_t)o.ph << 32 |
                       (uint64_t)(uint32_t)(o.st < 2    ? w
                                            : o.st == 5 ? 5000 + (int)std::floor(o.y / 4)
                                                        : 1000));
        if (o.st == 1 || (o.st == 0 && o.ph == 2 && w <= 36)) {
            const int rem = w + (o.st == 0 ? 21 : 0);
            static const auto pw = [] {
                std::array<float, 128> a;
                for (int i = 0; i < 128; i++)
                    a[i] = 1.f - (float)std::pow(0.01, i / 60.0);
                return a;
            }();  // rem：还有几帧开冲；镜头每帧往人那边靠 7.4%，他竖着每帧最多挪 1.67 像素
            const float cm = s.cmx + ((float)s.x + s.rx - 160.f - s.cmx) * pw[std::min(127, rem)],
                        cy = (float)s.y - (s.duck ? 3.f : 5.5f), lim = rem * 1.6667f,
                        py = o.y + std::max(-lim, std::min(lim, cy - o.y));
            h = mix(h, (uint64_t)(uint32_t)(int)std::floor(cm / 4) << 32 | (uint32_t)(int)std::floor(py / 4));
        } else if (o.st == 2)
            h = mix(h, (uint64_t)(uint32_t)(int)std::floor(o.x / 4) << 32 | (uint32_t)(int)std::floor(o.y / 2));
        return h;
    }
    h = mix(h, (uint64_t)(uint8_t)o.st << 56 | (uint64_t)(uint8_t)o.ph << 48 | (uint64_t)o.fl << 40 |
                   (uint64_t)(uint8_t)o.ai << 32 | (uint64_t)(uint32_t)(int)std::lround(std::max(0.f, o.wt) * 240));
    h = mix(h, (uint64_t)(uint32_t)(int)std::floor(o.x * 4) << 32 | (uint32_t)(int)std::floor(o.y * 4));
    h = mix(h, (uint64_t)(uint32_t)(int)std::lround(o.spd) << 32 | (uint32_t)(int)std::lround(o.tr * 64));
    return mix(h, (uint64_t)(uint32_t)(int)std::lround((o.ta - s.igt * 0.0166667f) * 480) << 32 |
                      (uint32_t)(int)std::floor(s.cmx));
}
inline uint64_t exactSn(const S &s, uint64_t h, bool co) {  // 雪球。co：只看个大概（分格用），已经飞到人后面的不管
    auto &o = s.sn9;
    const bool on = (o.fl & 3) == 3;
    if (co)
        return !on || o.x < s.x - 24
                   ? mix(h, 0x5e00 + (o.fl & 7))
                   : mix(h, (uint64_t)(uint32_t)(int)std::floor(o.x / 12) << 32 | (uint32_t)(int)std::floor(o.ay / 12));
    if (!o.fl)
        return h;
    h = mix(h, fb(o.x) << 32 | fb(o.ay));
    return mix(h,
               (fb(o.sc) << 32 | fb(o.rt)) ^ (uint64_t)o.fl << 13 ^ (uint64_t)(uint32_t)(int)std::floor(s.cmx) << 40);
}
inline uint64_t exactSk(
    const S &s, uint64_t h,
    bool co) {  // 追踪怪：每只的位置、速度、走到哪一步；慢动作倍率；镜头按 2 像素分格（怪在屏幕外又离得远就看不见人）
    const int n = std::min(8, (int)((S::CP - offsetof(S, sk9) - offsetof(SKB, k)) / sizeof(SKN)));
    if (co) {
        for (int i = 0; i < n; i++) {
            auto &k = s.sk9.k[i];
            h = mix(h, (uint64_t)(uint16_t)(k.x >> 3) << 32 | (uint64_t)(uint16_t)(k.y >> 3) << 16 |
                           (uint64_t)(uint8_t)k.st);
        }
        return h;
    }  // co：只看个大概。挑合并时用，免得同一个人配上一堆只差一点点的怪，把名额占满
    h = mix(h, fb(s.sk9.tr) << 32 | fb(s.sk9.c1));
    h = mix(h, (uint64_t)(uint32_t)((int)std::floor(s.cmx * .5f) * 65536 + (int)std::floor(s.cmy * .5f)));
    for (int i = 0; i < n; i++) {
        auto &k = s.sk9.k[i];
        h = mix(h, (uint64_t)(uint16_t)k.x << 48 | (uint64_t)(uint16_t)k.y << 32 | (uint64_t)(uint8_t)k.st << 24 |
                       (uint64_t)(uint8_t)k.ph << 20 | (uint64_t)k.fl << 8 | k.rn);
        h = mix(h, fb(k.rx) << 32 | fb(k.ry));
        h = mix(h, fb(k.vx) << 32 | fb(k.vy));
        h = mix(h, fb(k.lx) << 32 | fb(k.ly));
        h = mix(h, (fb(std::max(0.f, k.wt)) << 32 | fb(k.u)) ^ (uint64_t)(uint16_t)k.pi << 24 ^
                       (k.fl & 4 ? (uint64_t)k.pt->id : 0));
    }
    return h;
}
// 有些按法走出来一模一样，排在后面的反正会当重复去掉：蹲着时普通冲和蹲冲一样；抓的那一侧没有墙，抓不抓一样；人正倒着飞、脸前没有墙，按不按脸朝的方向一样。先认出来就不走了，结果不变。加 -DCHKSC 编译照样走一遍来核对
struct Same9 {
    bool on = false, z = false, mx = false, pj = false, g[2] = {true, true};
    int fc = 1;
    uint64_t b[16];
    void set(const LSim &m, const S &s, const std::vector<Act> &as, bool mo, bool pj_) {
        on = false;
        if (s.st != NORMAL || s.freeze > 0 || s.hold || s.gh >= 0 || s.fmT > 0 || s.fgh)
            return;
        const World &W = m.W;
        const float ax = std::fabs(s.vx) * DT + 24, ay = std::fabs(s.vy) * DT + 24;
        if (s.x - ax < W.bl || s.x + ax > W.br || s.y - 11 - ay < W.bt || s.y + ay > W.bb)
            return;  // 可能出房的不管：出房的要一个个记
        fc = s.face;
        pj = pj_;
        z = s.duck;
        mx = false;
        g[0] = g[1] = true;
        bool hg = false;
        for (Act a : as)
            hg |= a >> 6 & 1;
        if (hg && !thNear(s, 8))
            for (int d = -1; d <= 1; d += 2)
                g[d > 0] = m.wjc(s, d) || m.climbChk(s, d, -1) || m.climbChk(s, d, -2);
        if (mo && s.vx * s.face < 0 && std::fabs(s.vx) >= 17 && s.jb <= 0 && s.xb <= 0 && s.zb <= 0 && s.wbT <= 0 &&
            s.elT <= 0 && m.noR(Far::SOL, s.x - 32.f, s.y - 43.f, 64, 75))
            mx = !m.wjc(s, s.face);
        on = z || !g[0] || !g[1] || mx;
        if (on)
            memset(b, 0, sizeof b);
    }
    bool dup(Act a) {
        if (!on || a >> 9)
            return false;
        if (z && (a >> 8 & 1))
            a ^= 3 << 7;
        const int d = (a & 3) - 1;
        if ((a >> 6 & 1) && !g[(d ? d : fc) > 0])
            a &= ~(1 << 6);
        if (mx && !d && !(a >> 7) && ((a >> 4 & 3) == 0 || ((a >> 4 & 3) == 1 && pj)))
            a = (Act)((a & ~3) | (fc + 1));
        uint64_t &w = b[a >> 6];
        const uint64_t t = 1ull << (a & 63);
        const bool r = w & t;
        w |= t;
        return r;
    }
};
inline uint64_t exact(const Node &n, bool co = false) {
    const S &s = n.s;
    uint64_t h = 1;
    h = mix(h, (uint64_t)(uint32_t)s.x << 32 | (uint32_t)s.y);
    h = mix(h, fb(s.rx) << 32 | fb(s.ry));
    h = mix(h, fb(s.vx) << 32 | fb(s.vy));
    h = mix(h, (uint64_t)(uint8_t)s.st | (uint64_t)(uint8_t)(s.face + 1) << 8 | (uint64_t)s.dashes << 16 |
                   (uint64_t)s.duck << 24 | (uint64_t)s.hold << 25 | (uint64_t)s.autoJ << 26 |
                   (uint64_t)(uint8_t)s.coph << 32 | (uint64_t)s.swOn << 40 | (uint64_t)s.fin << 50 |
                   (uint64_t)(uint8_t)s.pk << 52);
    h = mix(h, fb(std::max(0.f, s.grace)) << 32 | fb(std::max(0.f, s.varT)));
    h = mix(h, fb(std::max(0.f, s.dcd)) << 32 | fb(std::max(0.f, s.datk)));
    h = mix(h, fb(s.cow) << 32 | fb(std::max(0.f, s.wrT)));
    h = mix(h, fb(s.maxFall) << 32 | fb(std::max(0.f, s.fmT)));
    h = mix(h, fb(std::max(0.f, s.minHold)) << 32 | fb(s.stam));
    if (s.th) {
        h = mix(h, fb(s.tx) << 32 | fb(s.ty));
        h = mix(h, fb(s.tvx) << 32 | fb(s.tvy));
        h = mix(h, fb(s.trx) << 32 | fb(s.try_));
    }
    if (ON(fg, 0))
        for (auto &g : s.fg)
            if (g.sw != 0 || g.yl != 0 || g.sk > 0)
                h = mix(h, ((uint64_t)(uint16_t)g.ox << 48 | (uint64_t)(uint16_t)g.oy << 32 | fb(g.yl)) ^
                               (uint64_t)fb(g.de) << 11 ^ (uint64_t)fb(std::max(0.f, g.sk)) << 23 ^
                               (uint64_t)(uint8_t)(g.dx * 3 + g.dy + 5) << 28);
    if (ON(fgl, 0))
        for (auto &f : s.fgl)
            if (f.i >= 0)
                h = mix(h, (uint64_t)(f.i + 1) << 40 ^ (uint64_t)(uint16_t)f.ox << 20 ^ (uint16_t)f.oy);
    if (s.fgh)
        h = mix(h, (uint64_t)s.fgh << 40 ^ (uint64_t)(uint16_t)s.fghx << 20 ^ (uint16_t)s.fghy);
    if (S::on >> 12 & 1)
        for (auto &g : s.g)
            if (g.ph || g.open || g.lock || g.t > 0 || g.hw < .2f || g.dv != 0)
                h = mix(h, (fb(g.h) << 32 | fb(std::max(0.f, g.t))) ^ fb(std::max(0.f, g.hw)) << 9 ^
                               (uint64_t)(uint8_t)g.ph << 4 ^ (uint64_t)g.open << 1 ^ (uint64_t)g.lock);  // 神庙门
    if (S::on >> 11 & 1) {
        const CasS &c = s.cs;
        h = mix(h, fb(c.bt) << 32 | (uint64_t)(c.bi % 8) << 24 | (uint64_t)c.ci << 16 | c.fl);
        h = mix(h, (uint64_t)c.on | (uint64_t)c.low << 16 | (uint64_t)c.o1 << 32 | (uint64_t)c.o2 << 48);
        if (c.lf)
            h = mix(h, c.lf);
    }  // 节拍块
    if (HAS(gl))
        h = exactGl(s, h);
    if (s.hold)
        h = mix(h, (uint64_t)(uint8_t)s.ca << 40 ^ (uint64_t)(uint8_t)s.caF << 48 ^ fb(s.caT) ^
                       (uint64_t)fb(s.scaleY) << 20 ^
                       (s.st == PICKUP || (s.pk > 0 && s.pk < 100) ? (uint64_t)fb(s.pkT) << 9 : 0));
    if (s.dsm || s.dsi >= 0)
        h = mix(h, (uint64_t)s.dsm << 40 ^ fb(s.dso) ^ (uint64_t)fb(s.dsv) << 7);
    if (s.st == STAR) {
        h = mix(h, fb(s.sfT) << 32 | fb(s.sfL));
        h = mix(h, s.sfN);
    }
    if (ON(cl, 1))
        for (auto &c : s.cl)
            if (c.ph)
                h = mix(h, (uint64_t)(uint16_t)c.dy << 40 | (uint64_t)c.ph << 60 | fb(c.sp));
    if (s.nwT > 0)
        h = mix(h, fb(s.nwT));
    if (s.sgP) {
        h = mix(h, fb(s.sgT) << 8 | s.sgP);
        h = mix(h, fb(s.sgR) << 32 | fb(s.sgx + s.sgrx));
    }
    // 这些也要算进去，不然状态不同会被当成同一个去掉（最要命的是撞墙存下的横速 wr）
    if (s.wrT > 0)
        h = mix(h, fb(s.wr));
    if (s.wbT > 0)
        h = mix(h, fb(s.wbT) << 8 | (uint64_t)(uint8_t)s.wbDir);
    if (s.hopW)
        h = mix(h, (uint64_t)(uint8_t)s.hopW << 32 | fb(s.hopS));
    if (s.lT > 0) {
        h = mix(h, fb(s.llx) << 32 | fb(s.lly));
        h = mix(h, fb(s.lT));
    }
    h = mix(h, (uint64_t)s.hot | (uint64_t)s.og << 1 | (uint64_t)s.wbg << 2 | (uint64_t)s.wasOg << 3 |
                   (uint64_t)s.mdl << 4 |
                   (HAS(fbB) ? (uint64_t)s.fbB[0] << 8 | (uint64_t)s.fbB[1] << 24 | (uint64_t)s.fbB[2] << 40 : 0));
    if (s.datk > 0 || s.st == DASH || s.ddy > 0)
        h = mix(h, fb(s.ddx) << 32 | fb(s.ddy));
    if (s.st == DASH && s.coph < 3)
        h = mix(h, fb(s.bdx));
    if (s.st == PICKUP) {
        h = mix(h, fb(s.osx) << 32 | fb(std::min(s.osy, 0.f)));
        h = mix(h, fb(std::max(0.f, s.ovar)));
    }
    if (pos<4>(s.cmT))
        for (int i = 0; i < 4; i++)
            if (s.cmT[i] > 0)
                h = mix(h, fb(s.cmT[i]) << 8 | (uint64_t)(uint8_t)s.cmI[i]);
    if (pos<16>(s.rfT))
        for (int i = 0; i < 16; i++)
            if (s.rfT[i] > 0)
                h = mix(h, fb(s.rfT[i]) << 5 | i);
    if (nz20(s.brF))
        for (int i = 0; i < 20; i++)
            if (s.brF[i])
                h = mix(h, (uint64_t)s.brF[i] << 4 | i);
    if (s.elT > 0)
        h = mix(h, fb(s.elT) << 32 | fb(s.elS));
    if (s.varT > 0)
        h = mix(h, fb(s.varS));
    if (s.wsT < 1.19f)
        h = mix(h, fb(s.wsT));
    if (s.wsDir)
        h = mix(h, 0x35);
    if (s.st == CLIMB)
        h = mix(h, fb(s.cnm));
    if (s.autoT > 0)
        h = mix(h, fb(s.autoT));
    h = mix(h, (uint64_t)(uint8_t)(s.fmT > 0 ? s.fmx + 2 : 0));
    if (s.bi >= 0 || s.bop >= 0)
        h = mix(h, (uint64_t)(uint8_t)s.bi | (uint64_t)(uint8_t)s.bop << 8 | (uint64_t)s.boN << 16 |
                       (uint64_t)s.bopx << 24);
    if (pos<10>(s.brs) || pos<10>(s.bcu))
        for (int i = 0; i < 10; i++)
            if (s.brs[i] > 0 || s.bcu[i] > 0)
                h = mix(h, (fb(std::max(0.f, s.brs[i])) << 32 | fb(std::max(0.f, s.bcu[i]))) + i);
    if (s.dbx || s.kvh)
        h = mix(h, (uint64_t)s.dbx << 8 | s.kvh);
    if (s.st == ATTRACT || s.st == DUM || s.st == TFALL)
        h = mix(h, s.atN);
    if (ON(k, 2))
        for (int i = 0; i < 4; i++)
            if (s.k[i].ph)
                h = mix(h, ((uint64_t)(uint32_t)(s.k[i].x * 4096 + s.k[i].y) << 32 | fb(s.k[i].rx + s.k[i].ry)) ^
                               (uint64_t)s.k[i].ph << 60 ^ fb(std::max(0.f, s.k[i].t)) << 8);
    if (s.st == SQUASH)
        h = mix(h, fb(s.hsT));
    if (s.wx != 0 || s.wto != 0)
        h = mix(h, fb(s.wx) << 32 | fb(s.wto));
    if (ON(z, 3))
        for (int i = 0; i < 7; i++)
            if (s.z[i].ph)
                h = mix(h, (uint64_t)s.z[i].ph << 60 ^ fb(s.z[i].at) << 32 ^ fb(std::max(0.f, s.z[i].t)));
    if (s.chs)
        h = mix(h, (uint64_t)(uint8_t)s.chs << 56 ^ (uint64_t)(uint32_t)s.chx << 24 ^ (uint64_t)(uint32_t)s.chy);
    if (s.dsp)
        h = mix(h, s.dsp);
    if (s.pfz)
        h = mix(h, 77);
    if (S::on >> 4 & 1)
        for (int i = 0; i < 4; i++)
            if (s.spv[i] != 0 && s.spy[i])
                h = mix(h, (uint64_t)(uint32_t)s.spy[i] << 32 ^ fb(s.spr[i]) ^ fb(s.spv[i]));
    if (ON(mb, 5))
        for (int i = 0; i < 5; i++)
            if (s.mb[i].ph)
                h = mix(h, (uint64_t)s.mb[i].ph << 60 ^ (uint64_t)(uint32_t)(s.mb[i].x * 4096 + s.mb[i].y) << 20 ^
                               fb(std::max(0.f, s.mb[i].t)) ^ fb(s.mb[i].rx + s.mb[i].ry + s.mb[i].sp)),
                h = mix(h, (fb(s.mb[i].an) << 32 | fb(s.mb[i].ta)) ^ (fb(s.mb[i].rx) << 32 | fb(s.mb[i].ry)) << 7 ^
                               fb(std::max(0.f, s.mb[i].ct)) << 17 ^ fb(std::max(0.f, s.mb[i].cr)) << 3 ^
                               fb(std::max(0.f, s.mb[i].ns)) << 27 ^ (uint64_t)s.mb[i].tr << 2);
    if (ON(bb, 6))
        for (int i = 0; i < 6; i++)
            if (s.bb[i].st || s.bb[i].rx != 0 || s.bb[i].ry != 0)
                h = mix(h, (uint64_t)s.bb[i].st << 60 ^ (uint64_t)(uint32_t)(s.bb[i].x * 4096 + s.bb[i].y) << 20 ^
                               fb(std::max(0.f, s.bb[i].rt)) ^ fb(s.bb[i].rx + s.bb[i].ry + s.bb[i].ms));
    if (s.wy != 0)
        h = mix(h, fb(s.wy));
    if (ON(fl, 7))
        for (int i = 0; i < (HAS(fx) ? 20 : 6); i++)
            if (s.F(i).ph)
                h = mix(h, (uint64_t)s.F(i).ph << 58 ^ (uint64_t)i << 52 ^ (uint64_t)(uint32_t)s.F(i).y << 20 ^
                               fb(std::max(0.f, s.F(i).t)) ^ fb(s.F(i).sp));
    if (HAS(fbB))
        for (int i = 3; i < 10; i++)
            if (s.fbB[i])
                h = mix(h, (uint64_t)s.fbB[i] << (i * 4));
    if (s.exb != 0xff)
        h = mix(h, s.exb);
    if (s.skb)
        h = mix(h, s.skb);
    if (s.hgt || s.lk)
        h = mix(h, (uint64_t)s.hgt << 9 | (uint64_t)s.lk << 4 | 11);
    if (s.kyg)
        h = mix(h, 0x6b79);
    if (s.skq)
        h = mix(h, ((uint64_t)(uint16_t)s.skm.x << 48 | (uint64_t)(uint16_t)s.skm.y << 32 | fb(s.skm.vx + s.skm.rx)) ^
                       fb(s.skm.vy + s.skm.ry) << 16 ^ s.skq);
    if (s.fth)
        h = mix(h, (uint64_t)s.fth << 8 | 5);
    if (s.snb || s.jr || s.rfk)
        h = mix(h, (uint64_t)s.snb << 8 | (uint64_t)s.rfk << 5 | (uint64_t)s.jr << 4 | 9);
    if (s.bhk)
        h = mix(h, (uint64_t)s.bhk << 48 | (uint64_t)(uint16_t)s.bsT << 32 | (uint64_t)(uint16_t)s.bsP << 16 | s.atP);
    if (s.atP)
        h = mix(h, fb(s.atW));
    if (S::SK)
        h = exactSk(s, h, co);
    else if (S::OS)
        h = exactOs(s, h, co);
    else if (S::SN9)
        h = exactSn(s, h, co);
    else if (S::BC) {
        if (!co)
            h = mix(h, fb(s.bc9.t));
    } else if (HAS(pf))
        for (int i = 0; i < 8; i++)
            if (s.pf[i].ph)
                h = mix(h, ((uint64_t)s.pf[i].ph << 56 ^ fb(s.pf[i].y) << 20 ^ fb(s.pf[i].x) ^
                            fb(s.pf[i].hy + s.pf[i].hx) << 8) +
                               i);
    if (ON(mp, 8))
        for (int i = 0; i < 4; i++)
            if (s.mp[i].ay != 0)
                h = mix(h, fb(s.mp[i].ay) ^ (uint64_t)(i + 1) << 50);
    if (ON(cb, 9))
        for (int i = 0; i < 8; i++)
            if (s.cb[i].ph)
                h = mix(h, (uint64_t)s.cb[i].ph << 40 ^ (uint64_t)i << 48 ^ fb(std::max(0.f, s.cb[i].t)));
    if (ON(sb, 10))
        for (auto &b : s.sb)
            if (b.lerp != 0 || b.t) {
                h = mix(h, fb(b.lerp) << 32 | fb(b.v));
                h = mix(h, (fb(b.rx) << 32 | fb(b.ry)) ^ fb(std::max(0.f, b.ret)) << 13 ^ (uint64_t)(uint8_t)b.t << 5 ^
                               (uint64_t)b.on << 3);
            }
    h = mix(h, n.pj);
    if (s.st == DREAM || s.dj)
        h = mix(h, (uint64_t)fb(std::max(0.f, s.ddT)) << 1 | s.dj);
    if (s.jb > 0)
        h = mix(h, fb(s.jb));
    if (s.sqh)
        h = mix(h, s.sqh);
    if (s.bmL)
        h = mix(h, (uint64_t)(int64_t)std::lround(s.bux * 256.f) << 32 ^
                       (uint64_t)(uint32_t)(int)std::lround(s.buy * 256.f));
    if (HAS(bax) && s.shL)
        for (int i = 0; i < 4; i++)
            if (s.shL >> i & 1) {
                auto &q = s.sh[i];
                h = mix(h, (uint64_t)(i + 1) << 60 ^ (uint64_t)(uint8_t)(q.dx >> 8) << 32 ^
                               (uint64_t)(uint8_t)(q.dy >> 8) << 24 ^ (uint64_t)(uint8_t)(q.x >> 9) << 8 ^
                               (uint8_t)(q.y >> 9));
            }
    return h;
}
struct Goal {
    int t;
    uint32_t rec;
    Act a;
    const char *n;
};  // rec：出房前那个状态的回溯记录；n：出房那一刻的状态（分段存的，用 Result::s 摊开看）
struct Beam;
struct Cfg {
    std::function<bool(const Node &, Act)> filt;
    std::function<bool(const Node &)> prune;  // 动作过滤、状态剪枝
    std::function<uint64_t(const Node &)> cell;
    std::function<float(const Node &)> score;
    std::function<uint64_t(const Node &)>
        macro;  // 整间铺开搜：每个大格子（16 像素见方、同样的冲刺数和开关）限额，额度不够就大家一起降
    std::function<uint64_t(const Node &)> cell2;
    std::function<float(const Node &)> score2;
    double share2 = 0;
    std::function<uint64_t(const Node &)> cell3;
    std::function<float(const Node &)> score3;
    double share3 = 0;
    std::vector<float> band, quota;   // 第二套挑法：另一种格子和打分，占 share2 的束宽
    std::function<void(Node &)> adv;  // 走完一步以后给状态记账（对着底稿第几帧），挑之前、存之前各调一次，结果要一样
    bool nodash = false;              // 不许按冲刺、蹲冲
    bool eq3 = false;
    std::function<uint64_t(const Node &)> cell4;  // 第三套名额按 cell3 的大格子平分，大格子里按 cell4 去重
    std::function<int(const Node &)> goal;        // goal: 0 否 1 记下并结束 2 记下并继续 -1 剪掉
    std::function<void(const Node &, uint64_t *, float *)>
        both;  // 两套（三套）格子和分数一次算完，给了就不再逐个调上面那几个
    std::function<void(uint32_t, const Node &)>
        see;             // 新一层每走出来一个就给一次（第几名、状态），比整层排完再从头看一遍省内存来回
    int w2 = 0, tw = 0;  // tw > 0：第 tw 帧起每层只留 w2 个
    int width = 200000, per = 4, T = 100, lanes = 22, maxGoals = 2000000;
    Opt op;
    bool verbose = false;
    std::function<void(int, Beam &)> hook;
    int stopAfterGoal = 1 << 30;
};
// 一层状态：只有一块池子，每个状态只存这间房用得到的几段（ly）；第 i 名放在第 sl[i] 格，回溯记录是 rc[i]。用的时候摊开成完整的一份，没存的段是默认值
struct Beam {
    Lay ly;
    size_t st = 0, nx = 0;
    Big mem, tb;
    Node *tmp = nullptr;
    Back bk;
    std::vector<uint32_t> sl, rc, fre, who;
    static size_t full() { return (sizeof(Node) + 63) & ~(size_t)63; }
    static Node *mkN(Big &b, size_t n) {
        b.make(n * full());
        for (size_t i = 0; i < n; i++)
            new (b.p + i * full()) Node();
        return (Node *)b.p;
    }
    void init(size_t w) {
        for (int i = 0; i < S::nsg; i++)
            ly.add(offsetof(Node, s) + S::sg[i][0] - (i ? 0 : offsetof(Node, s)), offsetof(Node, s) + S::sg[i][1]);
        st = ly.by;
        mem.make((w + 8) * st);
        tmp = mkN(tb, 1);
    }
    size_t size() const { return sl.size(); }
    bool empty() const { return sl.empty(); }
    void clear() {
        sl.clear();
        rc.clear();
    }
    char *at(uint32_t k) const { return mem.p + (size_t)k * st; }
    const Node &operator[](size_t i) const {
        ly.open(tmp, at(sl[i]));
        return *tmp;
    }  // 摊开到同一块地方：下一次取就盖掉了
    uint32_t get() {
        if (!fre.empty()) {
            uint32_t k = fre.back();
            fre.pop_back();
            return k;
        }
        if ((nx + 1) * st > mem.len) {
            Big q;
            q.make(mem.len * 2);
            std::memcpy(q.p, mem.p, nx * st);
            mem.swap(q);
        }
        return (uint32_t)nx++;
    }
};
struct Result {
    Beam B;
    std::vector<Goal> goals;
    std::vector<Big *> gm;
    size_t gn = 0;
    ~Result() {
        for (auto p : gm)
            delete p;
    }
    Result() {}
    Result(const Result &) = delete;
    Result &operator=(const Result &) = delete;
    const char *keep(const Node &n) {
        const size_t k = Big::M / B.st;
        if (gn == gm.size() * k) {
            gm.push_back(new Big());
            gm.back()->make(Big::M);
        }
        char *q = gm.back()->p + gn++ % k * B.st;
        B.ly.pack(q, &n);
        return q;
    }
    const S &s(const Goal &g) const {
        B.ly.open(B.tmp, g.n);
        return B.tmp->s;
    }
};
inline void run(Result &R, const World &W, const std::vector<Node> &roots, const Cfg &c) {
    Beam &F = R.B;
    F.init(std::max((size_t)c.width, roots.size()));
    const Lay ly = F.ly;
    const size_t st = F.st;
    F.bk.roots(roots.size());
    Big sb;
    Node *nb = Beam::mkN(sb, 3);
    auto nd = [&](size_t k) -> Node & {
        return *(Node *)((char *)nb + k * Beam::full());
    };
    Node &pa = nd(0), &ch = nd(1), &g9 = nd(2);  // pa：正在展开的那个；ch：走出来的孩子；g9：排动作用的那一份
    for (size_t i = 0; i < roots.size(); i++) {
        uint32_t k = F.get();
        pa = roots[i];
        ly.pack(F.at(k), &pa);
        F.sl.push_back(k);
        F.rc.push_back((uint32_t)i);
        F.who.push_back((uint32_t)i);
    }
    int firstGoal = -1;
    const bool wy = windy(W);
    bool two = c.share2 > 0 && c.cell2, three = two && c.share3 > 0 && c.cell3;
    Arr<uint64_t> c1, c2, c3, c4, ex;
    Arr<float> s1, s2, s3;
    Arr<uint32_t> par;
    Arr<Act> act;
    Uniq uq;
    Sort9 so;
    std::vector<O9> o;
    std::vector<uint32_t> U;  // 候选分列存；U：去重以后留下的下标
    // 按格子留前 per 名，再按（格内名次，分数）截到 w 个
    auto pick = [&](std::vector<uint32_t> &ix, int w, int B) {
        const uint64_t *ce = (B == 2 ? c3 : B ? c2 : c1).d();
        const float *sc = (B == 2 ? s3 : B ? s2 : s1).d();
        o.clear();
        so.run(U, ce, sc, ex.d(), [&](const K9 *i, const K9 *e) {
            while (i < e) {
                const uint64_t cc = i->c;
                int k = 0;
                float ls = 0;
                for (; i < e && i->c == cc; i++) {
                    const float z = und(i->d);
                    if (k < c.per && (k == 0 || std::fabs(z - ls) > 2e-3f)) {
                        o.push_back({(uint64_t)k++ << 32 | i->d, ex[i->i], z, i->i});
                        ls = z;
                    }
                }
            }
        });  // 同一格里分数一模一样的只留一个（差别只在无关紧要的计时上）
        if (B == 1 && !c.band.empty() &&
            (int)o.size() > w) {  // 分档保底：离人类路线远的（绕路的）也留一份，不全让近的占满
            size_t nb = c.quota.size();
            std::vector<std::vector<O9>> g(nb);
            for (auto &z : o) {
                float q = -z.sc;
                size_t k = 0;
                while (k < c.band.size() && q >= c.band[k])
                    k++;
                g[std::min(k, nb - 1)].push_back(z);
            }
            std::vector<O9> r;
            int left = w;
            std::vector<size_t> tk(nb, 0);
            for (size_t k = 0; k < nb; k++) {
                tk[k] = std::min<size_t>(g[k].size(), (size_t)(c.quota[k] * w));
                left -= (int)tk[k];
            }
            for (size_t k = 0; k < nb && left > 0; k++) {
                size_t m = std::min<size_t>(g[k].size() - tk[k], left);
                tk[k] += m;
                left -= (int)m;
            }
            for (size_t k = 0; k < nb; k++) {
                if (tk[k] < g[k].size()) {
                    if (k >= 3)
                        std::nth_element(g[k].begin(), g[k].begin() + tk[k], g[k].end(), [&](const O9 &a, const O9 &b) {
                            if (a.k >> 32 != b.k >> 32)
                                return a.k >> 32 < b.k >> 32;
                            return ce[a.i] * 0x9e3779b97f4a7c15ull < ce[b.i] * 0x9e3779b97f4a7c15ull;
                        });
                    else
                        std::nth_element(g[k].begin(), g[k].begin() + tk[k], g[k].end(), ltO);
                }
                r.insert(r.end(), g[k].begin(), g[k].begin() + tk[k]);
            }
            o.swap(r);
        }
        if ((int)o.size() > w) {
            std::nth_element(o.begin(), o.begin() + w, o.end(), ltO);
            o.resize(w);
        }  // 截断以后的先后次序会影响下一帧，所以这一步的算法不能换
        ix.clear();
        for (auto &z : o)
            ix.push_back(z.i);
    };
    struct Q9 {
        float s;
        uint32_t i;
        uint64_t e;
    };
    std::vector<Q9> q9, q8;
    std::vector<uint32_t> g9q, gn9, gt9;
    std::vector<uint64_t> gk9;
    auto pickQ =
        [&](std::vector<uint32_t> &ix,
            int w) {  // 大格子（c3）平分：每个大格子里先按小格子（c4，已经混进了 c3）留第一名，再按 s3 取前 K 个
            q9.clear();
            g9q.clear();
            gn9.clear();
            gk9.assign(1 << 18, 0);
            gt9.assign(1 << 18, 0);
            const uint64_t *mc = c3.d();
            so.run(U, c4.d(), s3.d(), ex.d(), [&](const K9 *i, const K9 *e) {
                while (i < e) {
                    const uint64_t cc = i->c, m = mc[i->i] | 1;
                    size_t h = m * 0x9e3779b97f4a7c15ull >> 46;
                    while (gk9[h] && gk9[h] != m)
                        h = (h + 1) & 0x3ffff;
                    if (!gk9[h]) {
                        gk9[h] = m;
                        gt9[h] = (uint32_t)gn9.size();
                        gn9.push_back(0);
                    }
                    gn9[gt9[h]]++;
                    g9q.push_back(gt9[h]);
                    q9.push_back({s3[i->i], i->i, ex[i->i]});
                    while (i < e && i->c == cc)
                        i++;
                }
            });
            const size_t G = gn9.size();
            size_t lo = 0, hi = 1;
            for (uint32_t z : gn9)
                hi = std::max<size_t>(hi, z);
            auto tot = [&](size_t K) {
                size_t t = 0;
                for (uint32_t z : gn9)
                    t += std::min<size_t>(K, z);
                return t;
            };
            if (tot(hi) <= (size_t)w)
                lo = hi;
            else
                while (lo < hi) {
                    size_t m = (lo + hi + 1) / 2;
                    if (tot(m) <= (size_t)w)
                        lo = m;
                    else
                        hi = m - 1;
                }
            static const bool dbg9 = getenv("TRKD") != nullptr;
            if (dbg9)
                fprintf(stderr, "   大格子 %zu 每格 %zu 候选 %zu\n", G, lo, U.size());
            std::vector<size_t> st9(G + 1, 0), at9;
            for (size_t g = 0; g < G; g++)
                st9[g + 1] = st9[g] + gn9[g];
            at9.assign(st9.begin(), st9.end() - 1);
            q8.resize(q9.size());
            for (size_t z = 0; z < q9.size(); z++)
                q8[at9[g9q[z]]++] = q9[z];
            ix.clear();
            size_t more = (size_t)w > tot(lo) ? (size_t)w - tot(lo) : 0;
            for (size_t g = 0; g < G; g++) {
                auto b = q8.begin() + st9[g], e = q8.begin() + st9[g + 1];
                const size_t n9 = gn9[g];
                size_t K = std::min(lo, n9);
                if (K < n9 && more > 0) {
                    K++;
                    more--;
                }
                if (K < n9)
                    std::nth_element(b, b + K, e,
                                     [](const Q9 &a, const Q9 &d) { return a.s != d.s ? a.s > d.s : a.e < d.e; });
                for (size_t z = 0; z < K; z++)
                    ix.push_back((b + z)->i);
            }
        };
    auto pickM = [&](std::vector<uint32_t> &ix, int w) {
        std::sort(ix.begin(), ix.end(), [&](uint32_t a, uint32_t b) {
            if (c2[a] != c2[b])
                return c2[a] < c2[b];
            if (c1[a] != c1[b])
                return c1[a] < c1[b];
            if (s1[a] != s1[b])
                return s1[a] > s1[b];
            return ex[a] < ex[b];
        });
        std::vector<std::pair<int, uint32_t>> o;
        std::vector<std::pair<size_t, size_t>> g;
        for (size_t i = 0; i < ix.size();) {
            size_t j = i, o0 = o.size();
            while (j < ix.size() && c2[ix[j]] == c2[ix[i]]) {
                size_t k = j;
                int r = 0;
                while (k < ix.size() && c2[ix[k]] == c2[ix[i]] && c1[ix[k]] == c1[ix[j]]) {
                    if (r < c.per)
                        o.push_back({r, ix[k]});
                    r++;
                    k++;
                }
                j = k;
            }
            g.push_back({o0, o.size()});
            i = j;
        }
        size_t lo = 1, hi = 1;
        for (auto &z : g)
            hi = std::max(hi, z.second - z.first);
        auto tot = [&](size_t K) {
            size_t t = 0;
            for (auto &z : g)
                t += std::min(K, z.second - z.first);
            return t;
        };
        if (tot(hi) <= (size_t)w)
            lo = hi;
        else
            while (lo < hi) {
                size_t m = (lo + hi + 1) / 2;
                if (tot(m) <= (size_t)w)
                    lo = m;
                else
                    hi = m - 1;
            }
        ix.clear();
        for (auto &z : g) {
            auto b = o.begin() + z.first, e = o.begin() + z.second;
            size_t K = std::min(lo, z.second - z.first);
            auto lt = [&](const std::pair<int, uint32_t> &a, const std::pair<int, uint32_t> &q) {
                if (a.first != q.first)
                    return a.first < q.first;
                if (s1[a.second] != s1[q.second])
                    return s1[a.second] > s1[q.second];
                return ex[a.second] < ex[q.second];
            };
            if (K < z.second - z.first)
                std::nth_element(b, b + K, e, lt);
            for (size_t i = 0; i < K; i++)
                ix.push_back((b + i)->second);
        }
    };
    auto sg9 = [](const S &s) {
        const int p = s.sgP;
        return p < 1    ? 0.f
               : p == 1 ? 6 - s.sgT * 60
               : p == 2 ? 6 + s.sgR * 30
               : p == 3 ? 36.f
               : p == 4 ? 37 + (2 - s.sgT) * 60
                        : 160.f;
    };  // 触碰开关全碰亮以后，门走了几帧
    const bool slow =
        W.skS || W.osS ||
        !W.dts
             .empty();  // 有慢动作的房间：各个状态的一帧不一样长，展开之前先定好（step 里每一步开头也会定），和走的先后无关
    Far far;
    far.make(W);
    uint64_t sx[128];  // sx：同一个父亲已经走出来的摘要
    struct Out {
        uint32_t i;
        Act a;
    };
    std::vector<Out> xs;
    const uint32_t NIL = Back::NIL;
    std::vector<uint32_t> nwh,
        lv;  // lv：占着的格子，从前到后；xs：这一层出了房的（父亲名次、动作），层末按名次的先后重走一遍、结算
    std::vector<Act> as;
    std::vector<uint32_t> A, B9, C9, ct, li, nsl, nrc;
    std::vector<char> in;
#ifdef CHKSC
    static const bool CK9 = true;
#else
    static const bool CK9 = false;
#endif
    Same9 sm;
    const bool mxOK = W.bump.empty() && !W.pfN && !W.hasPf && !W.skS && W.skT.empty();
    for (int t = 0; t < c.T && !F.empty(); t++) {
        const int wd9 = c.tw > 0 && t >= c.tw ? c.w2 : c.width;
        LSim m(W);
        m.far = &far;
        const size_t P = F.size();
        uq.clear();
        for (auto p : {&c1, &c2, &c3, &c4, &ex})
            p->n = 0;
        for (auto p : {&s1, &s2, &s3})
            p->n = 0;
        par.n = 0;
        act.n = 0;
        auto out = [&](const Node &n, uint64_t x, size_t i, Act a) {
            const float st9 = 1e-5f * std::min(110.f, std::max(0.f, n.s.stam)) +
                              (W.hasSG ? 4e-5f * sg9(n.s) : 0.f); /* 别的都一样时留体力多的 */
            uq.cnt[Uniq::hi(x)]++;
            ex.add(x);
            par.add((uint32_t)i);
            act.add(a);
            if (c.both) {
                uint64_t C[4];
                float Z[3];
                c.both(n, C, Z);
                if (c.eq3)
                    c4.add(C[3]);
#ifdef CHKSC
                if (C[0] != c.cell(n) || C[1] != c.cell2(n) || Z[0] != c.score(n) || Z[1] != c.score2(n)) {
                    fprintf(stderr, "两种算法不一样 t%d %d %d %d %d | %.9g %.9g | %.9g %.9g\n", t, C[0] != c.cell(n),
                            C[1] != c.cell2(n), Z[0] != c.score(n), Z[1] != c.score2(n), Z[0], c.score(n), Z[1],
                            c.score2(n));
                    static int nb = 0;
                    if (++nb > 20)
                        abort();
                }
#endif
                c1.add(C[0]);
                s1.add(Z[0] + st9);
                if (two) {
                    c2.add(C[1]);
                    s2.add(Z[1] + st9);
                    if (three) {
                        c3.add(C[2]);
                        s3.add(Z[2] + st9);
                    }
                }
                return;
            }
            c1.add(c.cell(n));
            s1.add(c.score(n) + st9);
            if (two) {
                c2.add(c.cell2(n));
                s2.add(c.score2(n) + st9);
                if (three) {
                    c3.add(c.cell3(n));
                    s3.add(c.score3(n) + st9);
                    if (c.eq3)
                        c4.add(c.cell4(n));
                }
            } else if (c.macro)
                c2.add(c.macro(n));
        };
        auto fin = [&](const Node &n, uint32_t i, Act a) {
            const int g = c.goal(n);
            if (g != -1 && g && (int)R.goals.size() < c.maxGoals) {
                R.goals.push_back({t, F.bk.pin(F.rc[i]), a, R.keep(n)});
                if (firstGoal < 0)
                    firstGoal = t;
            }
        };  // 出了房的：要不要、要就记下
        const size_t nk = F.who.size();
        xs.clear();
        lv.clear();
        for (size_t k = 0; k < nk; k++)
            if (F.who[k] != NIL)
                lv.push_back((uint32_t)k);
        for (size_t l = 0; l < P; l++) {
            const uint32_t k = lv[l], i = F.who[k];
            if (l + 1 < P)
                pre64(F.at(lv[l + 1]), st);
            ly.open(&pa, F.at(k));
            if (slow)
                m.setDT(
                    pa.s); /* 父亲按在内存里挨着的次序走，不按名次跳着读；和次序有关的几处（重复的留谁、出房的结算、不用截断时的排法）都按名次来 */
            m.look(pa.s);
            const Node &f = pa;
            sm.on = false;
            if (paused(W, f.s))
                as.assign(1, mk(0, 0, 0, 0)); /* 暂停中：按什么都一样 */
            else if (wy || f.s.chs) {
                ly.copy(&g9, &f);
                preMove(m, g9.s);
                gen(m, g9, as, c.op);
                genMore(m, g9, as, c.op);
            } else {
                gen(m, f, as, c.op);
                genMore(m, f, as, c.op);
                sm.set(m, f.s, as, mxOK, f.pj);
            }
            if (c.nodash) {
                size_t u9 = 0;
                for (Act z9 : as)
                    if (!(z9 >> 7 & 3) || (z9 & 0x8000))
                        as[u9++] = z9;
                as.resize(u9);
                if (as.empty())
                    as.push_back(mk(0, 0, 0, 0));
            }
            int sn = 0;
            for (Act ac : as) {
                if (c.filt && !c.filt(f, ac))
                    continue;
                const bool sk9 = sm.dup(ac);
                if (sk9 && !CK9)
                    continue;
                Node &n = ch;
                ly.copy(&n, &f);
                apply(m, n, ac);
                if (n.s.dead)
                    continue;
                if (n.s.exit)
                    fixExit(n.s);
                if (c.adv)
                    c.adv(n);
                if (c.prune && c.prune(n))
                    continue;
                if (n.s.exit) {
                    xs.push_back({i, ac});
                    continue;
                }
                const uint64_t x = exact(n);
                bool du = false;
                for (int q = 0; q < sn; q++)
                    du |= sx[q] == x;
                if (sk9 && !du) {
                    static std::atomic<int> nb{0};
                    if (++nb < 20)
                        fprintf(stderr, "先认重复认错了 键%d st%d x%d y%d vx%.2f vy%.2f 脸%d 蹲%d\n", (int)ac,
                                (int)f.s.st, f.s.x, f.s.y, f.s.vx, f.s.vy, (int)f.s.face, (int)f.s.duck);
                }
                if (du)
                    continue;
                if (sn < 128)
                    sx[sn++] = x;
                out(n, x, i, ac);
            }
        }
        std::stable_sort(xs.begin(), xs.end(), [](const Out &a, const Out &b) { return a.i < b.i; });
        for (size_t z = 0; z < xs.size(); z++) {
            const uint32_t i = xs[z].i;
            if (!z || i != xs[z - 1].i) {
                ly.open(&pa, F.at(F.sl[i]));
                m.look(pa.s);
            }
            ly.copy(&ch, &pa);
            apply(m, ch, xs[z].a);
            fixExit(ch.s);
            fin(ch, i, xs[z].a);
        }
        uq.run(ex, par, U);
        const size_t V = U.size();
        auto all = [&] {
            ct.assign(P + 1, 0);
            for (uint32_t q : U)
                ct[par[q] + 1]++;
            for (size_t p = 0; p < P; p++)
                ct[p + 1] += ct[p];
            A.resize(V);
            for (uint32_t q : U)
                A[ct[par[q]]++] = q;
        };  // 全留：按父亲名次排回来
        if (c.macro) {
            all();
            if ((int)V > wd9 / 4)
                pickM(A, wd9);
        } else if (two && (int)V > wd9) {
            pick(A, (int)(wd9 * (1 - c.share2 - (three ? c.share3 : 0))), 0);
            in.assign(ex.n, 0);
            for (uint32_t i : A)
                in[i] = 1;
            pick(B9, (int)(wd9 * c.share2), 1);
            for (uint32_t i : B9)
                if (!in[i]) {
                    in[i] = 1;
                    A.push_back(i);
                }
            if (three) {
                if (c.eq3)
                    pickQ(C9, (int)(wd9 * c.share3));
                else
                    pick(C9, (int)(wd9 * c.share3), 2);
                for (uint32_t i : C9)
                    if (!in[i])
                        A.push_back(i);
            }
        } else if ((int)V > wd9)
            pick(A, wd9, 0);
        else
            all();
        // 选中的真正走出来：按上一帧的状态归堆，没有后代的格子先腾出来；摊开以后原来那格也腾出来，所以一块池子够用
        const size_t C = A.size();
        ct.assign(P + 1, 0);
        for (uint32_t q : A)
            ct[par[q] + 1]++;
        li.resize(C);
        F.fre.clear();
        for (size_t k = nk; k-- > 0;)
            if (F.who[k] == NIL || !ct[F.who[k] + 1])
                F.fre.push_back((uint32_t)k);
        for (size_t p = 0; p < P; p++)
            ct[p + 1] += ct[p];
        for (size_t j = 0; j < C; j++)
            li[ct[par[A[j]]]++] = (uint32_t)j;
        nsl.resize(C);
        nrc.resize(C);
        nwh.assign(nk, NIL);
        for (size_t l = 0; l < P; l++) {
            const uint32_t k9 = lv[l], p = F.who[k9];
            if (l + 12 < P)
                _mm_prefetch((const char *)&F.bk.r[F.rc[F.who[lv[l + 12]]]], _MM_HINT_T0);
            if (l + 5 < P) {
                const uint32_t g = F.bk.r[F.rc[F.who[lv[l + 5]]]].par;
                if (g != NIL)
                    _mm_prefetch((const char *)&F.bk.r[g], _MM_HINT_T0);
            } /* 回溯记录：先取自己的，过几个再取它上一条的 */
            size_t u = p ? ct[p - 1] : 0;
            const size_t v = ct[p];
            if (u < v) {
                if (l + 1 < P)
                    pre64(F.at(lv[l + 1]), st);
                ly.open(&pa, F.at(k9));
                m.look(pa.s);
                F.fre.push_back(k9);
                for (; u < v; u++) {
                    const uint32_t j = li[u], q = A[j], k = F.get();
                    Node *n = &pa;
                    if (u + 1 < v) {
                        ly.copy(&ch, &pa);
                        n = &ch;
                    }
                    apply(m, *n, act[q]);
                    if (c.adv)
                        c.adv(*n);
                    if (c.see)
                        c.see(j, *n);
                    ly.pack(F.at(k), n);
                    if (k >= nwh.size())
                        nwh.resize(k + 1, NIL);
                    nwh[k] = j;
                    nsl[j] = k;
                    nrc[j] = F.bk.mk(F.rc[p], act[q]);
                }
            }
            F.bk.rel(F.rc[p]);
        }
        F.sl.swap(nsl);
        F.rc.swap(nrc);
        F.who.swap(nwh);
        if (c.hook)
            c.hook(t, F);
        if (firstGoal >= 0 && t >= firstGoal + c.stopAfterGoal)
            break;
    }
}
// 从一条回溯记录倒着找回动作；root 返回起点下标
inline std::vector<Act> path(const Result &R, uint32_t k, int *root = nullptr) {
    std::vector<Act> p;
    const Back &b = R.B.bk;
    while (k >= b.nroot) {
        p.push_back(b.r[k].a);
        k = b.r[k].par;
    }
    if (root)
        *root = (int)k;
    std::reverse(p.begin(), p.end());
    return p;
}
// 动作序列 -> 真实逐帧键（含冻结帧）。prev = 前一帧实际按着的键
inline Keys toKeys(const World &W, Node n, const std::vector<Act> &p, unsigned prev) {
    Keys o;
    LSim m(W);
    unsigned pm = prev;
    auto str = [](unsigned k) {
        std::string r;
        const char *q = "LRUDJKXYZVG";
        for (int b = 0; b < 11; b++)
            if (k >> b & 1) {
                if (!r.empty())
                    r += ',';
                r += q[b];
            }
        return r;
    };
    for (Act a : p) {
        if (paused(W, n.s)) {
            o.push_back("!" + W.pzk[n.s.igt + 1]);
            pm = 0;
            m.step(n.s, In());
            n.pj = false;
            continue;
        }
        if (a & 0x8000) {
            o.push_back("@" + std::to_string(a & 0x7FFF));
            pm = 0;
            In i = dec(a, n.pj);
            m.step(n.s, i);
            n.pj = false;
            continue;
        }
        In i = dec(a, n.pj);
        unsigned k = 0;
        if (i.mx < 0)
            k |= 1;
        if (i.mx > 0)
            k |= 2;
        if (i.my < 0)
            k |= 4;
        if (i.my > 0)
            k |= 8;
        if (i.gc)
            k |= 1 << 10;
        auto key = [&](bool c, bool pr, int b) {
            if (!c)
                return;
            unsigned x = 1u << b, y = 2u << b;
            if (pr)
                k |= (pm & x) ? y : x;
            else
                k |= (pm & y) ? y : x;
        };
        key(i.jc, i.jp, 4);
        key(i.xc, i.xp, 6);
        key(i.zc, i.zp, 8);
        o.push_back(str(k) + (i.tk ? k ? ",N,T" : "N,T" : ""));
        pm = k;
        m.step(n.s, i);
        n.pj = i.jc;
        In h = i;
        h.jp = h.xp = h.zp = false;
        while (n.s.freeze) {
            m.step(n.s, h);
            o.push_back(str(k));
        }
    }
    return o;
}
inline void writePlan(const std::string &f, const Keys &k) {
    Keys q;
    for (auto &s : k)
        q.push_back(anaStr(s));
    write_file(f, "{\"input_format\":\"celeste_ai\",\"inputs\":" + inputs_json(compressK(q)) + "}");
}
// 从房间进入帧 e 装入，按计划在 lite 里走到 cut
inline Node seed(const World &W, const std::string &state, const Keys &k, int e, int cut, bool hold) {
    Keys pre(k.begin(), k.begin() + e);
    JV d = simPlayer(state, pre);
    Node n;
    initWorld(n.s, W);
    loadPlayer(n.s, *d.get("player"));
    if (hold) {
        n.s.th = n.s.hold = true;
        n.s.tx = n.s.x;
        n.s.ty = n.s.y - 13;
    }
    LSim m(W);
    unsigned pm = e ? kmask(k[e - 1]) : 0;
    for (int i = e; i < cut; i++) {
        unsigned q = kmask(k[i]);
        m.step(n.s, toInK(k[i], pm));
        pm = q;
    }
    n.pj = pm & (3 << 4);
    return n;
}
}  // namespace beam2
