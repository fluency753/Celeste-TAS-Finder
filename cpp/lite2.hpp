// 轻量物理模型：只算玛德琳和机关，用来粗搜，结果一律放回完整模拟器复核。
// 规则是对照反编译的游戏代码读出来、用 C++ 重写的，这里没有游戏原代码。
// 有：Normal/Climb/Dash/Pickup 状态、实心格、单向平台、刺球、刺、水晶、弹簧（地面/侧面）、Theo、SwapBlock、TempleGate（TouchSwitches/HoldingTheo）、触碰开关。
#pragma once
#include <cstddef>
#include <cstring>
#include "json.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <fstream>
#include <functional>
#include <sstream>
#include <algorithm>
#include <array>
#include <mutex>
#include <unordered_map>
#ifdef __AVX__
#include <immintrin.h>
#endif
#ifndef SPW
#define SPW 2  // 一个窗口最多逐帧算 SPW × 64 颗圆刺
#endif
namespace lite {
static thread_local float DT = 0.0166667f;  // 可变：有时间倍率的段按 World.dts 逐计时帧取
inline float appr(float v, float t, float m) {
    return !(v > t) ? std::min(v + m, t) : std::max(v - m, t);
}
inline int sgn(float v) {
    return (v > 0) - (v < 0);
}
inline int rnd(float v) {
    return (int)std::nearbyintf(v);
}  // round half to even
struct R {
    float x, y, w, h;
};
inline bool hit(float ax, float ay, float aw, float ah, float bx, float by, float bw, float bh) {
    return ax + aw > bx && ay + ah > by && ax < bx + bw && ay < by + bh;
}
struct In {
    int8_t mx = 0, my = 0;
    bool jc = 0, jp = 0, gc = 0, xp = 0, xc = 0, zp = 0, zc = 0, an = 0;
    float fx = 0, fy = 0;
    bool tk = 0;
};  // an：摇杆，fx/fy = Input.Feather.Value（y 向下为正）
struct Spike {
    R r;
    int dir;
    int at = 0;
    int od = 0;
};  // 0 up 1 down 2 left 3 right
struct Spr {
    float x, y;
    int o;
    bool use;
    int at = 0;
    int od = 0;
};  // 0 floor 1 wallLeft 2 wallRight
// 追踪怪自己算的那一份（规则在 seek.inc）：位置、零头、速度、上次见到人在哪、协程还等多久、各状态自己的计时；ph 协程走到第几步，fl 见 seek.inc，rn 挑过几次巡逻点，bc 弹跳框是哪一种。SKB：慢动作倍率、两个正弦、关卡时钟
#define RARE9 __attribute__((noinline, cold))  // 只有少数房间用得到的：不许塞进每步都走的那段里，免得拖慢别的房间
struct SkPath {
    std::vector<std::pair<float, float>> p;
    uint32_t id = 0;
};
struct SKN {
    float rx, ry, vx, vy, lx, ly, wt, u;
    const SkPath *pt;
    int16_t x, y, pi;
    int8_t st, ph;
    uint8_t fl, rn, bc;
};
struct SKB {
    float tr, c1, c2, ta;
    SKN k[8];
};
// 大堂经理自己算的那一份（规则在 osh.inc）：慢动作倍率、关卡时钟、位置、碰撞框横向偏移、冲的速度、离镜头左边多远、竖着追的速度、协程还等多久、重新出现那段动画的计时和第几张；st 状态，ph 协程第几步，ai 第几轮，fl 标记
struct OSB {
    float tr = 1, ta = 0, x = 0, y = 0, cx = 3, spd = 0, off = -48, yap = 100, wt = 0, an = 0;
    int8_t st = 4, ph = 0, ai = 0, af = 0;
    uint8_t fl = 0;
};
// 弹跳球看的钟：进房起关卡走了多少时间（t 这一帧末，p 上一帧末）
struct BCK {
    float t = 0, p = 0;
};
// 雪球自己算的那一份（规则在 snow.inc）：位置、正弦的中心高、正弦走到哪、出屏幕以后等了多久、标记
struct SNB {
    float x = 0, y = 0, ay = 0, sc = 0, rt = 0;
    uint8_t fl = 0;
};
// 节拍块（CassetteBlock）的钟：跟着真的一帧一帧走，冻结的那几帧也算（Celeste.Freeze 一次把冻的时长补上）。多冲一次，按计时它就早 3 帧翻
struct CasS {
    float bt = 0;
    uint8_t bi = 0, ci = 0, fl = 0;
    uint16_t on = 0, low = 0, lf = 0, o1 = 0, o2 = 0;
};  // bt beatTimer；bi beatIndex；ci currentIndex；fl：1 还没更新过（头一次只建声音），2 钟比人物先更新；on 实不实；low 深度 10（人在它下面，比人物先更新）；lf 组长刚实、台速还没清；o1、o2 往下错开几像素（两位）
struct World {
    // 整章一张实心格
    int gx0 = 0, gy0 = 0, gw = 0, gh = 0;
    std::vector<uint8_t> g;
    float bl, bt, br, bb;    // 房间边界
    std::vector<float> dts;  // dts[igt]：从起点数第几个计时帧的时长；空 = 恒定
    std::vector<R> solids, jts, dreams;
    std::vector<std::pair<float, float>> spin;
    std::vector<Spike> spikes;
    std::vector<std::pair<float, float>> refills;
    std::vector<Spr> springs;
    std::vector<std::pair<float, float>> sw, feath;
    struct Bo {
        float x, y;
        bool red;
    };
    std::vector<Bo> boost;
    struct DB {
        R r;
        bool can;
        bool ck = false;
    };
    std::vector<DB> dbk;
    struct ZM {
        R r;
        float tx, ty;
    };
    std::vector<ZM> zips;
    struct WT {
        R r;
        float to;
        float ty = 0;
    };
    std::vector<WT> wts;
    struct NR {
        R r;
        bool st;
    };
    std::vector<NR> nrt;
    std::vector<R> water;
    std::vector<char> fsh, fs1;
    struct KV {
        R r;
        bool h, v, chill = false;
    };  // chill：慢悠悠的那种，够大时只认往左撞
    std::vector<KV> kev;
    struct BP {
        float x, y;
        bool on;
    };
    std::vector<BP> bossT, bbT;
    int trkOff = 0;
    struct BH {
        int t, p;
        float vx;
    };
    std::vector<BH> bhit;
    int bsOff = 0;
    struct CM {
        int x, y, m;
    };
    std::vector<CM> cam;
    struct SHR {
        int8_t k, st;
        bool nr;
        float d, w;
    };
    std::vector<SHR> shT;
    struct BM {
        int8_t ph;
        bool nr;
        float sx, sy;
        int a, b;
    };
    std::vector<BM> bmT;
    bool bmOn =
        false;  // bh：人类碰首领的每一下（碰到、弹开在第几行，弹开的横速）；bmT、shT：首领的激光、子弹每行走到哪一步（ext.fight）；bsOff：起点是第几行（首领、慢动作、弹射、灰尘球各表都从进房那一刻起）
                // 水、Kevin 块、首领每帧的位置（从人类那一遍读来）
    int bOff = getenv("BOFF") ? atoi(getenv("BOFF")) : 0;
    bool fbPre = getenv("FBPOST") == nullptr;
    bool core = false;
    struct Tg {
        float x, y;
        bool of, oi;
    };
    std::vector<Tg> tgs;
    std::vector<R> fireB, iceB;  // 核心章：火冰开关、火墙、冰块；地面不补冲刺，冰地面摩擦 0.3 倍
    struct CbK {
        R r;
        int k;
    };
    std::vector<CbK> cbks;  // 抓不住的墙：0 隐形墙（蹬也不行）1 一直是冰的 2 冷的时候才是冰
    struct FB {
        std::vector<std::pair<float, float>> n;
        std::vector<float> len;
        int amt;
        float off, mult, spd;
    };
    std::vector<FB> fb;
    struct FBS {
        float P[10] = {0}, M = 1;
        uint16_t B[10] = {0};
    } fbA, fbE;
    bool fbSet = false;
    std::vector<float> fbT;
    int fbN = 0;
    uint8_t fbC[10][16] = {{0}};
    struct WB {
        float x, y, h;
        int face;
    };
    std::vector<WB> wb;  // 火球组；传送带墙（face：人朝哪边时用得上）
    std::pair<float, float> fbPos(const FB &f, float p) const {
        if (p <= 0)
            return f.n[0];
        if (p >= 1)
            return f.n.back();
        float L = f.len.back(), q = L * p;
        size_t i = 0;
        for (; i < f.len.size() - 1 && !(f.len[i + 1] > q); i++) {
        }
        float a = f.len[i] / L, b = f.len[i + 1] / L, t = (p - a) / (b - a);
        t = std::max(0.f, std::min(1.f, t));
        return {f.n[i].first + (f.n[i + 1].first - f.n[i].first) * t,
                f.n[i].second + (f.n[i + 1].second - f.n[i].second) * t};
    }
    std::vector<std::pair<float, float>> bump;
    std::vector<std::vector<std::pair<float, float>>> bT;  // 弹跳球：原点；bT[igt]=各球位置（loadB 读入，没有就用原点）
    void loadB(const std::string &f) {
        std::ifstream in(f);
        std::string l;
        while (std::getline(in, l)) {
            std::stringstream s(l);
            int t;
            s >> t;
            std::vector<std::pair<float, float>> p;
            float a, b;
            while (s >> a >> b)
                p.push_back({a, b});
            while ((int)bT.size() <= t)
                bT.push_back(p);
            bT[t] = p;
        }
    }
    std::pair<float, float> bAt(int i, int t) const {
        if (bT.empty())
            return bump[i];
        auto &r = bT[std::min<size_t>(std::max(t, 0), bT.size() - 1)];
        return i < (int)r.size() ? r[i] : std::make_pair(1e9f, 1e9f);
    }
    double gxLo = 1e9, gxHi = -1e9;  // 人类最远横着到过哪（出房那一帧可能飞出去几千像素）：格子砖读到那里
    std::vector<R> md1;              // 第 9 章开头的剧情触发器：碰到以后最多只有 1 次冲刺
    bool space = false;
    std::vector<int> spT;
    int hOff = 0;
    int glN = 0;
    std::vector<R> sbar;
    std::vector<std::vector<int8_t>>
        skD;  // hOff：held.py 给的那几张表，窗口起点在第几行；skD 追踪怪每帧往哪边冲； 水母（Glider）个数；水母碰到就碎的隐形屏障（SeekerBarrier）
    struct FP {
        R r;
        int g;
        bool jt;
        char t;
    };
    std::vector<FP> flo, fgp;
    std::vector<std::pair<int, int>> fgr;
    int fgN = 0;
    bool fgOn = false;
    std::vector<std::vector<R>> ltT;  // 闪电（Lightning）：每一帧有效的那些框，从模拟器录
    // 浮空块（FloatySpaceBlock）自己算：fgp 是各组的块和单向平台，顺序同 Moves；fgr[g] 是第 g 组的 [起, 止)
    // 太空房（Level.InSpace）；spT：每帧镜头上沿（上下出镜头会绕回来）；落地补不补冲刺（Inventory.NoRefills）和改它的触发器
    bool hasSink = false;
    std::vector<R> snk;
    std::vector<uint8_t> xfz, pz;
    std::vector<std::string> pzk;  // 下沉平台（一间最多一个）
    float wtx = 0, w0 = 0;
    float wxAt(int t) const {
        float d = 1000.f * 0.0166667f * t;
        return w0 < wtx ? std::min(w0 + d, wtx) : std::max(w0 - d, wtx);
    }  // 横风：目标与起点那一刻的风速（px/s 的 10 倍）
    bool windLate = getenv("WINDLATE") != nullptr;  // 换房后 WindController 可能排在 Player 之后（实测）
    float wind = 0;
    struct Cl {
        float x, y;
        bool frag;
        float w = 32;
    };
    std::vector<Cl> clouds;  // 竖直风 px/s（只支持 Up）；云 x..x+32
    bool hasSG = false;
    R sg{};
    float sgnx = 0, sgny = 0;
    bool sgV = false;  // SwitchGate（一间最多一个）
    struct MPS {
        int x = 0, y = 0;
        float rx = 0, ry = 0, ay = 0, st = 0;
    };
    std::vector<R> mps;
    std::vector<std::vector<std::pair<float, float>>> mpT;
    int mpOff = 0;
    MPS mpE[4], mpA[4];  // 来回移动的平台：每帧的基准位置从人类那一遍读，踩下去的那几像素自己算
    struct FL {
        R r;
        bool cf;
    };
    std::vector<FL> flb;  // 会掉的块（cf：抓着侧面也算压着）
    struct TP {
        int x, y;
        float ex, ey;
        bool on;
        int h = -1;
        bool pre = false;
    };  // ex、ey：这一帧动了多少；pre：比人物先更新，这一行已经是下一帧的样子
    int evK = 0;
    float evA = 0, evB = 0, evC = 0, evD = 0;
    int evE =
        0;  // 碰到就开始剧情的地方：1 范围（左、上、宽、高） 2 人的横坐标大于 A 3 离 A 不到 B 4 纵坐标不大于 A 5 离（A，B）不超过 C 6 站在地上 7 范围，按受伤框算 8 冲着碰到水晶之心 9 站在能对话的范围里（下一帧按对话） 10 碰到巴德琳弹射（这一间里已经碰过 A 次） 11 碰到最后一次弹射、飞上山顶：碰到的帧要和起飞高低合起来算（B 弹射的 y，C 飞到哪条线算完），evE 底稿起飞以后还要飞几帧
    int trK = 0, trR = 0, trB = -1, trD = 91;
    bool trKey = false;
    float trX = 0, trY = 0, trQx = 0, trQy = 0;
    std::vector<int> trS;
    bool xsOn = false;
    struct OSH {
        float x, y, cx, cy;
        int st;
        bool on;
        int id = 1;
    };
    std::vector<OSH> osT;
    std::vector<std::pair<float, float>> hrt, look;
    std::vector<std::pair<int, int>> swX;
    std::vector<Spike> asp;
    std::vector<char> spAt;  // xsOn：别的实心块由真模拟器给，不从地图读；osT：大堂经理每帧在哪
    std::vector<R> tsb;
    std::vector<std::vector<TP>> tsT;
    int tsOff = 0;
    bool tsPre = false, noDD = false;
    uint32_t tsDr = 0, tsYf = 0;
    struct CaB {
        int8_t ix = 0, g = 0;
        bool ld = false;
    };
    std::vector<CaB> cas;
    size_t casB = 16;
    int casN = 0, casM = 2;
    float casT = 1;
    CasS casA, casE;
    size_t tsK() const {
        return std::min(tsb.size(), casB);
    }  // cas：节拍块（排在 tsb 末尾，从第 casB 块起）的编号、哪一组、是不是组长；casM 几种颜色，casT 快慢；casA、casE 窗口起点和进房时钟走到哪
    // 首领战里按时间走的实心块：每帧位置从人类那一遍读
    struct SN {
        float x, y;
        int id;
    };
    std::vector<SN> snT;  // 雪球：位置跟着人类那一遍；id 第几个（0 没有）
    struct SK {
        float x, y;
        int st;
        bool on;
        float bx = -8, bw = 16, rx = 0, ry = 0;
    };
    std::vector<std::vector<SK>> skT;
    int skOff = 0;  // 追踪怪：位置跟着人类那一遍
    struct PR {
        float x = 0, y = 0, mx = 0, my = 0, ax = 0, ay = 0, hx = 0, hy = 0, cT = 0, eT = 0, gT = 0, c = 0, ly = 0,
              sx = 0, sy = 0;
        int8_t ph = 2;
    };
    PR pfE[8], pfA[8];
    int pfN = 0;
    uint8_t pfOrd = 0xff;  // 河豚：没碰过之前跟着人类那一遍，碰过以后自己算
    bool hasPf = false;
    std::vector<R> exb;  // 身后关上的门：人离开它那一刻起变实心
    struct MB {
        R r;
        int dir;
        bool steer, fast;
    };
    std::vector<MB> mbs;  // 箭头块：0 左 1 右 2 上 3 下
    struct BB {
        R r;
        bool ncm;
    };
    std::vector<BB> bbs;  // 核心弹跳块
    std::vector<std::pair<float, float>> wtT;
    int wtOff = 0;  // 按时间变的风（房里没有风触发器时）：每帧的目标风速
    float wy0 = 0;
    bool dynW = false;  // 竖风目标；dynW：风速从人类那一遍读来，之后自己算
    struct DS {
        R r;
        int dx, dy;
        int ord = 0;
        bool all = false;
    };
    std::vector<DS> dsw;  // 冲刺开关：没按下时是实心，往里冲一下就缩进去
    struct CB {
        R r;
    };
    std::vector<CB> crb;  // 碎块：踩上 0.2 秒后，离开就碎，最多再撑 0.4 秒
    struct SB {
        R r;
        float x1, y1, maxF, maxB;
        int dx, dy;
    };
    std::vector<SB> sbs;
    bool hasSwap = false;  // 换位块，一间最多 9 个
    struct G {
        float x, y, h;
        int type;
        int ord = 0;
    };  // 1 TouchSwitches 2 HoldingTheo 3 NearestSwitch 4 人过去就关 5 人和西奥都过去才关；ord：在房间实体表里排第几（谁先更新）
    bool gtOn = false, skS = false, skPre = true;
    int skN = 0;
    SKB skE{}, skA{};
    bool bcS = false;
    std::vector<float> bcC;  // bcS：弹跳球照时钟查表；bcC 底稿每一行末的钟
    bool snS = false;
    SNB snE, snA;
    std::vector<R> wat;  // snS：雪球照规则算（snE、snA 进房和窗口起点那一刻；wat 叫它出来的触发区）
    bool osS = false, osM = false;
    OSB osE, osA;
    std::vector<float> osC;
    R osG{
        0, 0, 0,
        0};  // osS：大堂经理照规则算（osM：A 面，每轮等的时间不一样；osE、osA 进房和窗口起点那一刻；osC 底稿每一行的关卡时钟；osG 把他叫出来的那块触发区）
    std::vector<std::vector<std::pair<float, float>>> skP;
    std::vector<double> skR;
    float mox = 0, moy = 0;
    std::vector<std::pair<int, int>>
        dbT;  // gtOn：门照规则算；skS：追踪怪照规则算（skPre：慢动作比人先更新；skE、skA 进房和窗口起点那一刻；skP 巡逻点；skR 随机数）；dbT 不自己算时，裂开的墙到第几行碎
    std::vector<G> gates;
    std::string room;
    int maxDash = getenv("MAXD") ? atoi(getenv("MAXD")) : 1;
    bool exitR = true, exitL = true, exitU = true, exitD = true;
    bool sideMax = true;
    // 刺球按 16px 桶
    std::vector<std::vector<int>> bk;
    int bx0 = 0, by0 = 0, bw = 0, bh = 0;
    bool tile(int x0, int y0, int x1, int y1) const {  // [x0,x1) x [y0,y1) 像素
        int a = (x0 - gx0) >> 3, b = (x1 - 1 - gx0) >> 3, c = (y0 - gy0) >> 3, d = (y1 - 1 - gy0) >> 3;
        if (a < 0)
            a = 0;
        if (c < 0)
            c = 0;
        if (b >= gw)
            b = gw - 1;
        if (d >= gh)
            d = gh - 1;
        if (!g9.empty() && b - a < 3 && d - c < 3) {
            static const uint16_t M[3][3] = {{1, 3, 7}, {9, 27, 63}, {73, 219, 511}};
            return b >= a && d >= c && (g9[c * gw + a] & M[d - c][b - a]);
        }  // 人那么大的一框最多碰到 3x3 格：查一次位图
        if (!gI.empty()) {
            if (b < a || d < c)
                return false;
            const int n = gw + 1;
            return gI[(d + 1) * n + b + 1] - gI[c * n + b + 1] - gI[(d + 1) * n + a] + gI[c * n + a];
        }
        for (int j = c; j <= d; j++)
            for (int i = a; i <= b; i++)
                if (g[j * gw + i])
                    return true;
        return false;
    }
    std::vector<uint16_t> g9;
    std::vector<uint32_t>
        gI;  // g9：每格往右往下 3x3 格有没有砖，一格一位；gI：左上角起有几格砖（二维前缀和），大框四次相减就知道
    void mkG9() {
        gI.assign((size_t)(gw + 1) * (gh + 1), 0);
        for (int j = 0; j < gh; j++)
            for (int i = 0; i < gw; i++)
                gI[(j + 1) * (gw + 1) + i + 1] =
                    gI[j * (gw + 1) + i + 1] + gI[(j + 1) * (gw + 1) + i] - gI[j * (gw + 1) + i] + (g[j * gw + i] != 0);
        g9.assign(g.size(), 0);
        for (int j = 0; j < gh; j++)
            for (int i = 0; i < gw; i++) {
                int v = 0;
                for (int q = 0; q < 3; q++)
                    for (int p = 0; p < 3; p++)
                        if (j + q < gh && i + p < gw && g[(j + q) * gw + i + p])
                            v |= 1 << (q * 3 + p);
                g9[j * gw + i] = (uint16_t)v;
            }
    }
    // 浮空块分组（AddToGroupAndFindChildren）：挨着的同种砖、挨着的单向平台算一组；长在上面的弹簧和刺跟着走（at = 200 + 第几块）
    void fgMake() {
        std::vector<char> got(jts.size(), 0);
        auto tch = [](const R &a, const R &b) {
            return hit(a.x - 1, a.y, a.w + 2, a.h, b.x, b.y, b.w, b.h) ||
                   hit(a.x, a.y - 1, a.w, a.h + 2, b.x, b.y, b.w, b.h);
        };
        char tt = 0;
        std::function<void(int)> add = [&](int i) {
            flo[i].g = fgN;
            fgp.push_back(flo[i]);
            R r = flo[i].r;
            for (int k = 0; k < 2; k++)
                for (size_t j = 0; j < jts.size(); j++) {
                    R q = jts[j];
                    if (got[j] || !(k ? hit(r.x, r.y - 1, r.w, r.h + 2, q.x, q.y, q.w, q.h)
                                      : hit(r.x - 1, r.y, r.w + 2, r.h, q.x, q.y, q.w, q.h)))
                        continue;
                    got[j] = 1;
                    fgp.push_back({q, fgN, true, 0});
                    for (size_t m = 0; m < flo.size(); m++)
                        if (flo[m].g < 0 && flo[m].t == tt &&
                            hit(q.x - 1, q.y, q.w + 2, q.h, flo[m].r.x, flo[m].r.y, flo[m].r.w, flo[m].r.h))
                            add((int)m);
                }
            for (size_t m = 0; m < flo.size(); m++)
                if (flo[m].g < 0 && flo[m].t == tt && tch(r, flo[m].r))
                    add((int)m);
        };
        for (size_t i = 0; i < flo.size(); i++)
            if (flo[i].g < 0) {
                int a = (int)fgp.size();
                tt = flo[i].t;
                if (tt == 1) {
                    flo[i].g = fgN;
                    fgp.push_back(flo[i]);
                } else
                    add((int)i);
                fgr.push_back({a, (int)fgp.size()});
                fgN++;
            }
        for (size_t j = jts.size(); j-- > 0;)
            if (got[j])
                jts.erase(jts.begin() + j);
        for (auto &k : springs)
            for (size_t i = 0; i < fgp.size() && !k.at; i++)
                if (hit(k.o == 0   ? k.x - 8
                        : k.o == 1 ? k.x - 1
                                   : k.x - 5,
                        k.o == 0 ? k.y - 5 : k.y - 8, k.o == 0 ? 16 : 6, k.o == 0 ? 6 : 16, fgp[i].r.x, fgp[i].r.y,
                        fgp[i].r.w, fgp[i].r.h))
                    k.at = 200 + (int)i;
        for (auto &k : spikes)
            for (size_t i = 0; i < fgp.size() && !k.at; i++)
                if (hit(k.r.x + (k.dir == 2) - (k.dir == 3), k.r.y + (k.dir == 0) - (k.dir == 1), k.r.w, k.r.h,
                        fgp[i].r.x, fgp[i].r.y, fgp[i].r.w, fgp[i].r.h))
                    k.at = 200 + (int)i;
    }
    // 房间边沿的砖往外延 3 格（LevelLoader 生成地形时的做法）：盖在别的房间、填充块上的不延；顶行、底行是空的，那一列上下 7 格都不延
    void extend(const JV &d) {
        std::vector<uint8_t> cv(g.size(), 0);
        auto in = [&](int i, int j) {
            return i >= 0 && j >= 0 && i < gw && j < gh;
        };
        auto G = [&](int i, int j) {
            return in(i, j) && g[j * gw + i];
        };
        auto C = [&](int i, int j) {
            return !in(i, j) || cv[j * gw + i];
        };
        auto cov = [&](int i, int j) {
            if (in(i, j))
                cv[j * gw + i] = 1;
        };
        auto set = [&](int i, int j, bool v) {
            if (in(i, j))
                g[j * gw + i] = v;
        };
        struct B {
            int l, t, r, b;
        };
        std::vector<B> bs;
        for (auto &r : d["rooms"].a) {
            int x = (int)r["x"].n, y = (int)r["y"].n, w = (int)r["width"].n, h = (int)r["height"].n;
            bs.push_back(
                {(x - gx0) >> 3, (y - gy0) >> 3, ((x - gx0) >> 3) + (w + 7) / 8, ((y - gy0) >> 3) + (h + 7) / 8});
        }
        auto fill = [&](B b) {
            for (int j = std::max(b.t, 0); j < std::min(b.b, gh); j++)
                for (int i = std::max(b.l, 0); i < std::min(b.r, gw); i++)
                    cov(i, j);
        };
        for (auto &b : bs)
            fill(b);
        if (auto fl = d.get("filler"))
            for (auto &r : fl->a) {
                int l = ((int)r.a[0].n - gx0) >> 3, t = ((int)r.a[1].n - gy0) >> 3;
                fill({l, t, l + (int)r.a[2].n / 8, t + (int)r.a[3].n / 8});
            }
        for (auto &b : bs)
            for (int i = std::max(b.l, 0); i < std::min(b.r, gw); i++) {
                if (in(i, b.t) && !G(i, b.t))
                    for (int k = 1; k < 8; k++)
                        cov(i, b.t - k);
                if (in(i, b.b - 1) && !G(i, b.b - 1))
                    for (int k = 1; k < 8; k++)
                        cov(i, b.b - 1 + k);
            }
        for (auto &b : bs) {
            for (int i = std::max(b.l, 0); i < std::min(b.r, gw); i++) {
                for (int k = 1; k < 4 && !C(i, b.t - k); k++)
                    set(i, b.t - k, G(i, b.t));
                for (int k = 1; k < 4 && !C(i, b.b - 1 + k); k++)
                    set(i, b.b - 1 + k, G(i, b.b - 1));
            }
            for (int j = std::max(b.t - 4, 0); j < std::min(b.b + 4, gh); j++) {
                for (int k = 1; k < 4 && !C(b.l - k, j); k++)
                    set(b.l - k, j, G(b.l, j));
                for (int k = 1; k < 4 && !C(b.r - 1 + k, j); k++)
                    set(b.r - 1 + k, j, G(b.r - 1, j));
            }
        }
    }
    void load(const std::string &map, const std::string &rm) {
        room = rm;
        std::ifstream f(map);
        std::stringstream ss;
        ss << f.rdbuf();
        JV d = jparse(ss.str());
        int X0 = 1 << 30, Y0 = 1 << 30, X1 = -(1 << 30), Y1 = -(1 << 30);
        const JV *me = nullptr;
        for (auto &r : d["rooms"].a)
            if (r["name"].s == rm)
                me = &r;
        if (!me)
            throw std::runtime_error("no room " + rm);
        const JV &M = *me;
        auto num = [](const JV &v, const char *k, double z) {
            auto p = v.get(k);
            return p && p->t == JV::NUM ? p->n : z;
        };
        double mx = num(M, "x", 0), my = num(M, "y", 0), mw = num(M, "width", 0), mh = num(M, "height", 0);
        X0 = std::min(mx - 400., gxLo - 40.);
        Y0 = my - 400;
        X1 = std::max(mx + mw + 400, gxHi + 40.);
        Y1 = my + mh + 400;
        X0 = X0 & ~7;
        Y0 = Y0 & ~7;
        gx0 = X0;
        gy0 = Y0;
        gw = (X1 - X0 + 7) / 8;
        gh = (Y1 - Y0 + 7) / 8;
        g.assign((size_t)gw * gh, 0);
        auto put = [&](int px, int py) {
            int i = (px - gx0) >> 3, j = (py - gy0) >> 3;
            if (i >= 0 && j >= 0 && i < gw && j < gh)
                g[j * gw + i] = 1;
        };
        for (auto &r : d["rooms"].a) {
            int rx = num(r, "x", 0), ry = num(r, "y", 0);
            if (auto s = r.get("solids")) {
                int j = 0;
                for (auto &row : s->a) {
                    for (size_t i = 0; i < row.s.size(); i++)
                        if (row.s[i] == '#')
                            put(rx + 8 * (int)i, ry + 8 * j);
                    j++;
                }
            }
        }
        if (auto fl = d.get("filler"))
            for (auto &r : fl->a)
                for (int yy = r.a[1].n; yy < r.a[1].n + r.a[3].n; yy += 8)
                    for (int xx = r.a[0].n; xx < r.a[0].n + r.a[2].n; xx += 8)
                        put(xx, yy);
        extend(d);
        mkG9();
        if (auto sp = M.get("space"))
            space = sp->b;
        {
            int L = 1 << 30, T = 1 << 30;
            for (auto &r : d["rooms"].a) {
                L = std::min<int>(L, num(r, "x", 0));
                T = std::min<int>(T, num(r, "y", 0));
            }
            if (auto fl = d.get("filler"))
                for (auto &r : fl->a) {
                    L = std::min<int>(L, r.a[0].n / 8);
                    T = std::min<int>(T, r.a[1].n / 8);
                }
            mox = (L - 64) / 8 * 8;
            moy = (T - 64) / 8 * 8;
        }  // 整张地图的左上角（SolidTiles 的原点）
        bl = mx;
        bt = my;
        br = mx + mw;
        bb = my + mh;
        if (auto q = me->get("disableDownTransition"))
            if (q->t == JV::BOOL ? q->b : q->n != 0)
                exitD = false; /* 地图写着不许往下换房（Level.EnforceBounds） */
        for (auto &r : d["rooms"].a)
            if (&r != me)
                rms.push_back({(float)num(r, "x", 0), (float)num(r, "y", 0), (float)num(r, "width", 0),
                               (float)num(r, "height", 0)});
        if (auto wp = M.get("windPattern")) {
            std::string z = wp->s;
            if (z == "Up") {
                wind = -40;
                wy0 = -400;
            } else if (z == "Down") {
                wind = 30;
                wy0 = 300;
            } else if (z == "Space") {
                wind = -60;
                wy0 = -600;
            } else if (z == "Left")
                wtx = -400;
            else if (z == "Right")
                wtx = 400;
            else if (z == "LeftStrong")
                wtx = -800;
            else if (z == "RightStrong")
                wtx = 800;
            else if (z == "RightCrazy")
                wtx = 1200;
            w0 = wtx;
        }
        int ord9 = 0;
        for (auto &e : M.get("entities")->a) {
            ord9++;
            std::string t = e["type"].s;
            float x = num(e, "x", 0), y = num(e, "y", 0), w = num(e, "width", 8), h = num(e, "height", 8);
            auto at = [&](const char *k) -> const JV * {
                auto a = e.get("attrs");
                return a ? a->get(k) : nullptr;
            };
            if (t == "spinner") {
                spOd.push_back(ord9);
                spin.push_back({x, y});
                auto p = at("attachToSolid");
                spAt.push_back(p && p->b);
            } else if (t == "npc") {
                if (auto p = at("npc"); p && p->t == JV::STR && p->s == "evil_05" && rm == "c-00")
                    tfY = (float)(my + 180);
            } else if (t == "blackGem")
                hrt.push_back({x, y});
            else if (t == "towerviewer")
                look.push_back({x, y});
            else if (t == "water")
                water.push_back({x, y, w, h});
            else if (t == "crushBlock" && kev.size() < 4) {
                std::string ax = "Both";
                if (auto p = at("axes"))
                    ax = p->t == JV::STR ? p->s : "Both";
                std::transform(ax.begin(), ax.end(), ax.begin(), ::tolower);
                bool ch = false;
                if (auto p = at("chillout"))
                    ch = p->b;
                kev.push_back({{x, y, w, h}, ax != "vertical", ax != "horizontal", ch});
            } else if (t == "booster" && boost.size() < 10) {
                bool rd = false;
                if (auto p = at("red"))
                    rd = p->b;
                boost.push_back({x, y, rd});
            } else if (t == "dashBlock" && dbk.size() < 16) {
                bool c = true;
                if (auto p = at("canDash"))
                    c = p->b;
                dbk.push_back({{x, y, w, h}, c});
            } else if (t == "moveBlock" && mbs.size() < 5) {
                auto b = [&](const char *k, bool z) {
                    auto p = at(k);
                    return p ? p->b : z;
                };
                std::string d = at("direction") ? at("direction")->s : "Left";
                mbs.push_back({{x, y, w, h},
                               d == "Left"    ? 0
                               : d == "Right" ? 1
                               : d == "Up"    ? 2
                                              : 3,
                               b("canSteer", true),
                               b("fast", false)});
            } else if (t == "bounceBlock" && bbs.size() < 6) {
                auto p = at("notCoreMode");
                bbs.push_back({{x, y, w, h}, p && p->b});
            } else if (t == "moveBlock" || t == "bounceBlock")
                solids.push_back({x, y, w, h});
            else if (t == "zipMover" && zips.size() < 7 && e.get("nodes"))
                zips.push_back({{x, y, w, h}, (float)e["nodes"].a[0].a[0].n, (float)e["nodes"].a[0].a[1].n});
            else if (t == "refill")
                refills.push_back({x, y});
            else if (t == "infiniteStar") {
                feath.push_back({x, y});
                bool sh = false, s1 = false;
                if (auto p = at("shielded"))
                    sh = p->b;
                if (auto p = at("singleUse"))
                    s1 = p->b;
                fsh.push_back(sh);
                fs1.push_back(s1);
            } else if (t == "coreModeToggle") {
                core = true;
                auto b = [&](const char *k) {
                    auto p = at(k);
                    return p && p->b;
                };
                tgs.push_back({x, y, b("onlyFire"), b("onlyIce")});
            } else if (t == "fireBarrier") {
                core = true;
                fireB.push_back({x, y, w, h});
            } else if (t == "iceBlock") {
                core = true;
                iceB.push_back({x, y, w, h});
            } else if (t == "bigSpinner")
                bump.push_back({x, y});
            else if (t == "fireBall") {
                FB f;
                f.n.push_back({x, y});
                if (auto nd = e.get("nodes"))
                    for (auto &q : nd->a)
                        f.n.push_back({(float)q.a[0].n, (float)q.a[1].n});
                f.len.assign(f.n.size(), 0);
                for (size_t i = 1; i < f.n.size(); i++)
                    f.len[i] = f.len[i - 1] +
                               std::sqrt((f.n[i].first - f.n[i - 1].first) * (f.n[i].first - f.n[i - 1].first) +
                                         (f.n[i].second - f.n[i - 1].second) * (f.n[i].second - f.n[i - 1].second));
                auto g = [&](const char *k, double z) {
                    auto p = at(k);
                    return p && p->t == JV::NUM ? p->n : z;
                };
                f.amt = g("amount", 1);
                f.off = g("offset", 0);
                f.mult = g("speed", 1);
                f.spd = 60.f / f.len.back() * f.mult;
                fb.push_back(f);
            } else if (t == "wallBooster") {
                bool l = false, nc = false;
                if (auto p = at("left"))
                    l = p->b;
                if (auto p = at("notCoreMode"))
                    nc = p->b;
                if (!nc)
                    wb.push_back({x + (l ? 0.f : 6.f), y, h, l ? -1 : 1});
                cbks.push_back({{x + (l ? 0.f : 6.f), y, 2, h}, nc ? 1 : 2});
            } else if (t == "jumpThru")
                jts.push_back({x, y, w, 5});
            else if (t == "cloud") {
                bool fr = false;
                if (auto p = at("fragile"))
                    fr = p->b;
                bool sm = d["side"].s != "A";
                if (auto p = at("small"))
                    sm = p->b;
                clouds.push_back({sm ? x - 14 : x - 16, y, fr, sm ? 26.f : 32.f});
            } else if (t == "switchGate") {
                hasSG = true;
                sg = {x, y, w, h};
                sgnx = e["nodes"].a[0].a[0].n;
                sgny = e["nodes"].a[0].a[1].n;
                sgV = sgnx == x && sgny != y;
            } else if (t == "fallingBlock" && flb.size() < 20) {
                auto p = at("climbFall");
                flb.push_back({{x, y, w, h}, p ? p->b : true});
            } else if (t == "finalBossMovingBlock" || t == "finalBossFallingBlock")
                tsb.push_back({x, y, w, h});
            else if (t == "eyebomb")
                hasPf = true;
            else if (t == "seekerBarrier")
                sbar.push_back({x, y, w, h});
            else if (t == "exitBlock" && exb.size() < 8)
                exb.push_back({x, y, w, h});
            else if (t == "movingPlatform" && mps.size() < 4) {
                MPS q;
                q.x = (int)x;
                q.y = (int)y;
                mpE[mps.size()] = mpA[mps.size()] = q;
                mps.push_back({x, y, w, 5});
            } else if (t == "sinkingPlatform" && snk.size() < 4) {
                hasSink = true;
                snk.push_back({x, y, w, 5});
            } else if (fgOn && t == "floatySpaceBlock")
                flo.push_back({{x, y, w, h}, -1, false, at("tiletype") ? at("tiletype")->s[0] : '3'});
            else if (fgOn && t == "starJumpBlock" && at("sinks") && at("sinks")->num() != 0)
                flo.push_back({{x, y, w, h}, -1, false, 1});  // 星星块（StarJumpBlock）：只会踩着往下沉，每块自成一组
            else if (gtOn && t == "templeCrackedBlock" && dbk.size() < 16)
                dbk.push_back({{x, y, w, h}, false, true});
            else if (xsOn && (t == "crumbleWallOnRumble" || t == "lockBlock" || t == "templeCrackedBlock" ||
                              t == "floatySpaceBlock" || t == "starJumpBlock" || t == "cassetteBlockOn" ||
                              (t.size() > 6 && t.substr(t.size() - 6) == "Blocks"))) {
            } else if (t == "invisibleBarrier" && !e.get("decal") && !(at("allowClimbing") && at("allowClimbing")->b)) {
                cbks.push_back({{x, y, w, h}, 0});
                solids.push_back({x, y, w, h});
            } else if (t == "invisibleBarrier" || t == "fallingBlock" ||
                       ((t == "finalBossMovingBlock" || t == "finalBossFallingBlock") && tsb.size() >= 8) ||
                       t == "dashBlock" || t == "zipMover" || t == "crumbleWallOnRumble" || t == "lockBlock" ||
                       t == "templeCrackedBlock" || t == "crushBlock" || t == "floatySpaceBlock" ||
                       t == "starJumpBlock" || t == "cassetteBlockOn" ||
                       (t.size() > 6 && t.substr(t.size() - 6) == "Blocks" &&
                        (!getenv("CLUTTER") || strstr(getenv("CLUTTER"), t.c_str()))))
                solids.push_back({x, y, w, h});
            else if (t == "crumbleBlock") {
                if (crb.size() < 8)
                    crb.push_back({{x, y, w, 8}});
                else
                    solids.push_back({x, y, w, 8});
            } else if ((t == "dashSwitchH" || t == "dashSwitchV") && dsw.size() < 8) {
                auto b = [&](const char *k) {
                    auto p = at(k);
                    return p && p->b;
                };
                if (t == "dashSwitchH")
                    dsw.push_back({{x, y, 8, 16}, b("leftSide") ? -1 : 1, 0, ord9, b("allGates")});
                else
                    dsw.push_back({{x, y, 16, 8}, 0, b("ceiling") ? -1 : 1, ord9, b("allGates")});
            } else if (t == "dreamBlock")
                dreams.push_back({x, y, w, h});  // 果冻块：平时是实心，冲刺撞上就穿进去；会动的当不动处理
            else if (t == "spring" || t == "wallSpringLeft" || t == "wallSpringRight") {
                bool u = true;
                if (auto p = at("playerCanUse"))
                    u = p->b;
                springs.push_back({x, y, t == "spring" ? 0 : t == "wallSpringLeft" ? 1 : 2, u});
                springs.back().od = ord9;
            } else if (t == "spikesUp") {
                spikes.push_back({{x, y - 3, w, 3}, 0});
                spikes.back().od = ord9;
            } else if (t == "spikesDown") {
                spikes.push_back({{x, y, w, 3}, 1});
                spikes.back().od = ord9;
            } else if (t == "spikesLeft") {
                spikes.push_back({{x - 3, y, 3, h}, 2});
                spikes.back().od = ord9;
            } else if (t == "spikesRight") {
                spikes.push_back({{x, y, 3, h}, 3});
                spikes.back().od = ord9;
            } else if (t == "touchSwitch")
                sw.push_back({x, y});
            else if (t == "swapBlock") {
                if (sbs.size() < 9) {
                    hasSwap = true;
                    float sx1 = e["nodes"].a[0].a[0].n, sy1 = e["nodes"].a[0].a[1].n,
                          dd = std::sqrt((sx1 - x) * (sx1 - x) + (sy1 - y) * (sy1 - y)), mf = 360.f / dd;
                    sbs.push_back({{x, y, w, h}, sx1, sy1, mf, mf * 0.4f, sgn(sx1 - x), sgn(sy1 - y)});
                }
            } else if (t == "templeGate") {
                std::string ty = at("type") ? at("type")->s : "";
                if (int k9 = ty == "TouchSwitches"                                          ? 1
                             : ty == "HoldingTheo"                                          ? 2
                             : !gtOn                                                        ? 0
                             : ty == "CloseBehindPlayer" || ty == "CloseBehindPlayerAlways" ? 4
                             : ty == "CloseBehindPlayerAndTheo"                             ? 5
                                                                                            : 3;
                    k9 && gates.size() < 10)
                    gates.push_back({x, y, h, k9, ord9});
            }
        }
        fgMake();
        for (auto &k : springs) {
            float x = k.o == 0   ? k.x - 8
                      : k.o == 1 ? k.x - 1
                                 : k.x - 5,
                  y = k.o == 0 ? k.y - 5 : k.y - 8, w = k.o == 0 ? 16 : 6, h = k.o == 0 ? 6 : 16;
            for (size_t i = 0; i < zips.size() && !k.at; i++)
                if (hit(x, y, w, h, zips[i].r.x, zips[i].r.y, zips[i].r.w, zips[i].r.h))
                    k.at = 1 + (int)i;
            for (size_t i = 0; i < kev.size() && !k.at; i++)
                if (hit(x, y, w, h, kev[i].r.x, kev[i].r.y, kev[i].r.w, kev[i].r.h))
                    k.at = 11 + (int)i;
            for (size_t i = 0; i < sbs.size() && !k.at; i++)
                if (hit(x, y, w, h, sbs[i].r.x, sbs[i].r.y, sbs[i].r.w, sbs[i].r.h))
                    k.at = 20 + (int)i;
            for (size_t i = 0; i < mbs.size() && !k.at; i++)
                if (hit(x, y, w, h, mbs[i].r.x, mbs[i].r.y, mbs[i].r.w, mbs[i].r.h))
                    k.at = 30 + (int)i;
            for (size_t i = 0; i < flb.size() && !k.at; i++)
                if (hit(x, y, w, h, flb[i].r.x, flb[i].r.y, flb[i].r.w, flb[i].r.h))
                    k.at = 60 + (int)i;
            for (size_t i = 0; i < mps.size() && !k.at; i++)
                if (hit(x, y, w, h, mps[i].x, mps[i].y, mps[i].w, mps[i].h))
                    k.at = 50 + (int)i;
            for (size_t i = 0; i < bbs.size() && !k.at; i++)
                if (hit(x, y, w, h, bbs[i].r.x, bbs[i].r.y, bbs[i].r.w, bbs[i].r.h))
                    k.at = 40 + (int)i;
        }
        for (auto &k : spikes) {
            auto f = [&](const auto &V, int c) {
                for (size_t i = 0; i < V.size() && !k.at; i++)
                    if (rides(k, V[i].r))
                        k.at = c + (int)i;
            };
            f(zips, 1);
            f(kev, 11);
            f(sbs, 20);
            f(mbs, 30);
            f(flb, 60);
            for (size_t i = 0; i < mps.size() && !k.at; i++)
                if (!k.dir && hit(k.r.x, k.r.y + 1, k.r.w, k.r.h, mps[i].x, mps[i].y, mps[i].w, mps[i].h))
                    k.at = 50 + (int)i;
            f(bbs, 40);
        }  // 长在轨道块、Kevin 块、换位块上的刺跟着走
        for (size_t q = 0, n = 0; q <= spin.size(); q++) {  // 长在会动的块上的圆刺：跟着走
            if (q == spin.size()) {
                spin.resize(n);
                spAt.resize(n);
                break;
            }
            int k = 0;
            if (spAt[q]) {
                auto f = [&](const auto &V, int c) {
                    for (size_t i = 0; i < V.size() && !k; i++)
                        if (spinHit(spin[q].first, spin[q].second, V[i].r.x, V[i].r.y, V[i].r.w, V[i].r.h))
                            k = c + (int)i;
                };
                f(zips, 1);
                f(kev, 11);
                f(sbs, 20);
                f(mbs, 30);
                f(flb, 60);
                f(bbs, 40);
            }
            if (k)
                asp.push_back({{spin[q].first, spin[q].second, 0, 0}, 0, k});
            else {
                spin[n] = spin[q];
                spAt[n++] = spAt[q];
            }
        }
        if (hasSG)
            att(sg, 10);  // 切换门上的刺跟着门走
        for (size_t i = 0; i < tsb.size() && i < 16; i++)
            att(tsb[i], 80 + (int)i);
        if (auto tg = M.get("triggers"))
            for (auto &e : tg->a)
                if (e["type"].s == "eventTrigger")
                    if (auto a = e.get("attrs"))
                        if (auto p = a->get("event"); p && p->s == "ch9_moon_intro")
                            md1.push_back({(float)num(e, "x", 0), (float)num(e, "y", 0), (float)num(e, "width", 8),
                                           (float)num(e, "height", 8)});
        if (auto tg = M.get("triggers"))
            for (auto &e : tg->a)
                if (e["type"].s == "noRefillTrigger") {
                    bool st = false;
                    if (auto a = e.get("attrs"))
                        if (auto p = a->get("state"))
                            st = p->b;
                    nrt.push_back({{(float)num(e, "x", 0), (float)num(e, "y", 0), (float)num(e, "width", 8),
                                    (float)num(e, "height", 8)},
                                   st});
                }
        if (auto tg = M.get("triggers"))
            for (auto &e : tg->a)
                if (e["type"].s == "noRefillTrigger") {
                    bool st = false;
                    if (auto a = e.get("attrs"))
                        if (auto p = a->get("state"))
                            st = p->b;
                    nrt.push_back({{(float)num(e, "x", 0), (float)num(e, "y", 0), (float)num(e, "width", 8),
                                    (float)num(e, "height", 8)},
                                   st});
                }
        if (auto tg = M.get("triggers"))
            for (auto &e : tg->a)
                if (e["type"].s == "windAttackTrigger")
                    wat.push_back({(float)num(e, "x", 0), (float)num(e, "y", 0), (float)num(e, "width", 8),
                                   (float)num(e, "height", 8)});
        if (auto tg = M.get("triggers"))
            for (auto &e : tg->a)
                if (e["type"].s == "windTrigger") {
                    std::string z = e["attrs"]["pattern"].s;
                    float to = z == "RightStrong"  ? 800
                               : z == "LeftStrong" ? -800
                               : z == "Right"      ? 400
                               : z == "Left"       ? -400
                               : z == "RightCrazy" ? 1200
                                                   : 0,
                          ty = z == "Up"      ? -400
                               : z == "Down"  ? 300
                               : z == "Space" ? -600
                                              : 0;
                    wts.push_back({{(float)num(e, "x", 0), (float)num(e, "y", 0), (float)num(e, "width", 8),
                                    (float)num(e, "height", 8)},
                                   to,
                                   ty});
                }
        bx0 = ((int)bl - 64) >> 4;
        by0 = ((int)bt - 64) >> 4;
        bw = (((int)br + 64) >> 4) - bx0 + 1;
        bh = (((int)bb + 64) >> 4) - by0 + 1;
        bk.assign(bw * bh, {});
        for (size_t i = 0; i < spin.size(); i++) {
            int a = ((int)spin[i].first - 8) >> 4, b = ((int)spin[i].first + 8) >> 4,
                c = ((int)spin[i].second - 6) >> 4, dd = ((int)spin[i].second + 6) >> 4;
            for (int q = c; q <= dd; q++)
                for (int p = a; p <= b; p++) {
                    int ii = p - bx0, jj = q - by0;
                    if (ii >= 0 && jj >= 0 && ii < bw && jj < bh)
                        bk[jj * bw + ii].push_back(i);
                }
        }
    }
    // 刺算不算长在这块上（Spikes.IsRiding）：往根部挪一像素才碰到，本来就叠着的不算
    static bool rides(const Spike &k, const R &b) {
        return !hit(k.r.x, k.r.y, k.r.w, k.r.h, b.x, b.y, b.w, b.h) && hit(k.r.x + (k.dir == 2   ? 1
                                                                                    : k.dir == 3 ? -1
                                                                                                 : 0),
                                                                           k.r.y + (k.dir == 0   ? 1
                                                                                    : k.dir == 1 ? -1
                                                                                                 : 0),
                                                                           k.r.w, k.r.h, b.x, b.y, b.w, b.h);
    }
    // 长在按时间走的实心块上的弹簧和刺：跟着走，那块没实时碰不到（99：一直碰不到）
    void att(const R &b, int at) {
        for (auto &k : springs)
            if (!k.at && hit(k.o == 0   ? k.x - 8
                             : k.o == 1 ? k.x - 1
                                        : k.x - 5,
                             k.o == 0 ? k.y - 5 : k.y - 8, k.o == 0 ? 16 : 6, k.o == 0 ? 6 : 16, b.x, b.y, b.w, b.h))
                k.at = at;
        for (auto &k : spikes)
            if (!k.at && rides(k, b))
                k.at = at;
        for (size_t i = 0; i < spin.size(); i++)
            if (spAt[i] && spinHit(spin[i].first, spin[i].second, b.x, b.y, b.w, b.h)) {
                asp.push_back({{spin[i].first, spin[i].second, 0, 0}, 0, at});
                spAt[i] = 0;
                if (spOff.empty())
                    spOff.assign(spin.size(), -1);
                spOff[i] = 1 << 29;
            }
    }
    std::vector<R> rms;
    bool can(float x, float y) const {
        for (auto &r : rms)
            if (x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h)
                return true;
        return false;
    }  // 别的房间
    float tfY = 0;          // 神庙里自己往下落的那条线（5A c-00），0 是没有
    std::vector<int> spOd;  // 每颗圆刺在房间实体里排第几
    static bool spinHit(float sx, float sy, float x, float y, float w, float h) {
        return hit(x, y, w, h, sx - 8, sy - 3, 16, 4) || cirHit(sx, sy, x, y, w, h);
    }
    static bool cirHit(float sx, float sy, float x, float y, float w, float h) {
        float cx = std::max(x, std::min(sx, x + w)), cy = std::max(y, std::min(sy, y + h));
        float dx = sx - cx, dy = sy - cy;
        return dx * dx + dy * dy < 36.f;
    }
    struct TS {
        float x, y;
        int rot;
    };
    std::vector<std::vector<TS>> trk;  // 会动的灰尘球：trk[进房后第 n 帧末]
    void loadTrk(const std::string &f) {
        std::ifstream in(f);
        std::string l;
        trk.clear();
        while (std::getline(in, l)) {
            std::stringstream s(l);
            int t;
            s >> t;
            std::vector<TS> p;
            float a, b;
            int c;
            while (s >> a >> b >> c)
                p.push_back({a, b, c});
            if (trk.empty())
                trk.push_back(p);
            while ((int)trk.size() <= t)
                trk.push_back(p);
            trk[t] = p;
        }
    }
    bool trkHit(int t, float x, float y, float w, float h) const {
        if (trk.empty())
            return false;
        auto &p = trk[std::min<size_t>(std::max(t, 0), trk.size() - 1)];
        for (auto &q : p)
            if (q.rot ? cirHit(q.x, q.y, x, y, w, h) : spinHit(q.x, q.y, x, y, w, h))
                return true;
        return false;
    }  // rot：绕圈的只有圆，没有那条横框
    // 圆刺的真时刻表（CrystalStaticSpinner.Update）：挑出来的几颗逐帧算“看得见”“能碰”，镜头跟着人算（Player.CameraTarget）。n = 0 就是旧做法
    struct SPT {
        int k;
        float x, y, w, h, tx, ty, sx, sy;
        int mx, my;
        bool xo, yo;
    };  // 镜头触发器：k 0 目标 1 偏移 2 横竖分开的目标
    typedef std::array<uint64_t, SPW> SPB;
    struct SPX {
        int n = 0, pad = 0, lk = 0, nt = 0, nk = 1;
        bool lke = false, mute = false, on = false;
        std::vector<float> tc, of;
        alignas(32) float x[SPW * 64], y[SPW * 64];
        std::vector<int16_t> ix, id;
        std::vector<SPB> m5, m25, al, rel,
            fut;  // 第 t 帧：哪几颗轮到 0.05 秒那一查、0.25 秒那一查（有慢动作时按“首领提前几帧被碰”分 16 份），还在不在，要紧不要紧，后面还要不要紧
        std::vector<float> K;
        float K0 = 1.f - (float)std::pow((double)0.01f, (double)0.0166667f);
        std::vector<std::pair<float, float>> lkp;
        float mxo = 0, myo = 0;
        std::vector<SPT> tr;
        std::vector<R> kb;  // 每帧镜头追上几成；锁镜头的东西每帧在哪
        SPB v0{}, c0{};
        float cam[2] = {0, 0}, cof[2] = {0, 0}, anc[2] = {0, 0}, lrp[2] = {0, 0}, cuy = 0;
        uint8_t ig = 0, kb0 = 0;
        uint32_t tr0 = 0;  // 窗口起点那一刻
    } spx;
    static inline thread_local const uint8_t *onM = nullptr;  // stunbeam：每颗刺球此刻有没有碰撞；空 = 全开
    std::vector<int> spOff;  // 人类真的穿过去而没死的圆刺：到第几帧以前不算（离远了还没生效、或查的相位不对）
    int spinWho(float x, float y, float w, float h, int t) const {
        for (size_t i = 0; i < spin.size(); i++)
            if ((spOff.empty() || t > spOff[i]) && spinHit(spin[i].first, spin[i].second, x, y, w, h))
                return (int)i;
        return -1;
    }
    bool spinAny(float x, float y, float w, float h, int t = 1 << 28) const {
        int a = ((int)std::floor(x)) >> 4, b = ((int)std::ceil(x + w)) >> 4, c = ((int)std::floor(y)) >> 4,
            d = ((int)std::ceil(y + h)) >> 4;
        for (int q = c; q <= d; q++)
            for (int p = a; p <= b; p++) {
                int ii = p - bx0, jj = q - by0;
                if (ii < 0 || jj < 0 || ii >= bw || jj >= bh)
                    continue;
                for (int i : bk[jj * bw + ii])
                    if ((!onM || onM[i]) && (spOff.empty() || t > spOff[i]) &&
                        spinHit(spin[i].first, spin[i].second, x, y, w, h))
                        return true;
            }
        return false;
    }
};
enum {
    NORMAL = 0,
    CLIMB = 1,
    DASH = 2,
    BOOST = 4,
    RDASH = 5,
    SQUASH = 6,
    SWIM = 3,
    ATTRACT = 22,
    DUM = 11,
    LAUNCH = 7,
    PICKUP = 8,
    DREAM = 9,
    STAR = 19,
    TFALL = 20
};
static const int SFN = 27;  // 碰到羽毛后第 27 帧发射（动画 + 0.1 秒）
struct S {
    // Madeline
    int x = 0, y = 0;
    float rx = 0, ry = 0, vx = 0, vy = 0;
    int8_t st = 0, face = 1, dashes = 1, moveX = 0;
    bool duck = 0, og = 0, wasOg = 0, autoJ = 0, demo = 0, dashOg = 0;
    float stam = 110, grace = 0, varT = 0, varS = 0, autoT = 0, dcd = 0, drcd = 0, datk = 0, ddx = 0, ddy = 0, bdx = 0,
          aimx = 1, aimy = 0, maxFall = 160, wsT = 1.2f, wrT = 0, wr = 0, hopS = 0, fmT = 0, cnm = 0, wbT = 0;
    int8_t chs = 0, ctd = 0, hl = 0;
    int chx = 0, chy = 0;
    int8_t wsDir = 0, hopW = 0, fmx = 0, wbDir = 0, lastClimb = 0, coph = 0;
    float cow = 0;
    float swapCx = 1, swapCy = 1;
    float clx = 0, cly = 0, llx = 0, lly = 0, lT = 0, jb = 0, xb = 0, zb = 0;
    int8_t freeze = 0;
    bool dead = 0;
    int8_t exit = 0;  // exit 1R 2L 3U 4D 5碰到剧情
    // 拿着的东西
    bool hold = 0;
    float pkT = 0, minHold = 0, osx = 0, osy = 0, ovar = 0;
    int8_t pk = 0;
    float scaleY = 1;
    bool jf = 0;
    float cbx = 0, cby = -12, cox = 0, coy = -12;
    // Theo
    bool th = 0;
    float tx = 0, ty = 0, trx = 0, try_ = 0, tvx = 0, tvy = 0, tnog = 0, tgT = 0, tcT = 0, tplx = 0, tply = 0, tclx = 0,
          tcly = 0, tllx = 0, tlly = 0, tlT = 0, tpx = 0, tpy = 0, tsw = 0;
    int8_t thk = 0;  // tsw、thk：swatTimer、hitSeeker（第几只+1）
    // swap block
    uint8_t dsp = 0;
    uint16_t dsm = 0;
    float dso = 0, dsv = 0;
    int8_t dsi =
        -1;  // 地上的冲刺开关：踩着慢慢陷下去最多 2 像素（dsm 每个 2 位：陷了几像素；dso、dsv 是正在动的那个 dsi 的位置和速度）
    int16_t tsi = 0;
    uint8_t skb = 0, skq = 0;
    struct SM {
        int16_t x = 0, y = 0;
        float rx = 0, ry = 0, vx = 0, vy = 0;
    } skm;
    bool hgt = 0;
    int8_t lk = 0, lki = 0;
    uint8_t kyg = 0;  // skq：被自己弹过、还晕着的那只追踪怪（从 1 数），之后它往哪飘自己算

    float wy = 0, wyt = 0;

    float spr[4] = {0}, spv[4] = {0}, spt[4] = {0};
    int spy[4] = {0};
    int8_t pfz = 0;  // 下沉平台：余数、速度、riseTimer、整数 y
                     // 云：0 等 1 动 2 回 3 消失
    float nwT = 0, sgT = 0, sgR = 0, sgx = 0, sgrx = 0;
    int8_t sgP = 0;  // noWindTimer；移动门：计时、icon.Rate、位置
    uint8_t swOn = 0;
    bool fin = 0;
    bool mdl = 0;  // 碰过 md1，冲刺上限变成 1
    int8_t fgc = -1, fgh = 0;
    int fgx = 0, fgy = 0;
    int16_t fgnx = 0, fgny = 0, fghx = 0, fghy = 0;
    uint64_t fgm =
        0;  // 浮空块走到一半：正在走哪块、它现在的位置、这一组的新偏移、哪些已经走过；翻上边沿时跟着哪一块（块+1）和那时的偏移
    int8_t gh = -1, ca = 0, caF = 0;
    bool hcd = 0, wmu = 0;
    float
        caT = 0,
        gbT = 0,
        gby =
            0;  // 水母：手里是第几只（-1 没有）；拿东西的动作图（名、第几张、计时）；holdCannotDuck、windMovedUp；gliderBoostTimer、gliderBoostDir.Y
    uint8_t exb = 0xff;
    bool wbg = 0;  // 火球：每组进度、速度倍率、碎掉的；正在传送带上
    uint8_t brF[20] = {0};
    float elT = 0, elS = 0;
    bool hot = 1;
    float cmT[4] = {0};
    int8_t cmI[4] = {0};
    float ddT = 0;
    bool dj = 0;
    int8_t bi = -1, bop = -1;
    bool bopx = 0;
    uint8_t boN = 0;
    uint16_t dbx = 0;
    float bcu[10] = {0}, brs[10] = {0}, hsT = 0, wx = 0, wto = 0;
    uint8_t atN = 0, sfW = 0;
    float bfx = 0, bfy = 0, btx = 0, bty = 0, bbp = 0, lax = 0;
    bool laOn = 0;
    int16_t atx = 0, aty = 0;
    int16_t bsT = 0, bsP = 0;
    uint8_t bhk = 0, atP = 0, snb = 0;
    bool jr = 0, rfk = 0;
    float atW = 0;
    uint8_t kvh =
        0;  // bsT、bsP：最近一次碰到、弹开比人类早几帧（之后首领、方块、慢动作的表都错开这么多）；bhk 碰过几下；atP、atW 吸过去的进度
            // 穿果冻块：最早几时能出来；出来以后起跳过没有
    float rfT[16] = {0};
    float sfT = 0, sfL = 0, sfdx = 0, sfdy = 0;
    uint8_t sfN = 0;
    uint16_t fth = 0;
    int igt = 0;
    int t0 = 0;  // t0=进房时的 igt（移动灰尘球按进房后帧数走）
    uint64_t sqv[SPW] = {0}, sqc[SPW] = {0};
    float cmx = 0, cmy = 0, cofx = 0, cofy = 0, cax = 0, cay = 0, clpx = 0, clpy = 0, cuy = 0;
    uint32_t sqh = 0, ctr = 0;
    uint8_t
        cig = 0,
        sqf = 0, ckb = 0,
        bmL =
            0;  // 圆刺：看得见、能碰；镜头位置、偏移、锚点；去重用的摘要；在哪几个镜头触发器里；身边有几颗没生效；bmL 首领激光在不在（要紧的才算）
    // ---- 以下只有部分房间用得到：放在最后，复制时按房间需要截断（CP）
    CasS cs;  // 节拍块
    float bax = 0, bay = 0, bux = 0, buy = 0;
    int16_t bqx = 0, bqy = 0;
    struct SH {
        int16_t x = 0, y = 0, dx = 0, dy = 0;
    } sh[4];
    int8_t bfc = -1;
    uint8_t
        bfw = 99,
        shD = 0,
        shL =
            0;  // 首领躲人的偏移；激光的方向；精灵这一帧画在哪（×512，激光从那里射出来）；子弹：出手点离首领多远（×512）、方向（×32767）；首领朝向、转身后几帧；哪几颗已经散了、哪几颗还要紧
    struct GL {
        float x = 0, y = 0, rx = 0, ry = 0, vx = 0, vy = 0, cT = 0, gT = 0, nT = 0, fT = 0, px = 0, py = 0, cx = 0,
              cy = 0, lx = 0, ly = 0, lT = 0, bc = 0;
        int8_t ph = 0;
    } gl[2];  // 水母：ph 0 没有 1 自由 2 在手里 3 泡泡里
    struct FG {
        double py = 0;
        float px = 0, yl = 0, sk = 0, sw = 0, de = 0, ly = 0;
        int16_t ox = 0, oy = 0;
        int8_t dx = 0, dy = 0;
    } fg[14];
    struct FGL {
        double py = 0;
        float px = 0;
        int16_t ox = 0, oy = 0;
        int8_t i = -1;
    } fgl
        [3];  // fgl：这一帧没跟上的块（第一趟没人踩、第二趟有人踩了，两趟都轮不到它）。浮空块一组：py、px 离原位多少（带零头），ox、oy 整数部分；yLerp、sinkTimer、sineWave、dashEase、dashDirection；ly 是星星块这一帧的台速（蹬它的墙时用得上）
    struct CS {
        float rem = 0, sp = 0, resp = 0;
        int16_t dy = 0;
        int8_t ph = 0;
        bool off = 0;
    } cl[10];
    struct ZS {
        int x = 0, y = 0;
        float rx = 0, ry = 0, at = 0, t = 0, lx = 0, ly = 0;
        int8_t ph = 0;
    } z[7];
    struct GS {
        float h = 0;
        float t = 0;
        int8_t ph = 0;
        bool open = 0, lock = 0;
        float hw = 0.2f, dh = 4, dv = 0;
    } g[10];
    union {
        World::PR pf[8] = {};
        SKB sk9;
        OSB os9;
        SNB sn9;
        BCK bc9;
    };  // 河豚、追踪怪、大堂经理不会在同一间：共用一块地方
    float fbP[10] = {0}, fbM = 1;
    uint16_t fbB[10] = {0};
    struct CC {
        float t = 0;
        int8_t ph = 0, n = 0;
    } cb[8];
    struct KS {
        int x = 0, y = 0;
        float rx = 0, ry = 0, sp = 0, t = 0;
        int16_t fx = 0, fy = 0;
        int8_t ph = 0, dx = 0, dy = 0, qx = 0, qy = 0;
        bool can = 1, slow = 0;
    } k[4];
    World::MPS mp[4];
    struct FS {
        int x = 0, y = 0;
        float ry = 0, sp = 0, t = 0;
        int8_t ph = 0;
        bool tr = 0;
    } fl[6];
    struct SS {
        float x = 0, y = 0, rx = 0, ry = 0, lerp = 0, v = 0, ret = 0, lx = 0, ly = 0;
        int8_t t = 0;
        bool on = 0;
    } sb[9];
    struct MS {
        int x = 0, y = 0;
        float rx = 0, ry = 0, sp = 0, an = 0, ta = 0, t = 0, ct = 0, cr = 0, ns = 0;
        int8_t ph = 0;
        bool tr = false;
    } mb[5];
    struct BS {
        int x = 0, y = 0;
        float rx = 0, ry = 0, ms = 0, dx = 0, dy = 0, rt = 0, be = 0, lx = 0, ly = 0, rf = 0;
        int8_t st = 0;
        bool ice = 0;
    } bb[6];
    FS fx[14];  // 第 7～20 块会掉的
    FS &F(size_t i) { return i < 6 ? fl[i] : fx[i - 6]; }
    const FS &F(size_t i) const { return i < 6 ? fl[i] : fx[i - 6]; }
    static inline size_t CP = 1 << 30;
    static inline uint32_t on = ~0u;
    static inline int nsg = 0;
    static inline size_t sg[32][2] =
        {};  // on：这间房有哪几种机关（按位），算去重摘要时没有的不查；sg：这间房真用得到的几段 [起, 止)，存状态时只存这些
    static inline bool SK = false, OS = false, SN9 = false,
                       BC = false;  // 这一间追踪怪（大堂经理）自己算，pf 那一块存的是 sk9（os9）
    S() {}
    S(const S &o) { std::memcpy((void *)this, (const void *)&o, std::min(CP, sizeof(S))); }
    S &operator=(const S &o) {
        if (this != &o)
            std::memcpy((void *)this, (const void *)&o, std::min(CP, sizeof(S)));
        return *this;
    }
};
inline void setCP(const World &W) {
    size_t c = W.casN ? offsetof(S, bax) : offsetof(S, cs), b0 = c;
    bool all9 = false;
    S::nsg = 0;
    S::sg[S::nsg][0] = 0;
    S::sg[S::nsg++][1] =
        c;  // 每次 up 说的是一段：从上一次的止到这次的止。止还落在前一段里的（两种机关共用一块地方），就不分段，从头整条存到 CP
    auto up = [&](bool on, size_t end, size_t from = 0) {
        if (on) {
            const size_t f = from ? from : b0;
            c = std::max(c, end);
            if (end <= f)
                all9 = true;
            else {
                S::sg[S::nsg][0] = f;
                S::sg[S::nsg++][1] = end;
            }
        }
        b0 = std::max(b0, end);
    };  // from：和前一段共用一块地方的，自己从哪开始
    up(W.bmOn, offsetof(S, gl));
    up(W.glN > 0, offsetof(S, fg));
    up(W.fgN > 0, offsetof(S, cl));
    up(!W.clouds.empty(), offsetof(S, z));
    up(!W.zips.empty(), offsetof(S, g));
    up(!W.gates.empty(), offsetof(S, pf));
    up(W.hasPf, offsetof(S, fbP));
    S::SK = W.skN > 0;
    up(W.skN > 0, offsetof(S, sk9) + offsetof(SKB, k) + W.skN * sizeof(SKN), offsetof(S, sk9));
    S::OS = W.osS;
    if (W.osS)
        up(true, offsetof(S, os9) + sizeof(OSB), offsetof(S, os9));
    S::BC = W.bcS;
    if (W.bcS)
        up(true, offsetof(S, bc9) + sizeof(BCK), offsetof(S, bc9));
    S::SN9 = W.snS;
    if (W.snS)
        up(true, offsetof(S, sn9) + sizeof(SNB), offsetof(S, sn9));
    up(!W.fb.empty(), offsetof(S, cb));
    up(!W.crb.empty(), offsetof(S, k));
    up(!W.kev.empty(), offsetof(S, mp));
    up(!W.mps.empty(), offsetof(S, fl));
    up(!W.flb.empty(), offsetof(S, sb));
    up(!W.sbs.empty(), offsetof(S, mb));
    up(!W.mbs.empty(), offsetof(S, bb));
    up(!W.bbs.empty(), offsetof(S, fx));
    up(W.flb.size() > 6, sizeof(S));
    S::CP = c;
    if (all9) {
        S::nsg = 1;
        S::sg[0][1] = c;
    }
    bool b[] = {W.fgN > 0,      !W.clouds.empty(), !W.kev.empty(),  !W.zips.empty(), !W.snk.empty(),
                !W.mbs.empty(), !W.bbs.empty(),    !W.flb.empty(),  !W.mps.empty(),  !W.crb.empty(),
                !W.sbs.empty(), W.casN > 0,        !W.gates.empty()};
    S::on = 0;
    for (int i = 0; i < 13; i++)
        S::on |= (uint32_t)b[i] << i;
}
// 【改这份模型时】dyn() 里多一种实心块、多一种刺或弹簧，make() 里要跟着加一行；step() 里人走完以后多一样要更新的东西，idle 里要跟着加一条。漏了的话，加 -DCHKSC 编译出来跑会报“提前否决错了”。
// 附近有没有东西：房间按 16 像素一格，每格记下 72 像素以内有哪几类（会动的按一辈子能到的范围算）。展开一个状态之前查一次，没有的那几类整类不碰。只是提前否决，结果不变
struct Far {
    enum : uint32_t { SOL = 1, JT = 2, SPK = 4, SPR = 8, SPN = 16, ASP = 32, ALL = 63 };
    int x0 = 0, y0 = 0, w = 0, h = 0;
    std::vector<uint8_t> c;
    bool dyn = false, idle = false, jtm = false;
    std::vector<float> sv;
    struct FB {
        float l, t, r, b, l2, t2, r2, b2;
        uint64_t m;
    };
    std::vector<FB> fb;
    std::vector<uint32_t> bm,
        fm;  // bm、fm：受伤框左上角（bm）或人的位置（fm）在这一格时，可能碰得到的弹跳球、火球组（一位一个）；sv：W.solids 的左、上、右、下四条边，8 块一组；fb：浮空块每组的外框（前四个只算实心的，后四个连单向平台一起算）和它有哪几块；SOL 实心块、JT 单向平台、SPK 刺、SPR 弹簧、SPN 圆刺、ASP 长在块上的圆刺；dyn：有走到哪算哪的块（Kevin 块、箭头块），要按状态里的位置现看；idle：人走完以后没有别的要更新；jtm：单向平台挤得一处能超过 9 块（jl 只取前 9 块，取到哪几块和站的位置有关）
    void put(float x, float y, float rw, float rh, uint32_t b) {
        auto cl = [](float v, int o, int n) {
            return (int)std::max(-1.f, std::min((float)n, std::floor((v - o) / 16)));
        };
        const int a = std::max(0, cl(x - 72, x0, w)), e = std::min(w - 1, cl(x + rw + 72, x0, w)),
                  f = std::max(0, cl(y - 72, y0, h)), g = std::min(h - 1, cl(y + rh + 72, y0, h));
        for (int j = f; j <= g; j++)
            for (int i = a; i <= e; i++)
                c[j * w + i] |= b;
    }
    // 长在第 at 种块上的东西会被带着走多远：q = 左、右、上、下；false：一直碰不到
    bool rng(const World &W, int at, float *q) {
        q[0] = q[1] = q[2] = q[3] = 0;
        auto to = [&](float a, float b, float pad) {
            q[0] = std::min(q[0], a - pad);
            q[1] = std::max(q[1], a + pad);
            q[2] = std::min(q[2], b - pad);
            q[3] = std::max(q[3], b + pad);
        };
        if (!at)
            return true;
        if (at == 99)
            return false;
        if (at >= 200)
            to(0, 0, 32);
        else if (at == 10) {
            to(0, 0, 8);
            if (W.sgV)
                to(0, W.sgny - W.sg.y, 8);
            else
                to(W.sgnx - W.sg.x, 0, 8);
        } else if (at >= 80) {
            const size_t k = at - 80;
            if (k >= W.casB)
                to(0, 0, 2);
            for (auto &r : W.tsT)
                if (k < r.size() && r[k].on)
                    to(r[k].x - W.tsb[k].x, r[k].y - W.tsb[k].y, 2);
        } else if (at < 10) {
            auto &z = W.zips[at - 1];
            to(0, 0, 8);
            to(z.tx - z.r.x, z.ty - z.r.y, 8);
        } else if (at < 20)
            dyn = true;
        else if (at < 30) {
            auto &z = W.sbs[at - 20];
            to(0, 0, 8);
            to(z.x1 - z.r.x, z.y1 - z.r.y, 8);
        } else if (at < 40)
            dyn = true;
        else if (at >= 60) {
            to(0, 0, 8);
            q[3] = 1e6f;
        } else if (at >= 50) {
            to(0, 0, 8);
            for (auto &r : W.mpT)
                if ((size_t)at - 50 < r.size())
                    to(r[at - 50].first - W.mps[at - 50].x, r[at - 50].second - W.mps[at - 50].y, 8);
        } else
            to(0, 0, 40);
        return true;
    }
    void mark(std::vector<uint32_t> &v, uint32_t b, float xa, float xb, float ya, float yb) {
        auto cl = [](float q, int o, int n) {
            return (int)std::max(-1.f, std::min((float)n, std::floor((q - o) / 16)));
        };
        const int a = std::max(0, cl(xa, x0, w)), e = std::min(w - 1, cl(xb, x0, w)), f = std::max(0, cl(ya, y0, h)),
                  g = std::min(h - 1, cl(yb, y0, h));
        for (int j = f; j <= g; j++)
            for (int i = a; i <= e; i++)
                v[j * w + i] |= b;
    }
    uint32_t bits(const std::vector<uint32_t> &v, int x, int y) const {
        const int i = (x - x0) >> 4, j = (y - y0) >> 4;
        return i < 0 || j < 0 || i >= w || j >= h || v.empty() ? 0xffffffffu : v[j * w + i];
    }  // 房间外头不知道，都当可能
    void round(const World &W) {
        bm.clear();
        fm.clear();
        if (!W.bump.empty()) {
            bm.assign((size_t)w * h, 0);
            for (size_t i = 0; i < W.bump.size() && i < 20; i++) {
                auto P = [&](std::pair<float, float> q) {
                    mark(bm, 1u << i, q.first - 28, q.first + 20, q.second - 28, q.second + 20);
                };
                if (W.bT.empty())
                    P(W.bump[i]);
                else
                    for (size_t t = 0; t < W.bT.size(); t++)
                        P(W.bAt((int)i, (int)t));
            }
        }  // 碰到要离受伤框（最大 8x9）不到 12 像素
        if (!W.fb.empty()) {
            fm.assign((size_t)w * h, 0);
            for (size_t g = 0; g < W.fb.size() && g < 10; g++) {
                auto &n = W.fb[g].n;
                for (size_t i = 0; i < n.size(); i++) {
                    auto &a = n[i], &b = n[i + 1 < n.size() ? i + 1 : i];
                    mark(fm, 1u << g, std::min(a.first, b.first) - 26, std::max(a.first, b.first) + 26,
                         std::min(a.second, b.second) - 34, std::max(a.second, b.second) + 34);
                }
            }
        }
    }  // 火球沿折线走，离人横 24 竖 32 以外的本来就不看
    // 等于“W.solids 里有没有一块和这一框相交”
    bool solid(float x, float y, float w9, float h9) const {
        const float X = x + w9, Y = y + h9;
        const float *p = sv.data();
#ifdef __AVX__
        const __m256 a = _mm256_set1_ps(X), b = _mm256_set1_ps(Y), c9 = _mm256_set1_ps(x), d = _mm256_set1_ps(y);
        for (size_t i = 0; i < sv.size(); i += 32)
            if (_mm256_movemask_ps(
                    _mm256_and_ps(_mm256_and_ps(_mm256_cmp_ps(a, _mm256_loadu_ps(p + i), _CMP_GT_OQ),
                                                _mm256_cmp_ps(b, _mm256_loadu_ps(p + i + 8), _CMP_GT_OQ)),
                                  _mm256_and_ps(_mm256_cmp_ps(c9, _mm256_loadu_ps(p + i + 16), _CMP_LT_OQ),
                                                _mm256_cmp_ps(d, _mm256_loadu_ps(p + i + 24), _CMP_LT_OQ)))))
                return true;
#else
        for (size_t i = 0; i < sv.size(); i += 32)
            for (int k = 0; k < 8; k++)
                if (X > p[i + k] && Y > p[i + 8 + k] && x < p[i + 16 + k] && y < p[i + 24 + k])
                    return true;
#endif
        return false;
    }
    void make(const World &W) {
        sv.assign((W.solids.size() + 7) / 8 * 32, INFINITY);
        for (size_t i = 0; i < W.solids.size(); i++) {
            const R &r = W.solids[i];
            float *p = &sv[i / 8 * 32 + i % 8];
            p[0] = r.x;
            p[8] = r.y;
            p[16] = r.x + r.w;
            p[24] = r.y + r.h;
        }
        fb.clear();
        int z9 = 0;
        for (auto &g : W.fgr) {
            FB q{1e9f, 1e9f, -1e9f, -1e9f, 1e9f, 1e9f, -1e9f, -1e9f, 0};
            if (g.first != z9 || g.second > 64) {
                fb.clear();
                z9 = -1;
                break;
            }
            z9 = g.second;
            for (int i = g.first; i < g.second; i++) {
                const R &r = W.fgp[i].r;
                q.m |= 1ULL << i;
                auto ex = [&](float &l, float &t, float &a, float &b) {
                    l = std::min(l, r.x - 2);
                    t = std::min(t, r.y - 2);
                    a = std::max(a, r.x + r.w + 2);
                    b = std::max(b, r.y + std::max(r.h, 5.f) + 2);
                };
                if (!W.fgp[i].jt)
                    ex(q.l, q.t, q.r, q.b);
                ex(q.l2, q.t2, q.r2, q.b2);
            }
            fb.push_back(q);
        }
        if (z9 != (int)W.fgp.size() || (int)fb.size() != W.fgN)
            fb.clear();  // 外框四边各放宽 2 像素：只用来先挡掉，挡不掉的照旧逐块看
        x0 = ((int)W.bl - 96) & ~15;
        y0 = ((int)W.bt - 96) & ~15;
        w = ((int)W.br + 96 - x0) / 16 + 1;
        h = ((int)W.bb + 96 - y0) / 16 + 1;
        c.assign((size_t)w * h, 0);
        round(W);
        dyn = !W.kev.empty() || !W.mbs.empty();
        float q[4];
        auto P = [&](const R &r, int at, uint32_t b) {
            if (rng(W, at, q))
                put(r.x + q[0], r.y + q[2], r.w + q[1] - q[0], r.h + q[3] - q[2], b);
        };
        for (auto *V : {&W.solids, &W.exb, &W.dreams, &W.fireB, &W.iceB})
            for (auto &r : *V)
                P(r, 0, SOL);
        for (auto &z : W.dbk)
            P(z.r, 0, SOL);
        for (auto &z : W.crb)
            P(z.r, 0, SOL);
        for (auto &z : W.dsw)
            P({z.r.x - 10, z.r.y - 10, z.r.w + 20, z.r.h + 20}, 0, SOL);
        for (auto &z : W.gates)
            P({z.x, z.y, 16, z.h}, 0, SOL);
        if (W.hasSG)
            P(W.sg, 10, SOL);
        for (size_t i = 0; i < W.zips.size(); i++)
            P(W.zips[i].r, 1 + (int)i, SOL);
        for (size_t i = 0; i < W.sbs.size(); i++)
            P(W.sbs[i].r, 20 + (int)i, SOL);
        for (size_t i = 0; i < W.bbs.size(); i++)
            P(W.bbs[i].r, 40 + (int)i, SOL);
        for (size_t i = 0; i < W.flb.size(); i++)
            P(W.flb[i].r, 60 + (int)i, SOL);
        for (auto &z : W.fgp)
            P(z.r, 200, z.jt ? JT : SOL);
        for (size_t i = W.casB; i < W.tsb.size(); i++) {
            const R &r = W.tsb[i];
            P({r.x, r.y, r.w, r.h + 2}, 0, SOL);
        }
        for (size_t i = 0; i < W.tsK(); i++) {
            P(W.tsb[i], 0, SOL);
            float hh = W.tsb[i].h;
            for (auto &r : W.tsT)
                if (i < r.size() && r[i].on)
                    hh = std::max(hh, (float)r[i].h);
            if (!W.tsT.empty())
                P({W.tsb[i].x, W.tsb[i].y, W.tsb[i].w, hh}, 80 + (int)i, SOL);
        }
        for (auto &r : W.jts)
            P(r, 0, JT);
        jtm = false;
        for (auto &r : W.jts) {
            int n = 0;
            for (auto &q : W.jts)
                n += q.x < r.x + r.w + 120 && q.x + q.w > r.x - 120 && q.y < r.y + 120 && q.y > r.y - 120;
            jtm |= n > 9;
        }
        for (auto &r : W.snk)
            put(r.x, r.y - 8, r.w, 1e6f, JT);
        for (size_t i = 0; i < W.mps.size(); i++)
            P(W.mps[i], 50 + (int)i, JT);
        for (auto &z : W.clouds)
            put(z.x, z.y - 64, z.w, 133, JT);
        for (auto &k : W.spikes)
            P(k.r, k.at, SPK);
        for (auto &k : W.springs)
            P({k.x - 14, k.y - 14, 28, 28}, k.at, SPR);
        for (auto &p : W.spin)
            put(p.first - 9, p.second - 7, 18, 14, SPN);
        for (auto &k : W.asp)
            P({k.r.x - 9, k.r.y - 7, 18, 14}, k.at, ASP);
        idle = W.dbT.empty() && !W.dynW && !W.space && !W.glN && W.refills.empty() && W.feath.empty() && W.wind == 0 &&
               W.wtx == 0 && W.exb.empty() && !W.pfN && !W.fgN && W.skT.empty() && W.look.empty() && W.swX.empty() &&
               W.bossT.empty() && W.bbT.empty() && W.tsb.empty() && W.mps.empty() && W.clouds.empty() && !W.hasSG &&
               W.wts.empty() && W.boost.empty() && W.mbs.empty() && !W.spx.n && W.bbs.empty() && W.dsw.empty() &&
               W.gates.empty() && W.crb.empty() && !W.hasSwap && W.zips.empty() && W.kev.empty() && W.flb.empty() &&
               W.fb.empty() && !W.osS && !W.snS;
    }
};
struct LSim {
    const World &W;
    explicit LSim(const World &w) : W(w) {}
    const Far *far = nullptr;
    mutable uint32_t fm = 0;
    mutable int fx = 0, fy = 0;  // fm：以 (fx, fy) 为中心 72 像素以内一定没有的几类（按位）
    void look(const S &s) const {
        fm = 0;
        if (!far)
            return;
        const int i = (s.x - far->x0) >> 4, j = (s.y - far->y0) >> 4;
        if (i < 0 || j < 0 || i >= far->w || j >= far->h)
            return;
        uint32_t nr = far->c[j * far->w + i];
        if (far->dyn) {
            auto q = [&](int X, int Y, const R &r) {
                if (X < s.x + 140 && X + r.w > s.x - 140 && Y < s.y + 140 && Y + r.h > s.y - 140)
                    nr |= Far::SOL | Far::SPK | Far::SPR | Far::ASP;
            };
            for (size_t k = 0; k < W.kev.size(); k++)
                q(s.k[k].x, s.k[k].y, W.kev[k].r);
            for (size_t k = 0; k < W.mbs.size(); k++)
                q(s.mb[k].x, s.mb[k].y, W.mbs[k].r);
        }
        fm = Far::ALL & ~nr;
        fx = s.x;
        fy = s.y;
    }
    bool no(const S &s, uint32_t b) const {
        return (fm & b) && (unsigned)(s.x - fx + 40) <= 80u && (unsigned)(s.y - fy + 40) <= 80u;
    }  // 人身边（离中心 40 像素以内时）没有这类
    bool noR(uint32_t b, float x, float y, float w, float h) const {
        return (fm & b) && x >= fx - 72 && x + w <= fx + 72 && y >= fy - 72 && y + h <= fy + 72;
    }  // 这一框里没有这类
    struct JL {
        R a[32];
        int n = 0;
        const R *begin() const { return a; }
        const R *end() const { return a + n; }
    };
#ifdef CHKSC
    static void bad9(const char *k) {
        fprintf(stderr, "提前否决错了 %s\n", k);
        static int n = 0;
        if (++n > 20)
            abort();
    }
    JL jl(const S &s) const {
        if (!s.th && !W.glN && no(s, Far::JT)) {
            const uint32_t b = fm;
            fm = 0;
            JL q = jlF(s);
            fm = b;
            for (auto &r : q)
                if (hit(s.x - 28, s.y - 36, 56, 64, r.x, r.y, r.w, r.h))
                    bad9("jl");
        }
        return jlF(s);
    }
#define JL9 jlF
#else
#define JL9 jl
#endif
    JL JL9(const S &s) const {
        JL q;
        if (!s.th && !W.glN && no(s, Far::JT))
            return q;
        for (auto &r : W.jts)
            if (q.n < 9 && (s.th || (r.x < s.x + 40 && r.x + r.w > s.x - 40 && r.y < s.y + 40 && r.y > s.y - 40)))
                q.a[q.n++] = r;
        for (size_t i = 0; i < W.snk.size(); i++)
            q.a[q.n++] = {W.snk[i].x, (float)s.spy[i], W.snk[i].w, 5};
        for (size_t i = 0; i < W.mps.size(); i++)
            q.a[q.n++] = {(float)s.mp[i].x, (float)s.mp[i].y, W.mps[i].w, 5};
        for (size_t i = 0; i < W.clouds.size(); i++)
            if (!s.cl[i].off && s.cl[i].ph != 3 && W.clouds[i].x < s.x + 40 && W.clouds[i].x + 32 > s.x - 40)
                q.a[q.n++] = {W.clouds[i].x, W.clouds[i].y + s.cl[i].dy, W.clouds[i].w, 5};
        if (W.fgN)
            for (size_t i = 0; i < W.fgp.size(); i++)
                if (W.fgp[i].jt && q.n < 32) {
                    int ox, oy;
                    fgOff(s, (int)i, ox, oy);
                    auto &r = W.fgp[i].r;
                    q.a[q.n++] = {r.x + ox, r.y + oy, r.w, 5};
                }
        return q;
    }
#ifdef CHKSC  // 检查用的编译：每次提前否决、走捷径，都和老老实实查一遍对一对
    template <class F>
    auto two9(const char *k, F f) const {
        auto r = f();
        LSim &m = const_cast<LSim &>(*this);
        const Far *q = far;
        const uint32_t b = fm;
        m.far = nullptr;
        fm = 0;
        auto r0 = f();
        m.far = q;
        fm = b;
        if (r != r0)
            bad9(k);
        return r0;
    }
    bool dyn(const S &s, float x, float y, float w, float h, long long skip = 0) const {
        return two9("dyn", [&] { return dynF(s, x, y, w, h, skip); });
    }
    bool spikeAt(const S &s, int x, int y, bool hurt) const {
        return two9("spikeAt", [&] { return spikeAtF(s, x, y, hurt); });
    }
    bool aspHit(const S &s, float x, float y, float w, float h) const {
        return two9("aspHit", [&] { return aspHitF(s, x, y, w, h); });
    }
    bool spHit(const S &s, float x, float y, float w, float h, int t = 1 << 28) const {
        return two9("spHit", [&] { return spHitF(s, x, y, w, h, t); });
    }
    void clr9(const S &s, int dx, int dy) const {
        S q = s;
        two9("clr", [&] { return 0; });
        LSim &m = const_cast<LSim &>(*this);
        const Far *f = far;
        const uint32_t b = fm;
        m.far = nullptr;
        fm = 0;
        bool z = false;
        for (int d = sgn(dx); q.x != s.x + dx; q.x += d)
            z |= sol(q, q.x + d, q.y);
        for (int d = sgn(dy); q.y != s.y + dy; q.y += d)
            z |= sol(q, q.x, q.y + d) || (d > 0 && jtD(q, q.x, q.y));
        m.far = f;
        fm = b;
        if (z)
            bad9("clr");
    }
    void hz9(const S &s, float hx, float ht, float hw, float hh) const {
        if (no(s, Far::SPK))
            for (auto &k : W.spikes) {
                R r = spk(s, k);
                if (hit(hx, ht, hw, hh, r.x, r.y, r.w, r.h))
                    bad9("spikes");
            }
        if (no(s, Far::SPR))
            for (auto &p : W.springs)
                if (p.use) {
                    R r{p.x, p.y, 0, 0};
                    if (p.at) {
                        Spike q{{p.x, p.y, 0, 0}, 0, p.at};
                        r = spk(s, q);
                    }
                    if (hit(hx, ht, hw, hh, r.x - 10, r.y - 10, 20, 20))
                        bad9("springs");
                }
        if (far) {
            for (size_t i = 0; i < W.bump.size() && i < 20; i++)
                if (!s.brF[i] && !(far->bits(far->bm, (int)hx, (int)ht) >> i & 1)) {
                    auto b = bNow(s, (int)i);
                    float ex = b.first - std::max(hx, std::min(b.first, hx + hw)),
                          ey = b.second - std::max(ht, std::min(b.second, ht + hh));
                    if (ex * ex + ey * ey < 144.f)
                        bad9("bump");
                }
            for (size_t g = 0; g < W.fb.size() && g < 10; g++)
                if (!(far->bits(far->fm, s.x, s.y) >> g & 1))
                    for (int i = 0; i < W.fb[g].amt; i++) {
                        float pc = s.fbP[g] + (float)i / W.fb[g].amt;
                        pc -= (int)pc;
                        auto b = W.fbPos(W.fb[g], pc);
                        if (!(std::fabs(b.first - s.x) > 24 || std::fabs(b.second - s.y) > 32))
                            bad9("fb");
                    }
        }
    }
#define DYN9 dynF
#define SPK9 spikeAtF
#define ASP9 aspHitF
#define SPH9 spHitF
#define TD9
#else
#define DYN9 dyn
#define SPK9 spikeAt
#define ASP9 aspHit
#define SPH9 spHit
#define TD9 = 1 << 28
#endif
    // 弹跳球这一刻在哪。钟和底稿那一行一样就照表；不一样就找钟对得上的那两行，中间取比例
    RARE9 std::pair<float, float> bClk(const S &s, int i, int r) const {
        const auto &C = W.bcC;
        const int n = (int)C.size();
        const float t = W.bOff ? s.bc9.p : s.bc9.t;
        int q = std::max(0, std::min(n - 1, r));
        if (C[q] == t)
            return W.bAt(i, r);
        while (q > 0 && C[q] > t)
            q--;
        while (q + 1 < n && C[q + 1] <= t)
            q++;
        const auto a = W.bAt(i, q);
        if (q + 1 >= n || !(C[q + 1] > C[q]))
            return a;
        const auto b = W.bAt(i, q + 1);
        const float f = std::max(0.f, (t - C[q]) / (C[q + 1] - C[q]));
        if (std::fabs(b.first - a.first) + std::fabs(b.second - a.second) > 24)
            return a;
        return {a.first + (b.first - a.first) * f, a.second + (b.second - a.second) * f};
    }
    std::pair<float, float> bNow(const S &s, int i) const {
        const int r = s.igt - s.t0 - W.bOff + W.trkOff;
        return W.bcS ? bClk(s, i, r) : W.bAt(i, r);
    }
    // ---- 实心
    bool DYN9(const S &s, float x, float y, float w, float h, long long skip = 0) const {
        if (noR(Far::SOL, x, y, w, h))
            return false;
        if (W.core)
            for (auto &r : s.hot ? W.fireB : W.iceB)
                if (hit(x, y, w, h, r.x + 2, r.y + 3, r.w - 4, r.h - 5))
                    return true;  // 火墙、冰块里面还有一块实心（四周各缩 2～3 像素），能隔着它蹬墙
        if (far) {
            if (far->solid(x, y, w, h))
                return true;
        } else
            for (auto &r : W.solids)
                if (hit(x, y, w, h, r.x, r.y, r.w, r.h))
                    return true;
        if (W.trK == 3 && !(skip >> 47 & 1) && hit(x, y, w, h, W.trX, W.trY + s.dsm, 32, 16))
            return true;  // 杂物开关
        if (W.fgN && fgHit(s, x, y, w, h, skip >> 46 & 1) >= 0)
            return true;
        for (size_t i = 0; i < W.flb.size(); i++)
            if (s.F(i).ph != 9 && (skip >> 40 & 255) != (long long)i + 1 &&
                hit(x, y, w, h, s.F(i).x, s.F(i).y, W.flb[i].r.w, W.flb[i].r.h))
                return true;
        if (!W.tsb.empty()) {
            const World::TP *q =
                W.tsT.empty() ? nullptr : W.tsT[std::min<size_t>(std::max<int>(s.tsi, 0), W.tsT.size() - 1)].data();
            if (W.casN) {
                const uint32_t m = s.cs.on & ~(uint32_t)((unsigned long long)skip >> (48 + W.casB));
                for (int i = 0; i < W.casN; i++)
                    if (m >> i & 1) {
                        const R &r = W.tsb[W.casB + i];
                        if (hit(x, y, w, h, r.x, r.y + casO(s, i), r.w, r.h))
                            return true;
                    }
            }
            for (size_t i = 0; i < W.tsK(); i++)
                if (!(skip >> (48 + i) & 1) && !(skip & 4 && W.tsDr >> i & 1)) {
                    if (!q) {
                        if (hit(x, y, w, h, W.tsb[i].x, W.tsb[i].y, W.tsb[i].w, W.tsb[i].h))
                            return true;
                        continue;
                    }
                    const World::TP &b = tsMk >> i & 1 ? W.tsT[tsNw][i] : q[i];
                    if (b.on && hit(x, y, w, h, b.x, b.y, W.tsb[i].w, b.h >= 0 ? b.h : W.tsb[i].h))
                        return true;
                }
        }
        for (size_t i = 0; i < W.exb.size(); i++)
            if ((s.exb >> i & 1) && hit(x, y, w, h, W.exb[i].x, W.exb[i].y, W.exb[i].w, W.exb[i].h))
                return true;
        for (size_t i = 0; i < W.dbk.size(); i++)
            if (!(s.dbx >> i & 1) && hit(x, y, w, h, W.dbk[i].r.x, W.dbk[i].r.y, W.dbk[i].r.w, W.dbk[i].r.h))
                return true;
        for (size_t i = 0; i < W.mbs.size(); i++)
            if (s.mb[i].ph != 4 && !(skip >> (3 + i) & 1) &&
                hit(x, y, w, h, s.mb[i].x, s.mb[i].y, W.mbs[i].r.w, W.mbs[i].r.h))
                return true;
        for (size_t i = 0; i < W.bbs.size(); i++)
            if (s.bb[i].st != 4 && !(skip >> (i < 5 ? 3 + i : 15) & 1) &&
                hit(x, y, w, h, s.bb[i].x, s.bb[i].y, W.bbs[i].r.w, W.bbs[i].r.h))
                return true;
        for (size_t i = 0; i < W.dsw.size(); i++)
            if (!(s.dsp >> i & 1) &&
                hit(x, y, w, h, W.dsw[i].r.x, W.dsw[i].r.y + (s.dsm >> (2 * i) & 3), W.dsw[i].r.w, W.dsw[i].r.h))
                return true;
        for (size_t i = 0; i < W.crb.size(); i++)
            if (s.cb[i].ph != 4 && hit(x, y, w, h, W.crb[i].r.x, W.crb[i].r.y, W.crb[i].r.w, W.crb[i].r.h))
                return true;
        for (size_t i = 0; i < W.kev.size(); i++)
            if (!(skip >> (16 + i) & 1) && hit(x, y, w, h, s.k[i].x, s.k[i].y, W.kev[i].r.w, W.kev[i].r.h))
                return true;
        for (size_t i = 0; i < W.zips.size(); i++)
            if (!(skip >> (8 + i) & 1) && hit(x, y, w, h, s.z[i].x, s.z[i].y, W.zips[i].r.w, W.zips[i].r.h))
                return true;
        if (!(skip & 4))
            for (auto &r : W.dreams)
                if (hit(x, y, w, h, r.x, r.y, r.w, r.h))
                    return true;
        for (size_t i = 0; i < W.sbs.size(); i++)
            if (!(skip >> (20 + i) & 1) && hit(x, y, w, h, s.sb[i].x, s.sb[i].y, W.sbs[i].r.w, W.sbs[i].r.h))
                return true;
        if (W.hasSG && !(skip & 1) &&
            hit(x, y, w, h, W.sg.x + (W.sgV ? 0 : s.sgx), W.sg.y + (W.sgV ? s.sgx : 0), W.sg.w, W.sg.h))
            return true;
        for (size_t i = 0; i < W.gates.size(); i++)
            if (!(skip & 2) && hit(x, y, w, h, W.gates[i].x, W.gates[i].y, W.gates[i].type == 2 ? 16 : 8, s.g[i].h))
                return true;
        return false;
    }
    int ph(const S &s) const { return s.duck ? 6 : 11; }
    bool wat(const S &s, int dy) const {
        if (W.water.empty())
            return false;
        int h = s.st == STAR ? 8 : ph(s);
        float y = s.st == STAR ? s.y - 10 : s.y - h;
        for (auto &r : W.water)
            if (hit(s.x - 4, y + dy, 8, h, r.x, r.y, r.w, r.h))
                return true;
        return false;
    }
    bool swimC(const S &s) const { return wat(s, -8) && wat(s, 0); }
    // ---- 果冻块（Player.DreamDashCheck / DreamDashBegin / DreamDashUpdate / DreamDashEnd）
    static int casO(const S &s, int i) {
        return (s.cs.o1 >> i & 1) + 2 * (s.cs.o2 >> i & 1);
    }  // 第 i 块节拍块往下错开几像素
    bool dreamAt(const S &s, int x, int y) const {
        if (W.noDD)
            return false;
        int h = ph(s);
        for (auto &r : W.dreams)
            if (hit(x - 4, y - h, 8, h, r.x, r.y, r.w, r.h))
                return true;
        if (W.tsDr && !W.tsT.empty()) {
            auto &q = W.tsT[std::min<size_t>(std::max<int>(s.tsi, 0), W.tsT.size() - 1)];
            for (size_t i = 0; i < W.tsb.size(); i++)
                if ((W.tsDr >> i & 1) && q[i].on && hit(x - 4, y - h, 8, h, q[i].x, q[i].y, W.tsb[i].w, W.tsb[i].h))
                    return true;
        }
        return false;
    }
    bool solND(const S &s, int x, int y) const {
        int h = ph(s);
        return W.tile(x - 4, y - h, x + 4, y) || dyn(s, x - 4, y - h, 8, h, 4);
    }
    bool dreamChk(S &s, int dx, int dy) const {
        if ((W.dreams.empty() && !W.tsDr) || !dba(s) || !(dx == sgn(s.ddx) || dy == sgn(s.ddy)) ||
            !dreamAt(s, s.x + dx, s.y + dy))
            return false;
        if (solND(s, s.x + dx, s.y + dy)) {
            int ux = std::abs(dy), uy = std::abs(dx);
            float v = dx ? s.vy : s.vx;
            if (v <= 0)
                for (int n = -1; n >= -4; n--)
                    if (!solND(s, s.x + dx + ux * n, s.y + dy + uy * n)) {
                        s.x += ux * n;
                        s.y += uy * n;
                        return true;
                    }
            if (v >= 0)
                for (int n = 1; n <= 4; n++)
                    if (!solND(s, s.x + dx + ux * n, s.y + dy + uy * n)) {
                        s.x += ux * n;
                        s.y += uy * n;
                        return true;
                    }
            return false;
        }
        return true;
    }
    int dreamUpd(S &s) const {
        s.rx += s.vx * DT;
        {
            int n = rnd(s.rx);
            s.rx -= n;
            s.x += n;
        }
        s.ry += s.vy * DT;
        {
            int n = rnd(s.ry);
            s.ry -= n;
            s.y += n;
        }
        if (s.ddT > 0)
            s.ddT -= DT;
        if (dreamAt(s, s.x, s.y))
            return DREAM;
        if (sol(s, s.x, s.y)) {
            bool ok = false;
            for (int i = 1; i <= 5 && !ok; i++)
                for (int j = -1; j <= 1 && !ok; j += 2)
                    for (int k = 1; k <= 5 && !ok; k++)
                        for (int l = -1; l <= 1 && !ok; l += 2)
                            if (!sol(s, s.x + i * j, s.y + k * l)) {
                                s.x += i * j;
                                s.y += k * l;
                                ok = true;
                            }
            if (!ok) {
                s.dead = true;
                return DREAM;
            }
        }
        if (s.ddT > 0)
            return DREAM;
        frz(s, 3);
        if (jumpP(s) && s.ddx != 0) {
            s.dj = true;
            jump(s);
            return NORMAL;
        }
        if (s.ddy >= 0 || s.ddx != 0) {
            if (s.ddx > 0 && sol(s, s.x - 5, s.y))
                moveHx(s, -5);
            else if (s.ddx < 0 && sol(s, s.x + 5, s.y))
                moveHx(s, 5);
            bool a = climbChk(s, -1, 0), b = climbChk(s, 1, 0);
            if (cur.gc && ((s.moveX == 1 && b) || (s.moveX == -1 && a))) {
                s.face = s.moveX;
                return CLIMB;
            }
        }
        return NORMAL;
    }
    bool sol(const S &s, int x, int y, int h, long long skip = 0) const {
        return W.tile(x - 4, y - h, x + 4, y) || dyn(s, x - 4, y - h, 8, h, skip);
    }
    bool solS(const S &s, int x, int y) const {
        return W.tile(x - 4, y - 10, x + 4, y - 2) || dyn(s, x - 4, y - 10, 8, 8);
    }
    bool sol(const S &s, int x, int y) const { return s.st == STAR ? solS(s, x, y) : sol(s, x, y, ph(s)); }
    bool jtD(const S &s, int x, int y) const {
        return s.st == STAR ? jtOut(s, x, y - 2, 8, 1) : jtOut(s, x, y, ph(s), 1);
    }
    bool jtOut(const S &s, int x, int y, int h, int dy) const {
        for (const R &r : jl(s))
            if (!hit(x - 4, y - h, 8, h, r.x, r.y, r.w, r.h) && hit(x - 4, y + dy - h, 8, h, r.x, r.y, r.w, r.h))
                return true;
        return false;
    }
    bool onGr(const S &s, int x, int y) const { return sol(s, x, y + 1) || jtD(s, x, y); }
    bool canUn(const S &s) const { return !s.duck || !sol(s, s.x, s.y, 11); }
    bool canUnAt(const S &s, int x) const { return !s.duck || !sol(s, x, s.y, 11); }
    R spk(const S &s, const Spike &k) const {
        if (!k.at)
            return k.r;
        R r = k.r;
        if (k.at >= 200) {
            int ox, oy;
            fgOff(s, k.at - 200, ox, oy);
            r.x += ox;
            r.y += oy;
            return r;
        }
        if (k.at == 10) {
            (W.sgV ? r.y : r.x) += s.sgx;
            return r;
        }
        if (k.at >= 80) {
            if (k.at == 99)
                r.y = -1e7f;
            else if (k.at - 80 >= (int)W.casB) {
                const int c = k.at - 80 - (int)W.casB;
                if (s.cs.on >> c & 1)
                    r.y += casO(s, c);
                else
                    r.y = -1e7f;
            } else if (!W.tsT.empty()) {
                auto &q = W.tsT[std::min<size_t>(std::max<int>(s.tsi, 0), W.tsT.size() - 1)][k.at - 80];
                r.x += q.x - W.tsb[k.at - 80].x;
                r.y += q.y - W.tsb[k.at - 80].y;
                if (!q.on)
                    r.y = -1e7f;
            }
            return r;
        }
        if (k.at < 10) {
            r.x += s.z[k.at - 1].x - W.zips[k.at - 1].r.x;
            r.y += s.z[k.at - 1].y - W.zips[k.at - 1].r.y;
        } else if (k.at < 20) {
            r.x += s.k[k.at - 11].x - W.kev[k.at - 11].r.x;
            r.y += s.k[k.at - 11].y - W.kev[k.at - 11].r.y;
        } else if (k.at < 30) {
            r.x += s.sb[k.at - 20].x - W.sbs[k.at - 20].r.x;
            r.y += s.sb[k.at - 20].y - W.sbs[k.at - 20].r.y;
        } else if (k.at < 40) {
            auto &b = s.mb[k.at - 30];
            r.x += b.x - W.mbs[k.at - 30].r.x;
            r.y += b.y - W.mbs[k.at - 30].r.y;
            if (b.ph == 4 || b.ph == 5 || b.ph == 6)
                r.y = -1e7f;
        } else if (k.at >= 60) {
            auto &b = s.F(k.at - 60);
            r.x += b.x - W.flb[k.at - 60].r.x;
            r.y += b.y - W.flb[k.at - 60].r.y;
            if (b.ph == 9)
                r.y = -1e7f;
        } else if (k.at >= 50) {
            r.x += s.mp[k.at - 50].x - W.mps[k.at - 50].x;
            r.y += s.mp[k.at - 50].y - W.mps[k.at - 50].y;
        } else {
            auto &b = s.bb[k.at - 40];
            r.x += b.x - W.bbs[k.at - 40].r.x;
            r.y += b.y - W.bbs[k.at - 40].r.y;
            if (b.st == 4 || b.rf > 0)
                r.y = -1e7f;
        }
        return r;
    }
    bool SPK9(const S &s, int x, int y, bool hurt) const {
        float h = hurt ? (s.duck ? 4 : 9) : ph(s), t = hurt ? (s.duck ? y - 6 : y - 11) : y - ph(s);
        if (noR(Far::SPK, x - 4, t, 8, h))
            return false;
        for (auto &k : W.spikes) {
            R r = spk(s, k);
            if (hit(x - 4, t, 8, h, r.x, r.y, r.w, r.h))
                return true;
        }
        return false;
    }
    bool ledge(const S &s, int x, int y, bool hurt) const {
        float h = hurt ? (s.duck ? 4 : 9) : ph(s), t = hurt ? (s.duck ? y - 6 : y - 11) : y - ph(s);
        return spHit(s, x - 4, t, 8, h) || aspHit(s, x - 4, t, 8, h) || spikeAt(s, x, y, hurt);
    }
    bool ASP9(const S &s, float x, float y, float w, float h) const {
        if (noR(Far::ASP, x, y, w, h))
            return false;
        for (auto &k : W.asp) {
            R r = spk(s, k);
            if (World::spinHit(r.x, r.y, x, y, w, h))
                return true;
        }
        return false;
    }
    void lift(const S &s, float &lx, float &ly) const {
        lx = s.clx;
        ly = s.cly;
        if (lx == 0 && ly == 0) {
            lx = s.llx;
            ly = s.lly;
        }
        if (std::fabs(lx) > 250)
            lx = 250.f * sgn(lx);
        if (ly > 0)
            ly = 0;
        else if (ly < -130)
            ly = -130;
    }
    static void setLift(S &s, float x, float y) {
        s.clx = x;
        s.cly = y;
        if (x != 0 || y != 0) {
            s.llx = x;
            s.lly = y;
            s.lT = 0.16f;
        }
    }
    // ---- 移动
    // 一路都空着就一步走到：扫过的整块里没有砖、没有实心块（往下走还要没有单向平台），和一个像素一个像素走结果一样
    bool clr(const S &s, int dx, int dy) const {
        if (std::abs(dx + dy) > 24 || (dy > 0 && (!far || far->jtm)))
            return false;
        const bool z = s.st == STAR;
        const int h = z ? 8 : ph(s), l = s.x - 4 + std::min(dx, 0), t = (z ? s.y - 2 : s.y) - h + std::min(dy, 0),
                  w = 8 + std::abs(dx), hh = h + std::abs(dy);
        if (W.tile(l, t, l + w, t + hh) || dyn(s, l, t, w, hh))
            return false;
        if (dy > 0)
            for (const R &r : jl(s))
                if (hit(l, t, w, hh, r.x, r.y, r.w, r.h))
                    return false;
        return true;
    }
#ifdef CHKSC
#define CLR9(s, a, b) clr9(s, a, b);
#define HZ9 hz9(s, hx, ht, hw, hh);
#else
#define CLR9(s, a, b)
#define HZ9
#endif
    bool moveHx(S &s, int n) const {
        if ((n > 1 || n < -1) && clr(s, n, 0)) {
            CLR9(s, n, 0) s.x += n;
            return false;
        }
        int d = n > 0 ? 1 : -1;
        while (n) {
            if (sol(s, s.x + d, s.y)) {
                s.rx = 0;
                return true;
            }
            s.x += d;
            n -= d;
        }
        return false;
    }
    bool moveVx(S &s, int n) const {
        if ((n > 1 || n < -1) && clr(s, 0, n)) {
            CLR9(s, 0, n) s.y += n;
            return false;
        }
        int d = n > 0 ? 1 : -1;
        while (n) {
            if (sol(s, s.x, s.y + d) || (d > 0 && jtD(s, s.x, s.y))) {
                s.ry = 0;
                return true;
            }
            s.y += d;
            n -= d;
        }
        return false;
    }
    bool dba(const S &s) const { return s.datk > 0 || s.st == RDASH; }
    // 撞上可撞碎的块（DashBlock.OnDashed / Player.Rebound）。格子砖也挡着时先算格子砖
    int dashHit(S &s, int dx, int dy) const {
        if (!dba(s) || (W.dbk.empty() && W.kev.empty() && W.dsw.empty()) || (dx ? dx != sgn(s.ddx) : dy != sgn(s.ddy)))
            return 0;
        int h = ph(s), x = s.x + dx - 4, y = s.y + dy - h;
        if (W.tile(x, y, x + 8, y + h))
            return 0;
        for (size_t i = 0; i < W.dsw.size(); i++)
            if (!(s.dsp >> i & 1) && W.dsw[i].dx == dx && W.dsw[i].dy == dy &&
                hit(x, y, 8, h, W.dsw[i].r.x, W.dsw[i].r.y + (s.dsm >> (2 * i) & 3), W.dsw[i].r.w, W.dsw[i].r.h)) {
                dswPress(s, i);
                return 0;
            }  // 地上的开关按下去 8 像素，人跟着掉
        for (size_t i = 0; i < W.dbk.size(); i++)
            if (!(s.dbx >> i & 1) && hit(x, y, 8, h, W.dbk[i].r.x, W.dbk[i].r.y, W.dbk[i].r.w, W.dbk[i].r.h)) {
                if (W.dbk[i].ck || (!W.dbk[i].can && s.st != RDASH))
                    return 0;
                s.dbx |= 1 << i;
                s.pfz = 1;
                return s.st == RDASH ? 2 : 1;
            }
        for (size_t i = 0; i < W.kev.size(); i++)
            if (hit(x, y, 8, h, s.k[i].x, s.k[i].y, W.kev[i].r.w, W.kev[i].r.h)) {
                auto &k = s.k[i];
                if ((dx ? !W.kev[i].h : !W.kev[i].v) || !k.can || (k.dx == -dx && k.dy == -dy) ||
                    (W.kev[i].chill && W.kev[i].r.w >= 48 && W.kev[i].r.h >= 48 && dx >= 0))
                    return 0;
                s.kvh++;
                if (!(k.qx || k.qy) || !(std::abs(k.qx) == std::abs(dx))) {
                    if (!(k.qx || k.qy)) {
                        k.fx = k.x;
                        k.fy = k.y;
                        k.qx = -dx;
                        k.qy = -dy;
                    }
                }
                k.dx = -dx;
                k.dy = -dy;
                k.can = false;
                k.ph = 9;
                k.t = 0.4f;
                k.rx = k.ry = 0;
                k.sp = 0;
                return s.st == RDASH ? 2 : 1;
            }
        return 0;
    }
    void rebound(S &s, int d) const {
        s.vx = d * 120.f;
        s.vy = -120.f;
        s.varS = s.vy;
        s.varT = 0.15f;
        s.autoJ = true;
        s.autoT = 0;
        s.datk = 0;
        s.wsT = 1.2f;
        s.wbT = 0;
        s.fmT = 0;
        setState(s, NORMAL);
    }
    void colH(S &s) const {
        if (s.st == DREAM)
            return;
        if (s.st == STAR) {
            if (s.sfT < 0.2f)
                s.vx = 0;
            else
                s.vx *= -0.5f;
            return;
        }
        if (W.fgN)
            fgDash(s, sgn(s.vx), 0);
        if (int q = s.st == STAR ? 0 : dashHit(s, sgn(s.vx), 0)) {
            if (q == 1)
                rebound(s, -sgn(s.vx));
            return;
        }
        if (s.st == DASH || s.st == RDASH) {
            if (s.og && !([&] {
                    int d = sgn(s.vx);
                    return sol(s, s.x + d, s.y, 6);
                })()) {
                s.duck = true;
                return;
            }
            if (s.vy == 0 && s.vx != 0)
                for (int i = 1; i <= 4; i++)
                    for (int k = 1; k >= -1; k -= 2) {
                        int d = sgn(s.vx), xx = s.x + d, yy = s.y + i * k;
                        if (!sol(s, xx, yy) && sol(s, xx, yy - k) && !ledge(s, xx, yy, true)) {
                            moveVx(s, i * k);
                            moveHx(s, d);
                            return;
                        }
                    }
        }
        if (dreamChk(s, sgn(s.vx), 0)) {
            setState(s, DREAM);
            s.datk = 0;
            return;
        }
        if (s.wrT <= 0) {
            s.wr = s.vx;
            s.wrT = 0.06f;
        }
        s.vx = 0;
        s.datk = 0;
        if (s.st == RDASH)
            setState(s, SQUASH);
    }
    // 杂物开关（ClutterSwitch.OnDashed）：带着往下的冲刺踩上去。开关当场往下掉 10 像素（所以紧接着那段“往边上挪几像素”会看到脚下是空的），冻 0.2 秒；人这一帧末进剧情状态（clUpd）
    // 开关自己的高低也跟着人走：人站上去慢慢往下陷（没按下最多 4 像素，按下以后最多 2 像素），走开再弹回来。dsm 陷了几像素（按下再加 10），dso 带零头的，dsv 速度
    RARE9 void clPress(S &s) const {
        const int h = ph(s), x = s.x - 4, y = s.y + 1 - h;
        if (W.tile(x, y, x + 8, y + h) || !hit(x, y, 8, h, W.trX, W.trY + s.dsm, 32, 16))
            return;
        s.bhk = 1;
        s.bsT = (int16_t)(W.trR - (s.igt - s.t0 + W.tsOff));
        s.tsi = (int16_t)W.trR;
        s.lk = 9;
        s.atN = 0;
        s.dsm += 10;
        s.dso += 10;
        frz(s, 12);
    }
    RARE9 void clUpd(S &s) const {
        if (s.lk == 9) {
            if (s.st != DUM) {
                setState(s, NORMAL);
                s.st = DUM;
                s.wbT = s.wrT = 0;
                s.hopW = 0;
                s.atP = 0;
            } else if (++s.atN >= W.trD) {
                setState(s, NORMAL);
                s.lk = 0;
                s.atN = 0;
            }
        }  // 开关排在人物后面更新：这一帧末进剧情状态，再过 91 帧的末尾放人
        const float at = s.bhk ? 10.f : 0.f;
        const int h = ph(s), o = s.dsm;
        const bool on = hit(s.x - 4, s.y - h, 8, h, W.trX, W.trY + o - 1, 32, 16);
        if (!on && s.dsi < 0)
            return;
        if (s.dsi < 0) {
            s.dsi = 0;
            s.dso = (float)o;
            s.dsv = 0;
        }
        if (on)
            s.dsv = appr(std::max(s.dsv, 0.f), 70.f, 200.f * DT);
        else
            s.dsv = appr(std::min(s.dsv, 0.f), -150.f, 200.f * DT);
        const float t = appr(W.trY + s.dso, W.trY + at + (on ? s.bhk ? 2.f : 4.f : 0.f), nf(std::fabs(s.dsv) * DT)) -
                        W.trY,
                    ly = (t - s.dso) / DT;
        s.dso = t;
        const int n = o + rnd(t - o);
        if (n != o) {
            int X = (int)W.trX, Y = (int)W.trY + o;
            plat(s, X, Y, 32, 16, 0, ly, 1LL << 47, 0, n - o);
            s.dsm = (uint16_t)n;
            if (s.dead)
                return;
        }
        if (!on && t == at)
            s.dsi = -1;
    }
    void colV(S &s) const {
        if (s.st == DREAM)
            return;
        if (W.trK == 3 && !s.bhk && s.st != PICKUP && s.st != STAR && s.vy > 0 && dba(s) && s.ddy > 0)
            clPress(s);
        if (s.st == STAR) {
            if (s.sfT < 0.2f)
                s.vy = 0;
            else
                s.vy *= -0.5f;
            return;
        }
        if (W.fgN && fgDash(s, 0, sgn(s.vy)) && s.st == RDASH)
            return;
        if (int q = s.st == PICKUP ? 0 : dashHit(s, 0, sgn(s.vy))) {
            if (q == 1)
                rebound(s, 0);
            return;
        }
        if (s.vy > 0) {
            if ((s.st == DASH || s.st == RDASH) && !s.dashOg) {
                if (s.vx <= 0.01f)
                    for (int n = -1; n >= -4; n--)
                        if (!onGr(s, s.x + n, s.y)) {
                            moveHx(s, n);
                            moveVx(s, 1);
                            return;
                        }
                if (s.vx >= -0.01f)
                    for (int n = 1; n <= 4; n++)
                        if (!onGr(s, s.x + n, s.y)) {
                            moveHx(s, n);
                            moveVx(s, 1);
                            return;
                        }
            }
            if (dreamChk(s, 0, 1)) {
                setState(s, DREAM);
                s.datk = 0;
                return;
            }
            if (s.ddx != 0 && s.ddy > 0 && s.vy > 0) {
                s.ddx = sgn(s.ddx);
                s.ddy = 0;
                s.vy = 0;
                s.vx *= 1.2f;
                s.duck = true;
            }
            if (s.st != CLIMB) {
                float a = std::min(s.vy / 240.f, 1.f);
                s.scaleY = 1 + (0.4f - 1) * a;
            }
        } else {
            if (s.vy < 0) {
                int m = 4;
                if (dba(s) && std::fabs(s.vx) < 0.01f)
                    m = 5;
                if (s.vx <= 0.01f)
                    for (int j = 1; j <= m; j++)
                        if (!sol(s, s.x - j, s.y - 1)) {
                            s.x -= j;
                            s.y -= 1;
                            return;
                        }
                if (s.vx >= -0.01f)
                    for (int j = 1; j <= m; j++)
                        if (!sol(s, s.x + j, s.y - 1)) {
                            s.x += j;
                            s.y -= 1;
                            return;
                        }
                if (s.varT < 0.15f)
                    s.varT = 0;
            }
            if (dreamChk(s, 0, sgn(s.vy))) {
                setState(s, DREAM);
                s.datk = 0;
                return;
            }
        }
        s.datk = 0;
        s.vy = 0;
        if (s.st == RDASH)
            setState(s, SQUASH);
    }
    void moveH(S &s, float m, bool cb) const {
        s.rx += m;
        int n = rnd(s.rx);
        if (n) {
            s.rx -= n;
            if (moveHx(s, n) && cb)
                colH(s);
        }
    }
    void moveV(S &s, float m, bool cb) const {
        s.ry += m;
        int n = rnd(s.ry);
        if (n) {
            s.ry -= n;
            if (moveVx(s, n) && cb)
                colV(s);
        }
    }
    // ---- 状态切换
    void setState(S &s, int st) const {
        if (s.st == st)
            return;
        int old = s.st;
        s.st = st;
        if (old == NORMAL) {
            s.wbT = 0;
            s.wrT = 0;
            s.hopW = 0;
        } else if (old == CLIMB) {
            s.wrT = 0;
            s.wbg = false;
        } else if (old == DASH) {
            if (s.coph < 3)
                boostEv(s);
            s.demo = false;
        } else if (old == BOOST) {
            auto &B = W.boost[s.bi < 0 ? 0 : s.bi];
            float ty = std::floor(B.y + 2 + ph(s) / 2.f);
            moveH(s, (float)((double)B.x - (double)s.x - (double)s.rx), false);
            moveV(s, (float)((double)ty - (double)s.y - (double)s.ry), false);
        } else if (old == RDASH) {
            if (s.coph < 3)
                boostEv(s);
        } else if (old == DREAM) {
            if (!s.dj) {
                s.autoJ = true;
                s.autoT = 0;
            }
            if (!nrf(s))
                s.dashes = std::max<int>(s.dashes, W.maxDash);
            s.stam = 110;
            if (s.ddx != 0) {
                s.grace = 0.1f;
                s.dj = true;
            } else
                s.grace = 0;
        } else if (old == STAR) {
            if (sol(s, s.x, s.y, 11)) {
                s.y -= 2;
                if (sol(s, s.x, s.y, 11)) {
                    s.y += 2;
                    s.duck = true;
                    s.y -= 2;
                    if (sol(s, s.x, s.y, 6))
                        s.dead = true;
                }
            }
        }
        s.coph = 0;
        s.cow = 0;
        if (st == DASH || st == RDASH)
            s.gbT = 0.55f;
        else if (st == BOOST && s.hold)
            dropHeld(s, 0);
        if (st == STAR) {
            s.duck = false;
            s.sfN = 0;
            s.sfT = 2.f;
            s.sfL = 0;
            s.grace = 0;
            s.stam = 110;
        }
        if (st == DREAM) {
            s.vx = s.ddx * 240.f;
            s.vy = s.ddy * 240.f;
            s.ddT = 0.1f;
            s.stam = 110;
            s.dj = false;
        }
        if (st == NORMAL)
            s.maxFall = 160;
        else if (st == BOOST) {
            s.dashes = std::max<int>(s.dashes, W.maxDash);
            s.stam = 110;
            s.boN = 0;
        } else if (st == RDASH) {
            s.dashOg = false;
            frz(s, 3);
            s.dcd = 0.2f;
            s.drcd = 0.1f;
            s.datk = 0.3f;
            s.ddx = s.ddy = 0;
            s.vx = s.vy = 0;
            if (!s.og && canUn(s))
                s.duck = false;
            s.coph = 1;
        } else if (st == SQUASH)
            s.hsT = 0.1f;
        else if (st == SWIM) {
            if (s.vy > 0)
                s.vy *= 0.5f;
            s.stam = 110;
        } else if (st == ATTRACT) {
            s.vx = s.vy = 0;
            s.atN = 0;
        } else if (st == DUM) {
            s.vx = s.vy = 0;
            s.atN = 0;
            s.bbp = 0;
            s.dashes = W.maxDash > 1 ? 1 : W.maxDash;
            s.stam = 110;
        } else if (st == CLIMB) {
            s.autoJ = false;
            s.vx = 0;
            s.vy *= 0.2f;
            s.wsT = 1.2f;
            s.cnm = 0.1f;
            s.wbT = 0;
            s.lastClimb = 0;
            for (int i = 0; i < 2; i++) {
                if (sol(s, s.x + s.face, s.y))
                    break;
                s.x += s.face;
            }
        } else if (st == DASH) {
            s.dashOg = s.og;
            frz(s, 3);
            s.dcd = 0.2f;
            s.drcd = 0.1f;
            s.wsT = 1.2f;
            s.datk = 0.3f;
            s.bdx = s.vx;
            s.vx = s.vy = 0;
            s.ddx = s.ddy = 0;
            s.coph = 1;
            if (!s.og && s.duck && canUn(s))
                s.duck = false;
            else if (!s.duck && (s.demo || cur.my == 1))
                s.duck = true;
        } else if (st == PICKUP) {
            s.pk = 0;
            s.osx = s.vx;
            s.osy = s.vy;
            s.ovar = s.varT;
            s.vx = s.vy = 0;
            s.cbx = s.tx - s.x;
            s.cby = s.ty - s.y;
            s.cox = s.cbx;
            s.coy = s.cby;
        }
    }
    mutable In cur;
    mutable uint32_t tsMk = 0;
    mutable int tsNw = 0;  // 这一帧里已经挪过的按时间走的块：别的块推人时看到的是它的新位置
    bool dashReady(const S &s) const {
        return (s.xb > 0 || s.zb > 0 || cur.xp || cur.zp) && s.dcd <= 0 && s.dashes > 0;
    }
    int startDash(S &s) const {
        s.dashes--;
        s.demo = s.zb > 0 || cur.zp;
        s.xb = s.zb = 0;
        cur.xp = cur.zp = false;
        return DASH;
    }
    bool jumpP(const S &s) const { return s.jb > 0 || cur.jp; }
    void useJ(S &s) const {
        s.jb = 0;
        cur.jp = cur.jp;
    }  // ConsumeBuffer 只清缓冲；同帧 Pressed 仍为真，但一帧只判一次
    void addLift(S &s) const {
        float a, b;
        lift(s, a, b);
        s.vx += a;
        s.vy += b;
    }
    void jump(S &s) const {
        useJ(s);
        s.grace = 0;
        s.varT = 0.2f;
        s.autoJ = false;
        s.datk = 0;
        s.wsT = 1.2f;
        s.wbT = 0;
        s.vx += 40.f * s.moveX;
        s.vy = -105;
        addLift(s);
        s.varS = s.vy;
        s.scaleY = 1.4f;
        s.jf = true;
    }
    void superJump(S &s) const {
        useJ(s);
        s.grace = 0;
        s.varT = 0.2f;
        s.autoJ = false;
        s.datk = 0;
        s.wsT = 1.2f;
        s.wbT = 0;
        s.vx = 260.f * s.face;
        s.vy = -105;
        addLift(s);
        s.datk = -1e-20f;
        s.gbT = 0.55f;
        s.gby = s.duck ? -0.55557024f : -0.70710677f;
        if (s.duck) {
            s.duck = false;
            s.vx *= 1.25f;
            s.vy *= 0.5f;
        }
        s.varS = s.vy;
        s.scaleY = 1.4f;
        s.jf = true;
    }
    // ---- 节拍块。一拍 1/6 秒，八拍换一种颜色；换之前那一拍先挪 1 像素（WillToggle），换的那一刻只改“该不该实”，块自己下一次更新时才真的变
    void frz(S &s, int n) const {
        if (W.casN) {
            if (s.freeze >= n)
                return;
            casAdv(s, n == 3 ? .05f : n == 6 ? .1f : n == 9 ? .15f : n == 12 ? .2f : n * DT);
        }
        s.freeze = n;
    }  // Celeste.Freeze
    void casLow(S &s, int i) const {
        const R &r = W.tsb[W.casB + i];
        const float t = s.st == STAR ? s.y - 10 : s.y - ph(s);
        const uint16_t b = (uint16_t)(1u << i);
        if ((s.cs.on & b) && t >= r.y + casO(s, i) + r.h - 1)
            s.cs.low |= b;
        else
            s.cs.low &= (uint16_t)~b;
    }
    void casSh(S &s, int i, int d) const {
        const size_t k = W.casB + i;
        const R &r = W.tsb[k];
        int o = casO(s, i), X = (int)r.x, Y = (int)r.y + o;
        if (s.cs.on >> i & 1)
            plat(s, X, Y, r.w, r.h, 0, d / DT, 1LL << (48 + k), 0, d);
        o = std::max(0, std::min(3, o + d));
        const uint16_t b = (uint16_t)(1u << i);
        s.cs.o1 = (uint16_t)(o & 1 ? s.cs.o1 | b : s.cs.o1 & ~b);
        s.cs.o2 = (uint16_t)(o & 2 ? s.cs.o2 | b : s.cs.o2 & ~b);
    }
    void casAdv(S &s, float t) const {
        CasS &c = s.cs;
        c.bt += t;
        if (c.bt < 1.f / 6.f)
            return;
        c.bt -= 1.f / 6.f;
        c.bi++;
        if (c.bi % 8 == 0) {
            c.ci = (uint8_t)((c.ci + 1) % W.casM);
            return;
        }
        if ((c.bi + 1) % 8)
            return;
        const int nx = (c.ci + 1) % W.casM;
        for (int i = 0; i < W.casN && !s.dead; i++)
            if (const int x = W.cas[i].ix; x == nx || x == c.ci) {
                casSh(s, i, c.on >> i & 1 ? 1 : -1);
                casLow(s, i);
            }
    }
    void casMgr(S &s) const {
        if (s.cs.fl & 1)
            s.cs.fl &= 0xfe;
        else
            casAdv(s, DT * W.casT);
    }  // CassetteBlockManager.Update
    // 块要变实、人（或西奥）正在里面：往上顶 1～4 像素；同组别的块再往下 4 像素会碰到，或者没地方，就顶不了（先不变实）
    bool casUp(S &s, int i, bool t9) const {
        const R &r = W.tsb[W.casB + i];
        const int g = W.cas[i].g, h = t9 ? 10 : ph(s);
        auto in = [&](const R &q, float o) {
            return t9             ? hit(s.tx - 4, s.ty - h, 8, h, q.x, q.y + o, q.w, q.h)
                   : s.st == STAR ? hit(s.x - 4, s.y - 10, 8, 8, q.x, q.y + o, q.w, q.h)
                                  : hit(s.x - 4, s.y - h, 8, h, q.x, q.y + o, q.w, q.h);
        };
        if (!in(r, casO(s, i)))
            return true;
        for (int j = 0; j < W.casN; j++)
            if (j != i && W.cas[j].g == g && in(W.tsb[W.casB + j], casO(s, j) + 4))
                return false;
        const uint16_t b = (uint16_t)(1u << i), o = s.cs.on;
        s.cs.on |= b;
        bool ok = false;
        for (int q = 1; q <= 4 && !ok; q++)
            if (t9 ? !thSol(s, s.tx, s.ty - q, 0) : !sol(s, s.x, s.y - q)) {
                if (t9)
                    s.ty -= q;
                else
                    s.y -= q;
                ok = true;
            }
        s.cs.on = o;
        return ok;
    }
    void casOn(S &s, int g) const {
        for (int i = 0; i < W.casN; i++)
            if (W.cas[i].g == g) {
                if (s.th && !s.hold && !casUp(s, i, true))
                    return;
                if (!casUp(s, i, false))
                    return;
            }
        for (int i = 0; i < W.casN; i++)
            if (W.cas[i].g == g) {
                const uint16_t b = (uint16_t)(1u << i);
                s.cs.on |= b;
                if (W.cas[i].ld)
                    s.cs.lf |= b;
                casSh(s, i, -1);
                if (s.dead)
                    return;
                casLow(s, i);
            }
    }
    // m 里的块各更新一次：该虚的往下 1 像素、关掉
    void casUpd(S &s, uint16_t m) const {
        for (int i = 0; m && i < W.casN; i++)
            if (m >> i & 1) {
                const uint16_t b = (uint16_t)(1u << i);
                s.cs.lf &= (uint16_t)~b;
                if (W.cas[i].ix != s.cs.ci && (s.cs.on & b)) {
                    casSh(s, i, 1);
                    if (s.dead)
                        return;
                    s.cs.on &= (uint16_t)~b;
                }
                casLow(s, i);
            }
    }
    void casOff(S &s) const {
        uint32_t dn = 0;
        const uint16_t on = s.cs.on;
        for (int i = 0; i < W.casN; i++)
            if (!(on >> i & 1) && W.cas[i].ix == s.cs.ci && !(dn >> W.cas[i].g & 1)) {
                dn |= 1u << W.cas[i].g;
                bool all = true;
                for (int j = 0; j < W.casN; j++)
                    if (W.cas[j].g == W.cas[i].g && (on >> j & 1))
                        all = false;
                if (all)
                    casOn(s, W.cas[i].g);
                if (s.dead)
                    return;
            }
    }  // 没实的块（深度 8990，最先更新）
    void casLift(S &s, int d) const {
        const int h = ph(s);
        for (int i = 0; i < W.casN; i++)
            if ((s.cs.on >> i & 1) && hit(s.x - 3 * d - 4, s.y - h, 8, h, W.tsb[W.casB + i].x,
                                          W.tsb[W.casB + i].y + casO(s, i), W.tsb[W.casB + i].w, W.tsb[W.casB + i].h)) {
                if (s.cs.lf >> i & 1)
                    setLift(s, 0, -1 / DT);
                return;
            }
    }
    void wallJump(S &s, int d) const {
        s.duck = false;
        useJ(s);
        s.grace = 0;
        s.varT = 0.2f;
        s.autoJ = false;
        s.datk = 0;
        s.wsT = 1.2f;
        s.wbT = 0;
        if (s.gh >= 0) {
            s.fmx = d;
            s.fmT = 0.26f;
        } else if (s.moveX != 0) {
            s.fmx = d;
            s.fmT = 0.16f;
        }
        if (s.clx == 0 && s.cly == 0 && s.llx == 0 && s.lly == 0 && (W.hasSwap || !W.bbs.empty() || W.fgN)) {
            int h = ph(s);
            if (W.fgN)
                if (int i = fgHit(s, s.x - 3 * d - 4, s.y - h, 8, h, false); i >= 0 && W.fgp[i].t == 1)
                    setLift(s, 0, s.fg[W.fgp[i].g].ly);
            for (size_t i = 0; i < W.bbs.size(); i++)
                if (s.bb[i].st != 4 &&
                    hit(s.x - 3 * d - 4, s.y - h, 8, h, s.bb[i].x, s.bb[i].y, W.bbs[i].r.w, W.bbs[i].r.h)) {
                    setLift(s, s.bb[i].lx, s.bb[i].ly);
                    break;
                }
            for (size_t i = 0; i < W.sbs.size(); i++)
                if (hit(s.x - 3 * d - 4, s.y - h, 8, h, s.sb[i].x, s.sb[i].y, W.sbs[i].r.w, W.sbs[i].r.h)) {
                    setLift(s, s.sb[i].lx, s.sb[i].ly);
                    break;
                }
        }
        if (W.casN && s.cs.lf && s.clx == 0 && s.cly == 0 && s.llx == 0 && s.lly == 0)
            casLift(s, d);
        if (s.clx == 0 && s.cly == 0 && s.llx == 0 && s.lly == 0 && !W.tsT.empty() && W.trK != 2) {
            int h = ph(s);
            auto &Q = W.tsT[std::min<size_t>(std::max<int>(s.tsi, 0), W.tsT.size() - 1)];
            for (size_t i = 0; i < W.tsK(); i++)
                if (Q[i].on && hit(s.x - 3 * d - 4, s.y - h, 8, h, Q[i].x, Q[i].y, W.tsb[i].w,
                                   Q[i].h >= 0 ? Q[i].h : W.tsb[i].h)) {
                    setLift(s, Q[i].ex / DT, Q[i].ey / DT);
                    break;
                }
        }
        s.vx = 130.f * d;
        s.vy = -105;
        addLift(s);
        s.varS = s.vy;
        s.scaleY = 1.4f;
        s.jf = true;
    }
    void superWall(S &s, int d) const {
        s.duck = false;
        useJ(s);
        s.grace = 0;
        s.varT = 0.25f;
        s.autoJ = false;
        s.datk = 0;
        s.wsT = 1.2f;
        s.wbT = 0;
        s.datk = -1e-20f;
        s.gbT = 0.55f;
        s.gby = -1;
        s.vx = 170.f * d;
        s.vy = -160;
        addLift(s);
        s.varS = s.vy;
        s.scaleY = 1.4f;
        s.jf = true;
    }
    void climbJump(S &s) const {
        if (!s.og)
            s.stam -= 27.5f;
        jump(s);
        if (s.moveX == 0) {
            s.wbDir = -s.face;
            s.wbT = 0.2f;
        }
    }
    bool bnd(const S &s, int d) const { return s.x - 4 + d * 2 >= W.bl && s.x + 4 + d * 2 < W.br; }
    bool wjc(const S &s, int d) const {
        int n = 3;
        if (dba(s) && s.ddx == 0 && s.ddy == -1) {
            n = 5;
            int want = d <= 0 ? 3 : 2;
            for (auto &k : W.spikes)
                if (k.dir == want) {
                    R r = spk(s, k);
                    if (hit(s.x + d * 5 - 4, s.y - ph(s), 8, ph(s), r.x, r.y, r.w, r.h)) {
                        n = 3;
                        break;
                    }
                }
        }
        return bnd(s, d) && sol(s, s.x + d * n, s.y) && !cbk(s, d * n, 0, true);
    }
    bool swAng(const S &s) const { return std::fabs(s.ddx) <= 0.2f && s.ddy <= -0.75f; }
    bool cbk(const S &s, int dx, int dy, bool ed) const {
        if (W.cbks.empty())
            return false;
        const int h = ph(s);
        for (auto &z : W.cbks)
            if ((z.k == 0 || (!ed && (z.k == 1 || !s.hot))) &&
                hit(s.x + dx - 4, s.y + dy - h, 8, h, z.r.x, z.r.y, z.r.w, z.r.h))
                return true;
        return false;
    }  // 人挪 (dx,dy) 以后碰不碰得到抓不住的墙；ed 只看隐形墙
    bool climbChk(const S &s, int d, int ya) const {
        return bnd(s, d) && sol(s, s.x + d * 2, s.y + ya) && !cbk(s, d * 2, ya, false);
    }
    bool tired(const S &s) const { return (s.wbT > 0 ? s.stam + 27.5f : s.stam) < 20.f; }
    bool tryPick(S &s) const {
        if (W.glN && !s.hold && cur.gc && glPick(s))
            return true;
        if (!s.th || s.hold || !cur.gc || s.tcT > 0)
            return false;
        int h = ph(s);
        if (!hit(s.x - 4, s.y - h, 8, h, s.tx - 8, s.ty - 16, 16, 22))
            return false;
        s.tvx = s.tvy = 0;
        s.duck = false;
        s.hold = true;
        s.minHold = 0.35f;
        return true;
    }
    bool thSol(const S &s, float x, float y, long long skip = 0) const {
        int l = (int)(x - 4), t = (int)(y - 10);
        return W.tile(l, t, l + 8, t + 10) || dyn(s, x - 4, y - 10, 8, 10, skip);
    }
    void release(S &s, float fx) const {
        if (thSol(s, s.tx, s.ty)) {
            if (fx != 0) {
                bool ok = false;
                int n = sgn(fx), k = 0;
                while (!ok && k++ < 10)
                    if (!thSol(s, s.tx + n * k, s.ty))
                        ok = true;
                if (ok)
                    s.tx += n * k;
            }
            int gd = 0;
            while (thSol(s, s.tx, s.ty) && gd++ < 200)
                s.ty += 1;
        }
        s.tgT = 0.1f;
        s.tcT = 0.1f;
        s.hold = false;
        float fy = fx != 0 ? -0.4f : 0;
        s.tvx = fx * 200.f;
        s.tvy = fy * 200.f;
        if (s.tvx != 0 || s.tvy != 0)
            s.tnog = 0.1f;
    }
    int normalUpd(S &s) const {
        const In &in = cur;
        float lx, ly;
        lift(s, lx, ly);
        if (ly < 0 && s.wasOg && !s.og && s.vy >= 0)
            s.vy = ly;
        if (!s.hold) {
            if (in.gc && !tired(s) && !s.duck) {
                if (tryPick(s))
                    return PICKUP;
                if (s.vy >= 0 && sgn(s.vx) != -s.face) {
                    if (climbChk(s, s.face, 0)) {
                        s.duck = false;
                        return CLIMB;
                    }
                    if (in.my < 1)
                        for (int i = 1; i <= 2; i++)
                            if (!sol(s, s.x, s.y - i) && climbChk(s, s.face, -i)) {
                                moveVx(s, -i);
                                s.duck = false;
                                return CLIMB;
                            }
                }
            }
            if (dashReady(s)) {
                addLift(s);
                return startDash(s);
            }
            if (s.duck) {
                if (s.og && in.my != 1) {
                    if (canUn(s)) {
                        s.duck = false;
                        s.scaleY = 1.2f;
                    } else if (s.vx == 0)
                        for (int n = 4; n > 0; n--) {
                            if (canUnAt(s, s.x + n)) {
                                moveH(s, 50.f * DT, false);
                                break;
                            }
                            if (canUnAt(s, s.x - n)) {
                                moveH(s, -50.f * DT, false);
                                break;
                            }
                        }
                }
            } else if (s.og && in.my == 1 && s.vy >= 0) {
                s.duck = true;
                s.scaleY = 0.6f;
            }
        } else {
            holdUpd(s);
        }
        if (s.duck && s.og)
            s.vx = appr(s.vx, 0, (float)(500.0 * (double)DT));
        else {
            float m = s.og ? (W.core && !s.hot ? 0.3f : 1.f) : 0.65f, mr = s.hold && s.gh < 0 ? 70.f : 90.f;
            if (s.gh >= 0 && !s.og) {
                mr = 108.00001f;
                m *= 0.5f;
            }
            if (W.space)
                mr *= 0.6f;
            if (std::fabs(s.vx) > mr && sgn(s.vx) == s.moveX)
                s.vx = appr(s.vx, mr * s.moveX, (float)(400.0 * (double)m * (double)DT));
            else
                s.vx = appr(s.vx, mr * s.moveX, (float)(1000.0 * (double)m * (double)DT));
        }
        float mf0 = 160.f, mf1 = 240.f;
        if (W.space) {
            mf0 *= 0.6f;
            mf1 *= 0.6f;
        }
        if (s.gh >= 0 && s.fmT <= 0) {
            int gy = in.an ? (in.fy > 0.3f) - (in.fy < -0.3f) : in.my;
            s.maxFall = appr(s.maxFall,
                             gy == 1    ? 120.f
                             : gy == -1 ? (s.wmu ? -32.f : 24.f)
                             : s.wmu    ? 0.f
                                        : 40.f,
                             (float)(300.0 * (double)DT));
        } else if (in.my == 1 && s.vy >= mf0) {
            s.maxFall = appr(s.maxFall, mf1, (float)(300.0 * (double)DT));
            if (const float m6 = mf0 + (mf1 - mf0) * 0.5f; s.vy >= m6)
                s.scaleY = 1.f + 0.5f * std::min(1.f, (s.vy - m6) / (mf1 - m6));
        } else
            s.maxFall = appr(s.maxFall, mf0, (float)(300.0 * (double)DT));
        if (!s.og) {
            float t2 = s.maxFall;
            if (s.gh >= 0)
                s.hcd = in.my == 1;
            if ((s.moveX == s.face || (s.moveX == 0 && in.gc)) && in.my != 1) {
                if (s.vy >= 0 && s.wsT > 0 && !s.hold && bnd(s, s.face) && sol(s, s.x + s.face, s.y) &&
                    !cbk(s, s.face, 0, true) && canUn(s)) {
                    s.duck = false;
                    s.wsDir = s.face;
                }
                if (s.wsDir != 0) {
                    if (cur.gc)
                        s.ctd = s.wsDir;
                    if (s.wsT > 0.6f && cbk(s, s.wsDir, 0, false))
                        s.wsT = 0.6f;
                    t2 = 160.f + (20.f - 160.f) * (s.wsT / 1.2f);
                }  // 按着抓贴墙下滑也算踩着这块（ClimbTrigger）
            }
            float m = (std::fabs(s.vy) < 40.f && (in.jc || s.autoJ)) ? 0.5f : 1.f;
            if (s.gh >= 0 && s.fmT <= 0)
                m *= 0.5f;
            if (W.space)
                m *= 0.6f;
            s.vy = appr(s.vy, t2, (float)(900.0 * (double)m * (double)DT));
        }
        if (s.varT > 0) {
            if (s.autoJ || in.jc)
                s.vy = std::min(s.vy, s.varS);
            else
                s.varT = 0;
        }
        if (jumpP(s)) {
            if (s.grace > 0)
                jump(s);
            else if (canUn(s)) {
                if (wjc(s, 1)) {
                    if (s.face == 1 && in.gc && s.stam > 0 && !s.hold && !cbk(s, 3, 0, false))
                        climbJump(s);
                    else if (s.datk > 0 && swAng(s))
                        superWall(s, -1);
                    else
                        wallJump(s, -1);
                } else if (wjc(s, -1)) {
                    if (s.face == -1 && in.gc && s.stam > 0 && !s.hold && !cbk(s, -3, 0, false))
                        climbJump(s);
                    else if (s.datk > 0 && swAng(s))
                        superWall(s, 1);
                    else
                        wallJump(s, 1);
                } else if (wat(s, 2))
                    jump(s);
            }
        }
        return NORMAL;
    }
    bool ptSol(const S &s, float px, float py) const {
        int l = (int)std::floor(px), t = (int)std::floor(py);
        return W.tile(l, t, l + 1, t + 1) || dyn(s, (float)l, (float)t, 1, 1);
    }  // 原来漏了轨道块、Kevin 块、可撞碎的块
    bool slip(const S &s, float ay) const {
        float px = s.face == 1 ? s.x + 4 : s.x - 4 - 1, py = s.y - ph(s) + 4 + ay;
        return !ptSol(s, px, py) && !ptSol(s, px, py - 4 + ay);
    }
    // 爬上边沿时记住那块会动的实心（ClimbHop 的 climbHopSolid）：强制移动的 0.2 秒里它动多少人就跟多少
    bool chPos(const S &s, int c, int &X, int &Y) const {
        if (c >= 1 && c <= 7 && c <= (int)W.zips.size()) {
            X = s.z[c - 1].x;
            Y = s.z[c - 1].y;
            return true;
        }
        if (c >= 11 && c <= 14 && c - 10 <= (int)W.kev.size()) {
            X = s.k[c - 11].x;
            Y = s.k[c - 11].y;
            return true;
        }
        if (c >= 60) {
            auto &b = s.F(c - 60);
            if (b.ph == 9)
                return false;
            X = b.x;
            Y = b.y;
            return true;
        }
        if (c >= 30 && c < 40) {
            auto &b = s.mb[c - 30];
            if (b.ph == 4)
                return false;
            X = b.x;
            Y = b.y;
            return true;
        }
        if (c >= 40) {
            auto &b = s.bb[c - 40];
            if (b.st == 4)
                return false;
            X = b.x;
            Y = b.y;
            return true;
        }
        if (c >= 20 && c - 20 < (int)W.sbs.size()) {
            X = (int)s.sb[c - 20].x;
            Y = (int)s.sb[c - 20].y;
            return true;
        }
        return false;
    }
    int chFind(const S &s) const {
        int h = ph(s);
        float x = s.x + s.face - 4, y = s.y - h;
        for (size_t i = 0; i < W.zips.size() && i < 7; i++)
            if (hit(x, y, 8, h, s.z[i].x, s.z[i].y, W.zips[i].r.w, W.zips[i].r.h))
                return 1 + (int)i;
        for (size_t i = 0; i < W.kev.size() && i < 4; i++)
            if (hit(x, y, 8, h, s.k[i].x, s.k[i].y, W.kev[i].r.w, W.kev[i].r.h))
                return 11 + (int)i;
        for (size_t i = 0; i < W.sbs.size(); i++)
            if (hit(x, y, 8, h, s.sb[i].x, s.sb[i].y, W.sbs[i].r.w, W.sbs[i].r.h))
                return 20 + (int)i;
        for (size_t i = 0; i < W.flb.size(); i++)
            if (s.F(i).ph != 9 && hit(x, y, 8, h, s.F(i).x, s.F(i).y, W.flb[i].r.w, W.flb[i].r.h))
                return 60 + (int)i;
        for (size_t i = 0; i < W.mbs.size(); i++)
            if (s.mb[i].ph != 4 && hit(x, y, 8, h, s.mb[i].x, s.mb[i].y, W.mbs[i].r.w, W.mbs[i].r.h))
                return 30 + (int)i;
        for (size_t i = 0; i < W.bbs.size(); i++)
            if (s.bb[i].st != 4 && hit(x, y, 8, h, s.bb[i].x, s.bb[i].y, W.bbs[i].r.w, W.bbs[i].r.h))
                return 40 + (int)i;
        return 0;
    }
    void climbHop(S &s) const {
        s.chs = 0;
        if (sol(s, s.x + s.face, s.y)) {
            s.hopW = s.face;
            s.hopS = s.face * 100.f;
            if (!W.zips.empty() || !W.kev.empty() || W.hasSwap || !W.mbs.empty() || !W.bbs.empty() || !W.flb.empty()) {
                int c = chFind(s), X = 0, Y = 0;
                if (c && chPos(s, c, X, Y)) {
                    s.chs = c;
                    s.chx = X;
                    s.chy = Y;
                }
            }
        } else {
            s.hopW = 0;
            s.vx = s.face * 100.f;
        }
        s.vy = std::min(s.vy, -120.f);
        s.fmx = 0;
        s.fmT = 0.2f;
        s.nwT = 0.3f;
        if (W.fgN) {
            s.fgh = 0;
            if (s.hopW) {
                int h = ph(s), i = fgHit(s, s.x + s.face - 4, s.y - h, 8, h, false);
                if (i >= 0) {
                    int ox, oy;
                    fgOff(s, i, ox, oy);
                    s.fgh = (int8_t)(i + 1);
                    s.fghx = (int16_t)ox;
                    s.fghy = (int16_t)oy;
                }
            }
        }
    }
    bool wbChk(const S &s) const {
        int h = ph(s);
        for (auto &w : W.wb)
            if (w.face == s.face && hit(s.x - 4, s.y - h, 8, h, w.x, w.y, 2, w.h))
                return true;
        return false;
    }
    int climbUpd(S &s) const {
        const In &in = cur;
        s.cnm -= DT;
        if (s.og)
            s.stam = 110;
        if (jumpP(s) && (!s.duck || canUn(s))) {
            if (s.moveX == -s.face)
                wallJump(s, -s.face);
            else
                climbJump(s);
            return NORMAL;
        }
        if (dashReady(s)) {
            addLift(s);
            return startDash(s);
        }
        if (!in.gc) {
            addLift(s);
            return NORMAL;
        }
        if (!sol(s, s.x + s.face, s.y)) {
            if (s.vy < 0) {
                if (s.wbg)
                    addLift(s);
                else
                    climbHop(s);
            }
            return NORMAL;
        }
        const bool cb9 = cbk(s, s.face, 0, false);
        if (s.cnm <= 0 && s.hot && !cb9 && wbChk(s)) {
            s.wbg = true;
            s.vy = appr(s.vy, -160.f, 600.f * DT);
            setLift(s, 0, std::max(s.vy, -80.f));
            s.lastClimb = -1;
            s.stam -= 0;
            return CLIMB;
        }
        s.wbg = false;
        float n = 0;
        bool f = false;
        if (s.cnm <= 0) {
            if (cb9)
                f = true;
            else if (in.my == -1) {
                n = -45;
                if (sol(s, s.x, s.y - 1) ||
                    ((ledge(s, s.x + s.face * 8, s.y, false) || sol(s, s.x, s.y - 6)) && slip(s, -1))) {
                    if (s.vy < 0)
                        s.vy = 0;
                    n = 0;
                    f = true;
                } else if (slip(s, 0)) {
                    climbHop(s);
                    return NORMAL;
                }
            } else if (in.my == 1) {
                n = 80;
                if (s.og) {
                    if (s.vy > 0)
                        s.vy = 0;
                    n = 0;
                }
            } else
                f = true;
        } else
            f = true;
        s.lastClimb = sgn(n);
        if (f && slip(s, 0))
            n = 30;
        s.vy = appr(s.vy, n, 900.f * DT);
        if (in.my != 1 && s.vy > 0 && !sol(s, s.x + s.face, s.y + 1))
            s.vy = 0;
        if (s.cnm <= 0) {
            if (s.lastClimb == -1)
                s.stam -= 45.454544f * DT;
            else if (s.lastClimb == 0)
                s.stam -= 10.f * DT;
        }
        if (s.stam <= 0) {
            addLift(s);
            return NORMAL;
        }
        return CLIMB;
    }
    int dashUpd(S &s) const {
        const In &in = cur;
        if (!s.hold && (s.ddx != 0 || s.ddy != 0) && in.gc && !tired(s) && canUn(s))
            if (tryPick(s))
                return PICKUP;
        if (std::fabs(s.ddy) < 0.1f) {
            for (const R &r : jl(s))
                if (hit(s.x - 4, s.y - ph(s), 8, ph(s), r.x, r.y, r.w, r.h) && s.y - r.y <= 6 &&
                    !ledge(s, s.x, (int)r.y, true))
                    moveVx(s, (int)(r.y - s.y));
            if (canUn(s) && jumpP(s) && s.grace > 0) {
                superJump(s);
                return NORMAL;
            }
        }
        if (swAng(s)) {
            if (jumpP(s) && canUn(s)) {
                if (wjc(s, 1)) {
                    superWall(s, -1);
                    return NORMAL;
                }
                if (wjc(s, -1)) {
                    superWall(s, 1);
                    return NORMAL;
                }
            }
        } else if (jumpP(s) && canUn(s)) {
            if (wjc(s, 1)) {
                if (s.face == 1 && in.gc && s.stam > 0 && !s.hold && !cbk(s, 3, 0, false))
                    climbJump(s);
                else
                    wallJump(s, -1);
                return NORMAL;
            }
            if (wjc(s, -1)) {
                if (s.face == -1 && in.gc && s.stam > 0 && !s.hold && !cbk(s, -3, 0, false))
                    climbJump(s);
                else
                    wallJump(s, 1);
                return NORMAL;
            }
        }
        return DASH;
    }
    static float angAppr(float v, float t, float m) {
        float n = t - v;
        const float PI = 3.14159274f;
        for (; n > PI; n -= PI * 2.f) {
        }
        for (; n <= -PI; n += PI * 2.f) {
        }
        if (std::fabs(n) < m)
            return t;
        return v + std::max(-m, std::min(n, m));
    }
    int starUpd(S &s) const {
        const In &in = cur;
        s.sfN = std::min(s.sfN + 1, 200);
        if (s.sfN <= SFN) {
            float l = std::sqrt(s.vx * s.vx + s.vy * s.vy), m = 1000.f * DT;
            if (l < m)
                s.vx = s.vy = 0;
            else {
                float k = 1.f / l;
                s.vx += -s.vx * k * m;
                s.vy += -s.vy * k * m;
            }
            if (s.sfN >= 20 && (s.vx != 0 || s.vy != 0))
                s.sfN = 19;
            return STAR;
        }
        float vx = in.fx, vy = in.fy;
        bool fl = vx == 0 && vy == 0;
        if (fl) {
            vx = s.sfdx;
            vy = s.sfdy;
        }
        float l = std::sqrt(s.vx * s.vx + s.vy * s.vy), dx, dy;
        if (l == 0) {
            dx = vx;
            dy = vy;
        } else {
            float k = 1.f / l;
            dx = s.vx * k;
            dy = s.vy * k;
            float len = std::sqrt(dx * dx + dy * dy),
                  a = angAppr((float)std::atan2((double)dy, (double)dx), (float)std::atan2((double)vy, (double)vx),
                              5.5850534f * DT);
            dx = (float)std::cos((double)a) * len;
            dy = (float)std::sin((double)a) * len;
        }
        s.sfdx = dx;
        s.sfdy = dy;
        float tg;
        if (fl) {
            s.sfL = 0;
            tg = 91.f;
        } else if ((dx != 0 || dy != 0) && dx * vx + dy * vy >= 0.45f) {
            s.sfL = appr(s.sfL, 1.f, DT / 1.f);
            tg = 140.f + (190.f - 140.f) * s.sfL;
        } else {
            s.sfL = 0;
            tg = 140.f;
        }
        l = appr(l, tg, 1000.f * DT);
        s.vx = dx * l;
        s.vy = dy * l;
        if (jumpP(s)) {
            if (sol(s, s.x, s.y + 3) || (s.vy >= 0 && jtOut(s, s.x, s.y - 2, 8, 3))) {
                jump(s);
                return NORMAL;
            }
            if (wjc(s, -1)) {
                wallJump(s, 1);
                return NORMAL;
            }
            if (wjc(s, 1)) {
                wallJump(s, -1);
                return NORMAL;
            }
        }
        if (in.gc) {
            if (in.mx != -1 && climbChk(s, 1, 0)) {
                s.face = 1;
                return CLIMB;
            }
            if (in.mx != 1 && climbChk(s, -1, 0)) {
                s.face = -1;
                return CLIMB;
            }
        }
        if (dashReady(s))
            return startDash(s);
        s.sfT -= DT;
        if (s.sfT <= 0) {
            if (in.my == -1)
                s.vy = -100.f;
            if (in.my < 1) {
                s.varS = s.vy;
                s.autoJ = true;
                s.autoT = 0;
                s.varT = 0.2f;
            }
            if (s.vy > 0)
                s.vy = 0;
            if (std::fabs(s.vx) > 140.f)
                s.vx = 140.f * sgn(s.vx);
            return NORMAL;
        }
        return STAR;
    }
    int launchUpd(S &s) const {
        if (s.laOn) {
            float ex = (float)((double)s.x + (double)s.rx), to = appr(ex, s.lax, 60.f * DT);
            moveH(s, (float)((double)to - (double)s.x - (double)s.rx), false);
        }
        if (dashReady(s))
            return startDash(s);
        if (cur.gc && !tired(s) && !s.duck) {
            if (tryPick(s))
                return PICKUP;
            if (s.th && s.hold && s.gh < 0 && s.tcT <= 0 &&
                hit(s.x - 4, s.y - ph(s), 8, ph(s), s.tx - 8, s.ty - 16, 16, 22)) {
                s.minHold = 0.35f;
                return PICKUP;
            }
        } /* 抱着西奥被炸飞：游戏不查手里有没有，会再抓一遍 */
        s.vy = appr(s.vy, 160.f, (s.vy < 0 ? 450.f : 225.f) * DT);
        s.vx = appr(s.vx, 0, 200.f * DT);
        return std::sqrt(s.vx * s.vx + s.vy * s.vy) < 220.f ? NORMAL : LAUNCH;
    }
    // 带壳的羽毛：不在冲刺里碰到就弹开（Player.PointBounce）
    void bounceUp(S &s, float fromY) const {
        int d = (int)(fromY - (float)s.y);
        bool dk = s.duck;
        s.duck = false;
        if (d)
            moveVx(s, d);
        refillAllNC(s);
        setState(s, NORMAL);
        s.grace = 0;
        s.varT = 0.2f;
        s.autoJ = true;
        s.autoT = 0.1f;
        s.datk = 0;
        s.wsT = 1.2f;
        s.wbT = 0;
        s.vy = s.varS = -140;
        s.duck = dk;
        s.scaleY = 1.4f;
    }
    // 河豚（Puffer）：全程自己算；pfOrd 的位：1 在人物之后更新
    void pfBoom(S &s, float bx, float by, bool upd) const {
        float cx = s.x,
              cy = upd      ? (s.duck ? s.y - 3 : s.y - 5.5f)
                   : s.duck ? s.y - 4
                            : s.y - 6.5f,
              hw = 4,
              hh = upd      ? (s.duck ? 3 : 5.5f)
                   : s.duck ? 2
                            : 4.5f;
        float nx = std::max(cx - hw, std::min(bx, cx + hw)), ny = std::max(cy - hh, std::min(by, cy + hh));
        if ((nx - bx) * (nx - bx) + (ny - by) * (ny - by) >= 1600.f || pfBlk(bx, by, cx, cy))
            return;
        frz(s, 6);
        float dx = cx - bx, dy = cy - by;
        s.vx = dx != 0 ? 280.f * sgn(dx) : 0;
        s.vy = dx != 0 ? 0 : 280.f * (dy > 0 ? 1 : -1);
        if (s.vy <= 50.f) {
            s.vy = std::min(-150.f, s.vy);
            s.autoJ = true;
        }
        if (s.vx != 0) {
            if (cur.mx == sgn(s.vx)) {
                s.elT = 0;
                s.vx *= 1.2f;
            } else {
                s.elT = 0.01f;
                s.elS = s.vx * 1.2f;
            }
        }
        s.dashes = std::max<int>(s.dashes, W.maxDash);
        s.stam = 110;
        s.dcd = 0.2f;
        setState(s, LAUNCH);
    }
    bool pfBlk(float bx, float by, float cx, float cy) const {
        for (int k = 1; k < 10; k++) {
            int x = (int)std::floor(bx + (cx - bx) * k / 10), y = (int)std::floor(by + (cy - by) * k / 10);
            if (W.tile(x, y, x + 1, y + 1))
                return true;
        }
        return false;
    }
    bool pfSol(const S &s, float x, float y) const {
        int l = (int)(x - 6), t = (int)(y - 5); /* 位置带小数：碰地形时游戏是截掉小数，负坐标和往下取整差一行 */
        return W.tile(l, t, l + 12, t + 10) || dyn(s, x - 6, y - 5, 12, 10);
    }
    void pfMx(const S &s, World::PR &b, float m, bool c) const {
        b.mx += m;
        int n = rnd(b.mx);
        b.mx -= n;
        int d = n > 0 ? 1 : -1;
        while (n) {
            if (pfSol(s, b.x + d, b.y)) {
                b.mx = 0;
                if (c)
                    b.hx *= -0.5f;
                return;
            }
            b.x += d;
            n -= d;
        }
    }
    void pfMy(const S &s, World::PR &b, float m, bool c) const {
        b.my += m;
        int n = rnd(b.my);
        b.my -= n;
        int d = n > 0 ? 1 : -1;
        while (n) {
            if (pfSol(s, b.x, b.y + d)) {
                b.my = 0;
                if (c) {
                    if (d > 0)
                        for (int i = -1; i <= 1; i += 2)
                            for (int j = 1; j <= 2; j++)
                                if (!pfSol(s, b.x + j * i, b.y) && !pfSol(s, b.x + j * i, b.y + 1)) {
                                    b.x += j * i;
                                    return;
                                }
                    b.hy *= -0.2f;
                }
                return;
            }
            b.y += d;
            n -= d;
        }
    }
    void pfGone(S &s, World::PR &b) const {
        for (size_t i = 0; i < W.sw.size(); i++)
            if (!(s.swOn >> i & 1)) {
                float x = W.sw[i].first, y = W.sw[i].second, dx = b.x - std::max(x - 8, std::min(b.x, x + 8)),
                      dy = b.y - std::max(y - 8, std::min(b.y, y + 8));
                if (dx * dx + dy * dy < 1600.f)
                    swOn(s, i);
            }
        b.ph = 2;
        b.gT = 2.5f;
    }  // 炸开：40 像素以内的触碰开关一起点亮
    void pfHit(S &s, float hx, float ht, float hw, float hh) const {
        for (int i = 0; i < W.pfN; i++) {
            auto &b = s.pf[i];
            if (b.ph == 2 || b.eT > 0 || !hit(hx, ht, hw, hh, b.x - 7, b.y - 7, 14, 12))
                continue;
            if (b.cT <= 0) {
                if (ht + hh > b.ly + 3) {
                    pfBoom(s, b.x, b.y, false);
                    pfGone(s, b);
                } else {
                    bounceUp(s, b.y - 5);
                    b.hx = 0;
                    b.hy = 200.f;
                    b.ph = 1;
                    pfMx(s, b, (float)((double)b.ax - (double)b.x - (double)b.mx), false);
                    b.c = 0;
                    b.ax = b.x;
                    b.ay = b.y;
                }
            }
            b.cT = 0.1f;
        }
    }
    void pfUpd(S &s, int ord) const {
        for (int i = 0; i < W.pfN; i++) {
            if ((W.pfOrd >> i & 1) != ord)
                continue;
            auto &b = s.pf[i];
            if (b.ph == 0) {
                b.c += 3.1415927f * DT;
            }
            if (b.cT > 0)
                b.cT -= DT;
            if (b.ph != 2 && b.eT > 0)
                b.eT -= DT;
            if (b.ph == 2) {
                b.gT -= DT;
                if (b.gT <= 0) {
                    b.ph = 0;
                    b.x = b.ax = b.sx;
                    b.y = b.ay = b.ly = b.sy;
                    b.eT = 0.5f;
                    b.hx = b.hy = 0;
                    b.c = 0;
                }
                continue;
            }
            if (b.ph == 0) {
                pfMx(s, b, (float)((double)(b.ax + std::sin(b.c) * 3.f) - (double)b.x - (double)b.mx), false);
                pfMy(s, b, (float)((double)(b.ay + std::sin(b.c / 2) * 2.f) - (double)b.y - (double)b.my), false);
            } else {
                b.ly = b.y;
                pfMx(s, b, b.hx * DT, true);
                pfMy(s, b, b.hy * DT, true);
                b.ax = b.x;
                b.ay = b.y;
                b.hx = appr(b.hx, 0.f, 150.f * DT);
                float l = std::sqrt(b.hx * b.hx + b.hy * b.hy), m = 320.f * DT;
                if (l <= m)
                    b.hx = b.hy = 0;
                else {
                    b.hx -= b.hx / l * m;
                    b.hy -= b.hy / l * m;
                }
            }
            {
                float cx = s.x, cy = s.duck ? s.y - 3 : s.y - 5.5f, h2 = s.duck ? 3 : 5.5f,
                      nx = std::max(cx - 4, std::min(b.x, cx + 4)), ny = std::max(cy - h2, std::min(b.y, cy + h2));
                if (b.eT <= 0 && (nx - b.x) * (nx - b.x) + (ny - b.y) * (ny - b.y) < 1024.f && cy >= b.y + 1 &&
                    !pfBlk(b.x, b.y, cx, cy)) {
                    pfBoom(s, b.x, b.y, true);
                    pfGone(s, b);
                    continue;
                }
            }
            for (auto &p : W.springs) {
                bool h = p.o == 0   ? hit(b.x - 6, b.y - 5, 12, 10, p.x - 8, p.y - 10, 16, 10)
                         : p.o == 1 ? hit(b.x - 6, b.y - 5, 12, 10, p.x, p.y - 8, 12, 16)
                                    : hit(b.x - 6, b.y - 5, 12, 10, p.x - 12, p.y - 8, 12, 16);
                if (!h)
                    continue;
                if (p.o == 0) {
                    if (b.hy >= 0) {
                        b.hx = 0;
                        b.hy = -224.f;
                        b.ph = 1;
                        pfMx(s, b, std::max(-4.f, std::min(4.f, p.x - (b.x + b.mx))), false);
                    }
                } else if (p.o == 1 ? b.hx <= 60.f : b.hx >= -60.f) {
                    b.hx = p.o == 1 ? 280.f : -280.f;
                    b.hy = 0;
                    b.ph = 1;
                    pfMy(s, b, std::max(-4.f, std::min(4.f, p.y - (b.y + b.my))), false);
                }
            }
            if (b.ph == 1 && b.hx == 0 && b.hy == 0) {
                b.mx = b.my = 0;
                b.ph = 0;
                b.c = 0;
                b.ax = b.x;
                b.ay = b.ly = b.y;
            }
        }
    }
    void pointBounce(S &s, float bx, float by) const {
        if (s.st == DASH)
            setState(s, NORMAL);
        refillAll(s);
        float dx = s.x - bx,
              dy = (s.st == STAR ? s.y - 6
                    : s.duck     ? s.y - 4
                                 : s.y - 6.5f) -
                   by,
              l = std::sqrt(dx * dx + dy * dy);
        if (l > 0) {
            dx /= l;
            dy /= l;
        }
        if (dy > -0.2f && dy <= 0.4f)
            dy = -0.2f;
        s.vx = dx * 220.f * 1.5f;
        s.vy = dy * 220.f;
        if (std::fabs(s.vx) < 100.f)
            s.vx = s.vx == 0 ? -s.face * 100.f : sgn(s.vx) * 100.f;
    }
    void explode(S &s, float bx, float by, bool snap = false) const {
        frz(s, 6);
        float cx = s.x,
              cy = snap     ? s.y - ph(s) / 2.f
                   : s.duck ? s.y - 4
                            : s.y - 6.5f,
              dx = cx - bx, dy = cy - by, l = std::sqrt(dx * dx + dy * dy);
        if (l == 0) {
            dx = 0;
            dy = -1;
        } else {
            float k = 1.f / l;
            dx *= k;
            dy *= k;
        }
        if (snap && dy <= -0.7f) {
            dx = 0;
            dy = -1;
        } else if (dy <= 0.65f && dy >= -0.55f) {
            dy = 0;
            dx = sgn(dx);
        }
        s.vx = 280.f * dx;
        s.vy = 280.f * dy;
        if (s.vy <= 50.f) {
            s.vy = std::min(-150.f, s.vy);
            s.autoJ = true;
        }
        if (s.vx != 0) {
            if (cur.mx == sgn(s.vx)) {
                s.elT = 0;
                s.vx *= 1.2f;
            } else {
                s.elT = 0.01f;
                s.elS = s.vx * 1.2f;
            }
        }
        if (!nrf(s))
            s.dashes = std::max<int>(s.dashes, W.maxDash);
        s.stam = 110;
        s.dcd = 0.2f;
        setState(s, LAUNCH);
    }
    // Player.CallDashEvents：泡泡里冲出来的不算普通冲刺（不推交换块），泡泡跟着人走；普通冲刺会让正跟着的泡泡松手
    void boostEv(S &s) const {
        if (s.bi >= 0) {
            s.bop = s.bi;
            s.bi = -1;
            s.bopx = false;
            return;
        }
        if (s.bop >= 0)
            s.bopx = true;
        swapDash(s);
    }
    void swapDash(S &s) const {
        for (size_t i = 0; i < W.sbs.size(); i++) {
            auto &b = s.sb[i];
            float mf = W.sbs[i].maxF;
            b.on = b.lerp < 1;
            b.t = 1;
            b.ret = 0.8f;
            b.v = b.lerp >= 0.2f ? mf : mf * 0.333f + (mf - mf * 0.333f) * (b.lerp / 0.2f);
        }
    }
    void corout(S &s) const {
        if (s.st == DASH) {
            if (s.coph == 1) {
                s.coph = 2;
                return;
            }
            if (s.cow > 0) {
                s.cow -= DT;
                return;
            }
            if (s.coph == 2) {
                float ax = s.aimx, ay = s.aimy, vx = ax * 240.f, vy = ay * 240.f;
                if (sgn(s.bdx) == sgn(vx) && std::fabs(s.bdx) > std::fabs(vx))
                    vx = s.bdx;
                s.vx = vx;
                s.vy = vy;
                if (wat(s, 0)) {
                    s.vx *= 0.75f;
                    s.vy *= 0.75f;
                }
                s.ddx = ax;
                s.ddy = ay;
                s.gby = ay;
                if (ax != 0)
                    s.face = sgn(ax);
                boostEv(s);
                if (s.og && s.ddx != 0 && s.ddy > 0 && s.vy > 0 &&
                    ((W.dreams.empty() && !W.tsDr) || !dreamAt(s, s.x, s.y + 1))) {
                    s.ddx = sgn(s.ddx);
                    s.ddy = 0;
                    s.vy = 0;
                    s.vx *= 1.2f;
                    s.duck = true;
                }
                s.swapCx = s.swapCy = 1;
                if (s.ddx != 0 && cur.gc)
                    for (size_t i = 0; i < W.sbs.size(); i++)
                        if (hit(s.x + sgn(s.ddx) - 4, s.y - ph(s), 8, ph(s), s.sb[i].x, s.sb[i].y, W.sbs[i].r.w,
                                W.sbs[i].r.h)) {
                            if (W.sbs[i].dx == sgn(s.ddx)) {
                                setState(s, CLIMB);
                                s.vx = s.vy = 0;
                                return;
                            }
                            break;
                        }  // 贴着同方向的换位块按着抓冲：直接抓住它
                for (size_t i = 0; i < W.sbs.size(); i++)
                    if (s.sb[i].on &&
                        hit(s.x - 4, s.y + 1 - ph(s), 8, ph(s), s.sb[i].x, s.sb[i].y, W.sbs[i].r.w, W.sbs[i].r.h)) {
                        if (s.ddx != 0 && W.sbs[i].dx == sgn(s.ddx))
                            s.vx = s.swapCx = 0;
                        if (s.ddy != 0 && W.sbs[i].dy == sgn(s.ddy))
                            s.vy = s.swapCy = 0;
                    }
                s.cow = 0.15f;
                s.coph = 3;
                return;
            }
            if (s.coph == 3) {
                s.autoJ = true;
                s.autoT = 0;
                if (s.ddy <= 0) {
                    s.vx = s.ddx * 160.f * s.swapCx;
                    s.vy = s.ddy * 160.f * s.swapCy;
                }
                if (s.vy < 0)
                    s.vy *= 0.75f;
                setState(s, NORMAL);
            }
        } else if (s.st == RDASH) {
            if (s.coph == 1) {
                s.coph = 2;
                return;
            }
            if (s.coph == 2) {
                s.vx = s.aimx * 240.f;
                s.vy = s.aimy * 240.f;
                s.ddx = s.aimx;
                s.ddy = s.aimy;
                s.gby = s.aimy;
                if (s.ddx != 0)
                    s.face = sgn(s.ddx);
                boostEv(s);
                s.coph = 3;
            }
        } else if (s.st == PICKUP) {
            if (s.pk < 100) {  // 0.16 秒的补间：第 1 帧只建好，第 2 帧起每帧走 DT（慢动作里帧数更多），走完再空一帧
                if (++s.pk == 1) {
                    s.pkT = 0.16f;
                    return;
                }
                pkTw(s);
                return;
            }
            if (s.pk == 100) {
                s.pk = 101;
                return;
            }
            s.cox = 0;
            s.coy = -12;
            s.vx = s.osx;
            s.vy = std::min(s.osy, 0.f);
            s.varT = s.ovar;
            setState(s, NORMAL);
            if (s.gh >= 0)
                glBoost(s);
        }
    }
    // 抓起来那 0.16 秒的补间。它挂在人身上，抓到一半被怪弹开也照样走完
    RARE9 void pkTw(S &s) const {
        s.pkT -= DT;
        float t = 1 - std::max(0.f, s.pkT) / 0.16f, e = t <= .5f ? 4 * t * t * t : 1 - 4 * (1 - t) * (1 - t) * (1 - t),
              u = 1 - e, qx = s.cbx + sgn(s.cbx) * 2, qy = -14;
        s.cox = u * u * s.cbx + 2 * u * e * qx;
        s.coy = u * u * s.cby + 2 * u * e * qy + e * e * -12.f;
        if (s.pkT <= 0)
            s.pk = 100;
    }
    void die(S &s) const { s.dead = true; }
    // ---- 圆刺和镜头的真时刻表（W.spx.n > 0 才用）
    static float nf(float v) {
#if defined(__GNUC__) && defined(__SSE__)
        asm("" : "+x"(v));  // 挡住乘加合并，和游戏逐位一致
#endif
        return v;
    }
    static float clp(float v, float a, float b) {
        v = v > b ? b : v;
        return v < a ? a : v;
    }
    static float lrp(float a, float b, float t) { return (float)((double)a + ((double)b - (double)a) * (double)t); }
    int spT(int t) const { return std::min<int>(std::max(t + W.spx.pad, 0), W.spx.nt - 1); }
    int spK(const S &s) const { return W.spx.nk > 1 ? s.bsP - s.t0 : 0; }  // 慢动作比人类那一遍早几帧开始
    bool spOn(const S &s, int i, int t) const {
        int q = W.spx.n ? W.spx.ix[i] : -1;
        return q >= 0 ? s.sqc[q >> 6] >> (q & 63) & 1 : W.spOff.empty() || t > W.spOff[i];
    }
    int spWho(const S &s, float x, float y, float w, float h, int t) const {
        for (size_t i = 0; i < W.spin.size(); i++)
            if (spOn(s, (int)i, t) && World::spinHit(W.spin[i].first, W.spin[i].second, x, y, w, h))
                return (int)i;
        return -1;
    }
    bool SPH9(const S &s, float x, float y, float w, float h, int t TD9) const {
        if (noR(Far::SPN, x, y, w, h))
            return false;
        if (!W.spx.n)
            return !(W.spx.mute && t < 1 << 28) && W.spinAny(x, y, w, h, t);
        int a = ((int)std::floor(x)) >> 4, b = ((int)std::ceil(x + w)) >> 4, c = ((int)std::floor(y)) >> 4,
            d = ((int)std::ceil(y + h)) >> 4;
        for (int q = c; q <= d; q++)
            for (int p = a; p <= b; p++) {
                int ii = p - W.bx0, jj = q - W.by0;
                if (ii < 0 || jj < 0 || ii >= W.bw || jj >= W.bh)
                    continue;
                for (int i : W.bk[jj * W.bw + ii])
                    if (World::spinHit(W.spin[i].first, W.spin[i].second, x, y, w, h) && spOn(s, i, t))
                        return true;
            }
        return false;
    }
    void spInit(S &s) const {
        const auto &X = W.spx;
        if (!X.n && !X.on)
            return;
        s.cmx = X.cam[0];
        s.cmy = X.cam[1];
        s.cofx = X.cof[0];
        s.cofy = X.cof[1];
        s.cax = X.anc[0];
        s.cay = X.anc[1];
        s.clpx = X.lrp[0];
        s.clpy = X.lrp[1];
        s.cuy = X.cuy;
        s.cig = X.ig;
        s.ckb = X.kb0;
        s.ctr = X.tr0;
        for (int w = 0; w < SPW; w++) {
            s.sqv[w] = X.v0[w];
            s.sqc[w] = X.c0[w];
        }
        spMark(s);
    }
    // 别处来的进房状态（早几帧由 igt 的负数带着，节拍跟着提前）：刚换完房，镜头正停在目标上，看得见的都已经查过一遍
    void spRoot(S &s) const {
        if (!W.spx.n && !W.spx.on)
            return;
        spInit(s);
        spCam(s, true);
        int t = s.igt;
        uint64_t v[SPW], c[SPW];
        spView(s, v, c);
        for (int w = 0; w < SPW; w++) {
            s.sqv[w] = v[w] & W.spx.al[spT(t)][w];
            s.sqc[w] = s.sqv[w] & c[w];
        }
        spMark(s);
    }
    // 人动完、判撞之前：先过触发器，再挪镜头（Player.Update 末尾、Player.CameraTarget）
    void spCam(S &s, bool snap = false) const {
        const auto &X = W.spx;
        bool st9 = s.st == STAR;
        int h = st9 ? 8 : ph(s);
        float L = s.x - 4, U = st9 ? s.y - 10 : s.y - h, cy = U + h / 2.f;
        for (size_t i = 0; i < X.tr.size(); i++) {
            const auto &q = X.tr[i];
            bool in = hit(L, U, 8, h, q.x, q.y, q.w, q.h), was = s.ctr >> i & 1;
            if (in) {
                if (!was) {
                    s.ctr |= 1u << i;
                    if (q.k == 1) {
                        s.cofx = q.tx;
                        s.cofy = q.ty;
                    }
                }
                if (q.k == 1)
                    continue;
                auto ps = [&](int m) {
                    auto cm = [](float v, float a, float b) {
                        return clp((v - a) / (b - a), 0, 1);
                    };
                    float x = s.x, l = q.x, r = q.x + q.w, t = q.y, b = q.y + q.h, mx = q.x + q.w / 2,
                          my = q.y + q.h / 2;
                    switch (m) {
                    case 1:
                        return std::min(cm(x, l, mx), cm(x, r, mx));
                    case 2:
                        return std::min(cm(cy, t, my), cm(cy, b, my));
                    case 3:
                        return cm(cy, t, b);
                    case 4:
                        return cm(cy, b, t);
                    case 5:
                        return cm(x, l, r);
                    case 6:
                        return cm(x, r, l);
                    }
                    return 1.f;
                };
                s.cax = q.tx;
                s.cay = q.ty;
                s.clpx = clp(q.sx * ps(q.mx), 0, 1);
                s.clpy = q.k == 0 ? s.clpx : clp(q.sy * ps(q.my), 0, 1);
                s.cig = q.yo | q.xo << 1;
            } else if (was) {
                s.ctr &= ~(1u << i);
                if (q.k == 1)
                    continue;
                bool any = false;
                for (size_t j = 0; j < X.tr.size(); j++)
                    any |= X.tr[j].k != 1 && (s.ctr >> j & 1);
                if (!any)
                    s.clpx = s.clpy = 0;
            }
        }
        if (s.st == DUM)
            return;
        float vx = nf(s.x - 160.f) + s.cofx, vy = nf(s.y - 90.f) + s.cofy;
        if (st9) {
            vx += nf(0.2f * s.vx);
            vy += nf(0.2f * s.vy);
        } else if (s.st == RDASH) {
            vx += 48 * sgn(s.vx);
            vy += 48 * sgn(s.vy);
        }
        if (s.clpx != 0 || s.clpy != 0) {
            bool ix = s.cig & 1, iy = s.cig >> 1 & 1;
            if (ix && !iy)
                vy = lrp(vy, s.cay, s.clpy);
            else if (!ix && iy)
                vx = lrp(vx, s.cax, s.clpx);
            else {
                vx = lrp(vx, s.cax, s.clpx);
                vy = lrp(vy, s.cay, s.clpy);
            }
        }
        vx = clp(vx, W.bl, W.br - 320);
        vy = clp(vy, W.bt, W.bb - 180);
        if (X.lk) {
            auto p = X.lkp.empty() ? std::pair<float, float>{0, 0}
                                   : X.lkp[std::min<size_t>(spT(s.igt - 1 + s.bsP - s.t0), X.lkp.size() - 1)];
            if (X.lk != 1) {
                vx = std::max(vx, s.cmx);
                if (X.lke)
                    vx = std::min(vx, std::max(W.bl, p.first - X.mxo));
            }
            if (X.lk == 2) {
                vy = std::max(vy, s.cmy);
                if (X.lke)
                    vy = std::min(vy, std::max(W.bt, p.second - X.myo));
            } else if (X.lk == 1) {
                s.cuy = std::min(s.cmy + 180.f, s.cuy);
                vy = std::min(vy, s.cuy);
                if (X.lke)
                    vy = std::max(vy, std::min(W.bb - 180, p.second - X.myo));
            }
        }
        for (size_t i = 0; i < X.kb.size(); i++) {
            auto &q = X.kb[i];
            if ((s.ckb >> i & 1) && U < q.y + 32 && L + 8 > q.x && L < q.x + q.w)
                vy = std::min(vy, q.y - 180.f);
        }
        float K = snap                                   ? 1.f
                  : (W.skS || W.osS) && DT != 0.0166667f ? 1.f - (float)std::pow((double)0.01f, (double)DT)
                  : W.skS || W.osS || W.snS              ? X.K0
                                                         : X.K[spT(s.igt + spK(s))];
        s.cmx += nf(nf(vx - s.cmx) * K);
        s.cmy += nf(nf(vy - s.cmy) * K);
    }
    // 每颗在不在屏幕里（外扩 16 像素）、离人是不是 128 像素以内
    void spView(const S &s, uint64_t *iv, uint64_t *nr) const {
        const auto &X = W.spx;
        int n = X.n;
        for (int w = 0; w < SPW; w++)
            iv[w] = nr[w] = 0;
        float l = s.cmx - 16.f, u = s.cmy - 16.f, r = nf(s.cmx + 320.f) + 16.f, d = nf(s.cmy + 180.f) + 16.f, px = s.x,
              py = s.y;
#ifdef __AVX__
        const __m256 L = _mm256_set1_ps(l), Rr = _mm256_set1_ps(r), U = _mm256_set1_ps(u), D = _mm256_set1_ps(d),
                     P = _mm256_set1_ps(px), Q = _mm256_set1_ps(py), N = _mm256_set1_ps(128.f),
                     A = _mm256_castsi256_ps(_mm256_set1_epi32(0x7fffffff));
        for (int i = 0; i < n; i += 8) {
            __m256 a = _mm256_loadu_ps(X.x + i), b = _mm256_loadu_ps(X.y + i);
            iv[i >> 6] |= (uint64_t)(unsigned)_mm256_movemask_ps(_mm256_and_ps(
                              _mm256_and_ps(_mm256_cmp_ps(a, L, _CMP_GT_OQ), _mm256_cmp_ps(a, Rr, _CMP_LT_OQ)),
                              _mm256_and_ps(_mm256_cmp_ps(b, U, _CMP_GT_OQ), _mm256_cmp_ps(b, D, _CMP_LT_OQ))))
                          << (i & 63);
            nr[i >> 6] |= (uint64_t)(unsigned)_mm256_movemask_ps(
                              _mm256_and_ps(_mm256_cmp_ps(_mm256_and_ps(_mm256_sub_ps(P, a), A), N, _CMP_LT_OQ),
                                            _mm256_cmp_ps(_mm256_and_ps(_mm256_sub_ps(Q, b), A), N, _CMP_LT_OQ)))
                          << (i & 63);
        }
#else
        for (int i = 0; i < n; i++) {
            iv[i >> 6] |= (uint64_t)(X.x[i] > l && X.y[i] > u && X.x[i] < r && X.y[i] < d) << (i & 63);
            nr[i >> 6] |= (uint64_t)(std::fabs(px - X.x[i]) < 128.f && std::fabs(py - X.y[i]) < 128.f) << (i & 63);
        }
#endif
    }
    RARE9 void spClk(const S &s, uint64_t *a, uint64_t *b) const {
        const auto &X = W.spx;
        for (int w = 0; w < SPW; w++)
            a[w] = b[w] = 0;
        for (int i = 0; i < X.n; i++) {
            const double p = (double)s.sk9.ta - (double)X.of[i], q = p - (double)DT;
            const uint64_t u = 1ull << (i & 63);
            if (std::floor(q / (double)0.05f) < std::floor(p / (double)0.05f))
                a[i >> 6] |= u;
            if (std::floor(q / (double)0.25f) < std::floor(p / (double)0.25f))
                b[i >> 6] |= u;
        }
    }
    // 圆刺自己那一帧（排在人物之后；穿果冻块时人物深度最前，反过来）
    void spUpd(S &s) const {
        const auto &X = W.spx;
        int t = spT(s.igt);
        uint64_t iv[SPW], nr[SPW];
        spView(s, iv, nr);
        int u = X.nk > 1 ? std::max(0, std::min(X.nk - 1, spK(s) + 4)) * X.nt + t : t;
        uint64_t a9[SPW], b9[SPW];
        const bool ck9 = W.skS && s.sk9.ta != X.tc[t];
        if (ck9)
            spClk(s, a9, b9);  // 慢动作和人类那一遍不一样了：时钟错开，每颗现算
        for (int w = 0; w < SPW; w++) {
            uint64_t V = s.sqv[w], C = s.sqc[w], a = ck9 ? a9[w] : X.m5[u][w], b = ck9 ? b9[w] : X.m25[u][w];
            s.sqv[w] = ((~V & iv[w]) | (V & ~(b & ~iv[w]))) & X.al[t][w];
            s.sqc[w] = V & ((a & nr[w]) | (~a & C)) & X.al[t][w];
        }  // 看不见：这帧不能碰，进了屏幕下一帧起才查；看得见：0.25 秒一查出没出屏幕，0.05 秒一查离得近不近
        for (size_t i = 0; i < X.kb.size(); i++) {
            auto &q = X.kb[i];
            int h = s.st == STAR ? 8 : ph(s);
            float tp = s.st == STAR ? s.y - 10 : s.y - h;
            if (!(s.ckb >> i & 1)) {
                if (tp + h < q.y - 32)
                    s.ckb |= 1 << i;
            } else if (tp > q.y + 64)
                s.ckb &= ~(1 << i);
        }
        spMark(s);
    }
    // 去重摘要：只算眼下要紧的几颗里没生效的；后面还有没进屏幕的，镜头按 2 像素分格也算。sqf：身边（往前看 5 帧）有几颗没生效
    void spMark(S &s) const {
        const auto &X = W.spx;
        int t = spT(s.igt);
        uint64_t h = 0, z = 0, f = 0;
        uint64_t off[SPW];
        for (int w = 0; w < SPW; w++) {
            uint64_t r = X.rel[t][w], a = r & ~s.sqv[w], b = r & ~s.sqc[w];
            h = (h ^ a) * 0x9e3779b97f4a7c15ull;
            h ^= h >> 29;
            h = (h ^ b) * 0xff51afd7ed558ccdull;
            h ^= h >> 32;
            z |= off[w] = b;
            f |= X.fut[t][w] & ~s.sqv[w];
        }
        if (f) {
            h = (h ^ (uint64_t)(uint32_t)((int)std::floor(s.cmx * .5f) * 65536 + (int)std::floor(s.cmy * .5f))) *
                0x9e3779b97f4a7c15ull;
            h ^= h >> 32;
        }
        s.sqh = f || z ? (uint32_t)h | 1 : 0;
        int c = 0;
        if (z) {
            float a = s.vx * DT * 5, b = s.vy * DT * 5, x0 = s.x - 20 + std::min(a, 0.f),
                  x1 = s.x + 20 + std::max(a, 0.f), y0 = s.y - 25 + std::min(b, 0.f), y1 = s.y + 12 + std::max(b, 0.f);
            for (int w = 0; w < SPW; w++)
                for (uint64_t q = off[w]; q && c < 3; q &= q - 1) {
                    int i = w * 64 + __builtin_ctzll(q);
                    c += X.x[i] > x0 && X.x[i] < x1 && X.y[i] > y0 && X.y[i] < y1;
                }
        }
        s.sqf = c;
    }
    int feS(size_t i) const {
        int q = 15 - (int)i;
        return q >= (int)W.refills.size() ? q : -1;
    }  // 羽毛 3 秒后再长出来：借水晶冷却那排格子，从后往前用
    bool nrf(const S &s) const {
        return W.core && !s.rfk;
    }  // Inventory.NoRefills：核心章默认不补冲刺，碰到触发器可以改
    void refillAllNC(S &s) const {
        if (!nrf(s))
            s.dashes = std::max<int>(s.dashes, W.maxDash);
        s.stam = 110;
    }  // 核心章不补冲刺
    void refillAll(S &s) const {
        s.dashes = std::max<int>(s.dashes, W.maxDash);
        s.stam = 110;
    }
    void player(S &s) const {
        const In &in = cur;
        if (W.tfY > 0 && s.y > W.tfY && !s.bhk && s.st != TFALL && !onGr(s, s.x, s.y)) {
            setState(s, TFALL);
            s.atN = 0;
        }  // 那边的 Badeline 比人先更新
        if (s.jr && (s.vx != 0 || s.vy != 0))
            s.jr = false;
        s.ctd = 0;
        if (s.datk == 0) {
            s.gbT = 0;
            s.datk = -1e-20f;
        }
        if (s.gbT > 0)
            s.gbT -= DT;  // 冲刺攻击计时被清成 0 的地方，水母加速计时也一起清（Jump、撞墙、弹簧……）
        if (s.elT > 0) {
            if (in.mx == sgn(s.elS)) {
                s.vx = s.elS;
                s.elT = 0;
            } else
                s.elT -= DT;
        }
        if (s.st == DREAM)
            s.og = false;
        else if (s.vy >= 0)
            s.og = onGr(s, s.x, s.y);
        else
            s.og = false;
        if (s.wsDir != 0) {
            s.wsT = std::max(s.wsT - DT, 0.f);
            s.wsDir = 0;
        }
        if (s.wbT > 0) {
            s.wbT -= DT;
            if (s.moveX == s.wbDir) {
                s.vx = 130.f * s.moveX;
                s.stam += 27.5f;
                s.wbT = 0;
            }
        }
        if (s.og && s.st != CLIMB) {
            s.autoJ = false;
            s.stam = 110;
            s.wsT = 1.2f;
        }
        if (s.datk > 0)
            s.datk -= DT;
        if (s.og) {
            s.grace = 0.1f;
            s.dj = false;
        } else if (s.grace > 0)
            s.grace -= DT;
        if (s.dcd > 0)
            s.dcd -= DT;
        if (s.drcd > 0)
            s.drcd -= DT;
        else if (s.st == SWIM)
            s.dashes = std::max<int>(s.dashes, W.maxDash);
        else if (!nrf(s) && s.og && !spikeAt(s, s.x, s.y, false))
            s.dashes = std::max<int>(s.dashes, W.maxDash);
        if (s.mdl && s.dashes > 1)
            s.dashes = 1;
        if (s.varT > 0)
            s.varT -= DT;
        if (s.autoT > 0) {
            if (s.autoJ) {
                s.autoT -= DT;
                if (s.autoT <= 0)
                    s.autoJ = false;
            } else
                s.autoT = 0;
        }
        if (s.fgh && !(s.fmT > 0))
            s.fgh = 0;
        if (s.fmT > 0) {
            s.fmT -= DT;
            s.moveX = s.fmx;
        } else {
            s.moveX = in.mx;
            s.chs = 0;
        }
        if (s.chs) {
            int X = 0, Y = 0;
            if (!chPos(s, s.chs, X, Y))
                s.chs = 0;
            else if (X != s.chx || Y != s.chy) {
                int a = X - s.chx, b = Y - s.chy;
                s.chx = X;
                s.chy = Y;
                if (a)
                    moveHx(s, a);
                if (b)
                    moveVx(s, b);
            }
        }
        if (s.fgh) {
            int ox, oy;
            fgOff(s, s.fgh - 1, ox, oy);
            int a = ox - s.fghx, b = oy - s.fghy;
            s.fghx = (int16_t)ox;
            s.fghy = (int16_t)oy;
            if (a)
                moveHx(s, a);
            if (b)
                moveVx(s, b);
        }  // 翻上边沿的 0.2 秒里浮空块动多少人跟多少
        if (s.moveX != 0 && s.st != CLIMB && s.st != PICKUP && s.st != RDASH && s.st != SQUASH && s.lk != 9) {
            if (s.duck && s.face != s.moveX)
                s.scaleY = 1.2f;
            s.face = s.moveX;
        }
        if (in.mx == 0 && in.my == 0) {
            s.aimx = s.face;
            s.aimy = 0;
        } else if (in.mx && in.my) {
            s.aimx = in.mx * 0.70710677f;
            s.aimy = in.my * 0.70710677f;
        } else {
            s.aimx = in.mx;
            s.aimy = in.my;
        }
        if (s.wrT > 0) {
            if (sgn(s.vx) == -sgn(s.wr))
                s.wrT = 0;
            else if (!sol(s, s.x + sgn(s.wr), s.y)) {
                s.vx = s.wr;
                s.wrT = 0;
            } else
                s.wrT -= DT;
        }
        if (s.hopW != 0) {
            if (sgn(s.vx) == -s.hopW || s.vy > 0)
                s.hopW = 0;
            else if (!sol(s, s.x + s.hopW, s.y)) {
                s.vx = s.hopS;
                s.hopW = 0;
            }
        }
        if (s.nwT > 0)
            s.nwT -= DT;
        if (s.minHold > 0)
            s.minHold -= DT;
        {
            int r = s.st;
            if (s.st == NORMAL)
                r = normalUpd(s);
            else if (s.st == CLIMB)
                r = climbUpd(s);
            else if (s.st == DASH)
                r = dashUpd(s);
            else if (s.st == LAUNCH)
                r = launchUpd(s);
            else if (s.st == DREAM)
                r = dreamUpd(s);
            else if (s.st == BOOST)
                r = boostUpd(s);
            else if (s.st == RDASH)
                r = rdashUpd(s);
            else if (s.st == SQUASH)
                r = squashUpd(s);
            else if (s.st == SWIM)
                r = swimUpd(s);
            else if (s.st == ATTRACT)
                r = attUpd(s);
            else if (s.st == DUM)
                r = dumUpd(s);
            else if (s.st == TFALL)
                r = tfUpd(s);
            else if (s.st == STAR) {
                r = starUpd(s);
                if (s.dead)
                    return;
            }
            if (r != s.st)
                setState(s, r);
            if (s.dead)
                return;
            if (s.st == DASH || s.st == RDASH || s.st == PICKUP)
                corout(s);
            else if (s.st == STAR && s.sfN == SFN) {
                float a = in.fx, b = in.fy;
                if (a == 0 && b == 0)
                    a = s.face;
                s.vx = a * 250.f;
                s.vy = b * 250.f;
                s.sfdx = a;
                s.sfdy = b;
                s.sfT = 2.f;
                s.dashes = std::max<int>(s.dashes, W.maxDash);
                s.stam = 110;
            }
        }
        s.clx = s.cly = 0;
        if (s.lT > 0) {
            s.lT -= DT;
            if (s.lT <= 0)
                s.llx = s.lly = 0;
        }
        if (!s.og && s.vy <= 0 && (s.st != CLIMB || s.lastClimb == -1)) {
            bool c = false;
            for (const R &r : jl(s))
                if (s.st == STAR ? hit(s.x - 4, s.y - 10, 8, 8, r.x, r.y, r.w, r.h)
                                 : hit(s.x - 4, s.y - ph(s), 8, ph(s), r.x, r.y, r.w, r.h)) {
                    c = true;
                    break;
                }
            if (c && !ledge(s, s.x, s.y - 2, false))
                moveV(s, -40.f * DT, false);
        }
        if (!s.og && dba(s) && s.ddy == 0 && (sol(s, s.x, s.y + 3) || jtOut(s, s.x, s.y, ph(s), 3)) &&
            !ledge(s, s.x, s.y + 3, true))
            moveVx(s, 3);
        if (s.vy > 0 && s.st != STAR && s.duck && canUn(s) && !s.og && s.grace <= 0)
            s.duck = false;
        if (s.st != DREAM && s.st != ATTRACT)
            moveH(s, s.vx * DT, true);
        if (s.st != DREAM && s.st != ATTRACT)
            moveV(s, s.vy * DT, true);
        if (!W.water.empty()) {
            if (s.st == SWIM) {
                if (s.vy < 0 && s.vy >= -60.f)
                    while (!swimC(s)) {
                        s.vy = 0;
                        if (moveVx(s, 1))
                            break;
                    }
            } else if (s.st == NORMAL && swimC(s))
                setState(s, SWIM);
            else if (s.st == CLIMB && swimC(s)) {
                bool up = false;
                for (auto &r : W.water)
                    if (hit(s.x - 4, s.y - ph(s), 8, ph(s), r.x, r.y, r.w, r.h)) {
                        up = s.y - ph(s) / 2.f < r.y + r.h / 2;
                        break;
                    }
                if (up) {
                    while (swimC(s))
                        if (moveVx(s, -1))
                            break;
                    if (swimC(s))
                        setState(s, SWIM);
                } else
                    setState(s, SWIM);
            }
        }
        s.scaleY = appr(s.scaleY, 1.f, 1.75f * DT);
        if (s.hold && s.st != PICKUP && s.pk > 0 && s.pk < 100)
            pkTw(s);
        if (s.hold) {
            s.tx = s.x + s.cox;
            s.ty = s.y + s.coy + carryY(s) * s.scaleY;
        }
        s.jf = false;
        for (auto &t : W.md1)
            if (int h = ph(s); !s.mdl && hit(s.x - 4, s.y - h, 8, h, t.x, t.y, t.w, t.h)) {
                s.mdl = true;
                s.dashes = 1;
            }
        if (s.mdl && s.dashes > 1)
            s.dashes = 1;
        for (auto &t : W.nrt)
            if (int h = ph(s); hit(s.x - 4, s.y - h, 8, h, t.r.x, t.r.y, t.r.w, t.r.h))
                s.rfk = !t.st;
        if (W.osS)
            osTrig(s);
        if (W.snS)
            snTrig(s);
        if (W.spx.n || W.spx.on)
            spCam(s);
        // 受伤框
        {
            bool z = s.st == STAR;
            float hw = z ? 6 : 8,
                  hh = z        ? 6
                       : s.duck ? 4
                                : 9,
                  ht = z        ? s.y - 9
                       : s.duck ? s.y - 6
                                : s.y - 11,
                  hx = z ? s.x - 3 : s.x - 4;
            if (spHit(s, hx, ht, hw, hh, s.igt) || aspHit(s, hx, ht, hw, hh) ||
                (W.osS ? osTrk(s, hx, ht, hw, hh) : W.trkHit(s.igt - 1 - s.t0 + W.trkOff, hx, ht, hw, hh))) {
                die(s);
                return;
            }
            if (!W.ltT.empty())
                for (auto &r : W.ltT[std::min<size_t>(std::max(s.igt - 1 - s.t0 + W.hOff, 0), W.ltT.size() - 1)])
                    if (hit(hx, ht, hw, hh, r.x, r.y, r.w, r.h)) {
                        die(s);
                        return;
                    }
            if (!s.hgt)
                for (auto &g : W.hrt)
                    if (hit(hx, ht, hw, hh, g.first - 8, g.second - 8, 16, 16)) {
                        if (dba(s))
                            s.hgt = true;
                        else
                            pointBounce(s, g.first, g.second);
                    }  // 水晶之心：冲着撞上才收，不然弹开
            HZ9 if (!no(s, Far::SPK)) for (auto &k : W.spikes) {
                R r = spk(s, k);
                if (hit(hx, ht, hw, hh, r.x, r.y, r.w, r.h)) {
                    bool d = k.dir == 0   ? (s.vy >= 0 && ht + hh <= r.y + 3)
                             : k.dir == 1 ? s.vy <= 0
                             : k.dir == 2 ? s.vx >= 0
                                          : s.vx <= 0;
                    if (d) {
                        die(s);
                        return;
                    }
                }
            }
            auto trg = [&](int at) {
                if (at >= 80)
                    return;
                if (at >= 60) {
                    if (at - 60 < (int)W.flb.size())
                        s.F(at - 60).tr = true;
                } else if (at >= 50)
                    s.mp[at - 50].st = 0.4f;
                else if (at >= 30 && at < 40)
                    s.mb[at - 30].tr = true;
            };  // 踩到长在平台上的弹簧，会惊动平台
            const int x90 = s.x, y90 = s.y;
            int od9 = -1;
            if (!no(s, Far::SPR))
                for (auto &p0 : W.springs) {
                    if (!p0.use)
                        continue;
                    Spr p = p0;
                    if (p.at) {
                        Spike q{{p.x, p.y, 0, 0}, 0, p.at};
                        R r = spk(s, q);
                        p.x = r.x;
                        p.y = r.y;
                    }
                    if (p.o == 0) {
                        if (hit(hx, ht, hw, hh, p.x - 8, p.y - 6, 16, 6) && s.vy >= 0) {
                            bool dk = s.duck;
                            s.duck = false;
                            moveV(s, p.y - 6 - s.y, false);
                            refillAllNC(s);
                            setState(s, NORMAL);
                            s.grace = 0;
                            s.varT = 0.2f;
                            s.autoJ = true;
                            s.autoT = 0;
                            s.datk = 0;
                            s.wsT = 1.2f;
                            s.wbT = 0;
                            s.vx = 0;
                            s.vy = s.varS = -185;
                            s.duck = dk;
                            s.scaleY = 1.5f;
                            od9 = p0.od;
                            if (p0.at >= 200)
                                fgTrig(s, p0);
                            else
                                trg(p0.at);
                        }
                    } else {
                        float lx = p.o == 1 ? p.x : p.x - 6;
                        if (hit(hx, ht, hw, hh, lx, p.y - 8, 6, 16)) {
                            int d = p.o == 1 ? 1 : -1;
                            if (std::fabs(s.vx) > 240 && sgn(s.vx) == d)
                                continue;
                            bool dk = s.duck;
                            s.duck = false;
                            moveV(s, std::max(-4.f, std::min(4.f, p.y - s.y)), false);
                            if (d > 0)
                                moveH(s, lx + 6 - (s.x - 4), false);
                            else
                                moveH(s, lx - (s.x + 4), false);
                            refillAllNC(s);
                            setState(s, NORMAL);
                            s.grace = 0;
                            s.varT = 0.2f;
                            s.autoJ = true;
                            s.autoT = 0;
                            s.datk = 0;
                            s.wsT = 1.2f;
                            s.fmx = d;
                            s.fmT = 0.3f;
                            s.wbT = 0;
                            s.vx = 240.f * d;
                            s.vy = s.varS = -140;
                            s.duck = dk;
                            s.scaleY = 0.5f;
                            od9 = p0.od;
                            if (p0.at >= 200)
                                fgTrig(s, p0);
                            else
                                trg(p0.at);
                        }
                    }
                }
            if (od9 >= 0 && (s.x != x90 || s.y != y90) && sprDie(s, od9)) {
                die(s);
                return;
            }
            if (W.osS) {
                if (osHit(s, hx, ht, hw, hh))
                    return;
            } else if (!W.osT.empty()) {
                auto &q = W.osT[std::min<size_t>(std::max(s.igt - 1 - s.t0 + W.skOff, 0), W.osT.size() - 1)];
                if (q.on && q.id != s.snb) {
                    float X = q.x + q.cx, Y = q.y + q.cy, nx = std::max(hx, std::min(X, hx + hw)),
                          ny = std::max(ht, std::min(Y, ht + hh));
                    if (q.st % 10 == 2 && s.y - 2 <= Y - 14 + 6 && hit(hx, ht, hw, hh, q.x - 11, q.y - 11, 28, 6)) {
                        s.snb = (uint8_t)q.id;
                        bounceUp(s, Y - 14 + 2);
                        frz(s, 12);
                    } else if (q.st % 10 != 5 && (q.st < 10 || X < s.x + 4) &&
                               (X - nx) * (X - nx) + (Y - ny) * (Y - ny) < 196.f) {
                        die(s);
                        return;
                    }
                }
            }  // 大堂经理：冲过来时踩头顶弹起，别处碰到就死
            for (size_t i = 0; i < W.refills.size(); i++)
                if (s.rfT[i] <= 0 && (s.dashes < W.maxDash || s.stam < 20) &&
                    hit(hx, ht, hw, hh, W.refills[i].first - 8, W.refills[i].second - 8, 16, 16)) {
                    s.dashes = W.maxDash;
                    s.stam = 110;
                    s.rfT[i] = 2.5f;
                    frz(s, 3);
                }
            const uint32_t bm9 = far && !W.bump.empty() ? far->bits(far->bm, (int)hx, (int)ht) : 0xffffffffu;
            for (size_t i = 0; i < W.bump.size() && i < 20; i++) {
                if (s.brF[i]) {
                    s.brF[i]--;
                    continue;
                }
                if (!(bm9 >> i & 1))
                    continue;
                auto b = bNow(s, (int)i);
                float nx = std::max(hx, std::min(b.first, hx + hw)), ny = std::max(ht, std::min(b.second, ht + hh)),
                      ex = b.first - nx, ey = b.second - ny;
                if (ex * ex + ey * ey < 144.f) {
                    if (W.core && s.hot) {
                        die(s);
                        return;
                    }
                    s.brF[i] = W.bOff ? 35 : 36;
                    explode(s, b.first, b.second);
                    break;
                }
            }
            if (W.core) {
                int nw = -1;
                for (size_t i = 0; i < W.tgs.size(); i++) {
                    auto &k = W.tgs[i];
                    int fr = -1;
                    bool cd = false;
                    for (int q = 0; q < 4; q++)
                        if (s.cmT[q] <= 0)
                            fr = q;
                        else
                            cd |= s.cmI[q] == (int)i;
                    if (!cd && fr >= 0 && !(k.of && s.hot) && !(k.oi && !s.hot) &&
                        hit(hx, ht, hw, hh, k.x - 8, k.y - 12, 16, 24)) {
                        s.hot = !s.hot;
                        s.cmT[fr] = 1.f;
                        s.cmI[fr] = (int8_t)i;
                        nw = fr;
                        frz(s, 3);
                    }
                }
                for (int q = 0; q < 4; q++)
                    if (q != nw && s.cmT[q] > 0)
                        s.cmT[q] -= DT;
                for (auto &r : s.hot ? W.fireB : W.iceB)
                    if (hit(hx, ht, hw, hh, r.x, r.y, r.w, r.h)) {
                        die(s);
                        return;
                    }
            }
            if (W.skS) {
                if (skHurt(s))
                    return;
            } else if (!W.skT.empty()) {
                auto &Q = W.skT[std::min<size_t>(std::max(s.igt - 1 - s.t0 + W.skOff, 0), W.skT.size() - 1)];
                for (size_t i = 0; i < Q.size() && i < 8; i++) {
                    auto &q = Q[i];
                    const bool me = s.skq == i + 1 && q.st == 4;
                    if (!q.on || ((s.skb >> i & 1) && !me))
                        continue;
                    const float X = me ? s.skm.x : q.x, Y = me ? s.skm.y : q.y;
                    if (hit(hx, ht, hw, hh, X - 6, Y - 2, 12, 8)) {
                        if (q.st != 4) {
                            die(s);
                            return;
                        }
                        s.skb |= 1 << i;
                        s.skq = (uint8_t)(i + 1);
                        if (!me) {
                            s.skm.x = (int16_t)X;
                            s.skm.y = (int16_t)Y;
                            s.skm.rx = q.rx;
                            s.skm.ry = q.ry;
                        }
                        float dx = X + q.bx + q.bw / 2 - s.x,
                              dy = Y - 5 -
                                   (s.st == STAR ? s.y - 6
                                    : s.duck     ? s.y - 4
                                                 : s.y - 6.5f),
                              l = std::sqrt(dx * dx + dy * dy);
                        s.skm.vx = l > 0 ? dx / l * 100.f : 0;
                        s.skm.vy = l > 0 ? dy / l * 100.f : 0;
                        pointBounce(s, X + q.bx + q.bw / 2, Y - 5);
                    } else if (hit(hx, ht, hw, hh, X + q.bx, Y - 8, q.bw, 6)) {
                        s.skb |= 1 << i;
                        s.skq = 0;
                        bounceUp(s, Y - 2);
                        frz(s, 9);
                    }
                }
            }
            if (W.snS) {
                if (snHit(s, hx, ht, hw, hh))
                    return;
            } else if (!W.snT.empty()) {
                auto &q = W.snT[std::min<size_t>(std::max(0, brow(s) - 1), W.snT.size() - 1)];
                if (q.id && q.id != s.snb) {
                    if (hit(hx, ht, hw, hh, q.x - 5, q.y - 2, 12, 9)) {
                        die(s);
                        return;
                    }
                    if (hit(hx, ht, hw, hh, q.x - 6, q.y - 8, 16, 6)) {
                        s.snb = (uint8_t)q.id;
                        bounceUp(s, q.y - 4);
                        frz(s, 6);
                    }
                }
            }  // 雪球：踩头顶弹起
            if (W.pfN)
                pfHit(s, hx, ht, hw, hh);
            for (size_t g = 0; g < W.fb.size() && g < 10; g++) {
                if (far && !(far->bits(far->fm, s.x, s.y) >> g & 1))
                    continue;
                auto &F = W.fb[g];
                for (int i = 0; i < F.amt; i++) {
                    if (s.fbB[g] >> i & 1)
                        continue;
                    float pc = s.fbP[g] + (float)i / F.amt;
                    pc -= (int)pc;
                    auto b = W.fbPos(F, pc);
                    if (std::fabs(b.first - s.x) > 24 || std::fabs(b.second - s.y) > 32)
                        continue;
                    if (W.fbN)
                        for (int k = std::max(brow(s), 1), k0 = k - 1; k >= k0; k--) {
                            size_t q = (size_t)k * W.fbN + W.fbC[g][i & 15];
                            if (q < W.fbT.size() && std::fabs(W.fbT[q] - pc) < 2e-5f) {
                                b = W.fbPos(F, W.fbT[q]);
                                break;
                            }
                        }
                    float nx = std::max(hx, std::min(b.first, hx + hw)), ny = std::max(ht, std::min(b.second, ht + hh)),
                          ex = b.first - nx, ey = b.second - ny;
                    bool c = ex * ex + ey * ey < 36.f;
                    if (s.hot) {
                        if (c) {
                            die(s);
                            return;
                        }
                    } else {
                        if (c && ht + hh > b.second + 4) {
                            die(s);
                            return;
                        }
                        if (hit(hx, ht, hw, hh, b.first - 8, b.second - 3, 16, 6) && ht + hh <= b.second + 4 &&
                            s.vy >= 0) {
                            s.fbB[g] |= 1 << i;
                            int d = (int)((float)(int)(b.second - 2) - s.y);
                            bool dk = s.duck;
                            s.duck = false;
                            if (d)
                                moveVx(s, d);
                            refillAllNC(s);
                            setState(s, NORMAL);
                            s.grace = 0;
                            s.varT = 0.2f;
                            s.autoJ = true;
                            s.autoT = 0.1f;
                            s.datk = 0;
                            s.wsT = 1.2f;
                            s.wbT = 0;
                            s.vy = s.varS = -140;
                            s.duck = dk;
                        }
                    }
                }
            }
            if (!W.bbT.empty() && s.st != DUM) {
                auto &b = W.bbT[std::min<size_t>(hRow(s), W.bbT.size() - 1)];
                if (b.on) {
                    float nx = std::max(hx, std::min(b.x, hx + hw)), ny = std::max(ht, std::min(b.y, ht + hh)),
                          ex = b.x - nx, ey = b.y - ny;
                    if (ex * ex + ey * ey < 256.f) {
                        if (W.evK == 11)
                            flyUp(s);
                        const bool nw = s.st == DASH || s.st == BOOST || s.st == CLIMB;
                        setState(s, DUM);
                        s.lax = b.x;
                        s.bty = b.y - 3;
                        s.laOn = false;
                        s.atP = nw ? 7 : 1;
                        if (s.bhk < 250)
                            s.bhk++;
                    }
                }
            }
            if (!W.bossT.empty() && s.st != ATTRACT) {
                auto &b = W.bossT[std::min<size_t>(hRow(s), W.bossT.size() - 1)];
                if (b.on) {
                    float cx = b.x, cy = b.y - 6, nx = std::max(hx, std::min(cx, hx + hw)),
                          ny = std::max(ht, std::min(cy, ht + hh)), ex = cx - nx, ey = cy - ny;
                    if (ex * ex + ey * ey < 196.f) {
                        setState(s, ATTRACT);
                        s.atx = (int)std::nearbyint(cx);
                        s.aty = (int)std::nearbyint(cy + 4);
                        s.atP = 1;
                        s.atW = 0.15f;
                        if (s.bhk < 250)
                            s.bhk++;
                        if (s.bhk <= (int)W.bhit.size())
                            s.bsT = W.bhit[s.bhk - 1].t - brow(s);
                    }
                }
            }
            if (W.bmOn && s.st != ATTRACT && shHit(s, hx, ht, hw, hh)) {
                die(s);
                return;
            }
            for (size_t i = 0; i < W.boost.size(); i++)
                if (s.brs[i] <= 0 && s.bcu[i] <= 0 && s.bop != (int)i) {
                    float cx = W.boost[i].x, cy = W.boost[i].y + 2, nx = std::max(hx, std::min(cx, hx + hw)),
                          ny = std::max(ht, std::min(cy, ht + hh)), ex = cx - nx, ey = cy - ny;
                    if (ex * ex + ey * ey < 100.f) {
                        s.bcu[i] = 0.45f;
                        setState(s, BOOST);
                        s.vx = s.vy = 0;
                        s.bi = i;
                        break;
                    }
                }
            for (size_t i = 0; i < W.feath.size(); i++)
                if (!(s.fth >> i & 1) && hit(hx, ht, hw, hh, W.feath[i].first - 10, W.feath[i].second - 10, 20, 20)) {
                    if (W.fsh[i] && !dba(s)) {
                        pointBounce(s, W.feath[i].first, W.feath[i].second);
                        continue;
                    }
                    s.fth |= 1 << i;
                    if (int q = feS(i); q >= 0 && !W.fs1[i])
                        s.rfT[q] = 3.f;
                    if (s.st == STAR)
                        s.sfT = 2.f;
                    else
                        setState(s, STAR);
                }
            for (size_t i = 0; i < W.sw.size(); i++)
                if (float q = z ? 15 : 8;
                    !(s.swOn >> i & 1) && hit(hx, ht, hw, hh, W.sw[i].first - q, W.sw[i].second - q, 2 * q, 2 * q))
                    swOn(s, i);  // 羽毛里碰得更远
        }
        if (s.st != DREAM)
            bounds(s);
        s.wasOg = s.og;
        s.wmu = false;
    }
    int swimUpd(S &s) const {
        const In &in = cur;
        if (!swimC(s))
            return NORMAL;
        if (canUn(s))
            s.duck = false;
        if (dashReady(s)) {
            s.demo = s.zb > 0 || cur.zp;
            s.xb = s.zb = 0;
            cur.xp = cur.zp = false;
            return DASH;
        }  // 水里冲刺不扣次数
        bool un = wat(s, -9);
        if (!un && s.vy >= 0 && in.gc && !tired(s) && canUn(s) && sgn(s.vx) != -s.face && climbChk(s, s.face, 0)) {
            if (!moveVx(s, -1)) {
                s.duck = false;
                return CLIMB;
            }
        }
        float vx = in.fx, vy = in.fy, l = std::sqrt(vx * vx + vy * vy);
        if (l > 0) {
            vx /= l;
            vy /= l;
        }
        float m = un ? 60.f : 80.f;
        if (std::fabs(s.vx) > 80.f && sgn(s.vx) == sgn(vx))
            s.vx = appr(s.vx, m * vx, 400.f * DT);
        else
            s.vx = appr(s.vx, m * vx, 600.f * DT);
        if (vy == 0 && !wat(s, -18))
            s.vy = appr(s.vy, -60.f, 600.f * DT);
        else if (vy >= 0 || un) {
            if (std::fabs(s.vy) > 80.f && sgn(s.vy) == sgn(vy))
                s.vy = appr(s.vy, 80.f * vy, 400.f * DT);
            else
                s.vy = appr(s.vy, 80.f * vy, 600.f * DT);
        }
        if (!un && s.moveX != 0 && sol(s, s.x + s.moveX, s.y) && !sol(s, s.x + s.moveX, s.y - 3))
            climbHop(s);
        if (jumpP(s) && !wat(s, -14)) {
            jump(s);
            return NORMAL;
        }
        return SWIM;
    }
    // 碰到巴德琳弹射（DummyUpdate）：跳跃键没松时还会往上窜，拉的过程见 bossUpd
    // 瞭望镜（TalkComponent + Lookout.LookRoutine）：站着按对话，下一帧进剧情状态，往镜子走；脚下没地就立刻放手，横速清零
    void lookUpd(S &s) const {
        if (!s.lk) {
            if (!cur.tk || s.st != NORMAL || !onGr(s, s.x, s.y))
                return;
            int h = ph(s);
            for (size_t i = 0; i < W.look.size(); i++)
                if (hit(s.x - 4, s.y - h, 8, h, W.look[i].first - 24, W.look[i].second - 8, 48, 8) &&
                    s.y < W.look[i].second + 4) {
                    s.lk = 1;
                    s.lki = (int8_t)i;
                    return;
                }
            return;
        }
        float X = (float)(int)W.look[s.lki].first, px = s.x + s.rx;
        (void)px;
        if (s.lk == 1) {
            setState(s, NORMAL);
            s.st = DUM;
            s.wbT = s.wrT = 0;
            s.hopW = 0;
            s.coph = 0;
            s.atP = 0;
            s.lk = 2;
            return;
        }
        if (s.lk == 2) {
            if ((float)s.x == X) {
                s.vx = 0;
                s.lk = 3;
                return;
            }
            int d = X > (float)s.x ? 1 : -1;
            s.face = d;
            if (!sol(s, s.x + d, s.y) && onGr(s, s.x, s.y)) {
                s.vx = appr(s.vx, d * 64.f, 1000.f * DT);
                return;
            }
            s.vx = 0;
            s.lk = 3;
            return;
        }
        if (std::fabs(X - (float)s.x) > 4 || !onGr(s, s.x, s.y)) {
            setState(s, NORMAL);
            s.lk = 0;
        } else
            s.dead = true;  // 真的开始瞭望就要停很久，当作走不通
    }
    int dumUpd(S &s) const {
        if (s.lk) {
            if (canUn(s))
                s.duck = false;
            if (!s.og)
                s.vy = appr(s.vy, 160.f, 900.f * (std::fabs(s.vy) < 40.f && (cur.jc || s.autoJ) ? 0.5f : 1.f) * DT);
            if (s.varT > 0) {
                if (s.autoJ || cur.jc)
                    s.vy = std::min(s.vy, s.varS);
                else
                    s.varT = 0;
            }
            if (std::fabs(s.vx) > 90.f)
                s.vx = appr(s.vx, 90.f * sgn(s.vx), 2500.f * DT);
            s.vx = appr(s.vx, 0, 1000.f * DT);
            return DUM;
        }
        if (s.atN < 200)
            s.atN++;
        if (canUn(s))
            s.duck = false;
        if (s.varT > 0) {
            if (s.autoJ || cur.jc)
                s.vy = std::min(s.vy, s.varS);
            else
                s.varT = 0;
        }
        return DUM;
    }
    int brow(const S &s) const { return s.igt - s.t0 + W.bsOff; }
    // 首领（FinalBoss.MoveSequence、Update 里撞碎出口的砖）：排在人物后面。吸过去 0.15 秒以上并且到位了就弹开，冻结 0.1 秒，之后是慢动作
    // 上一间早出来几帧的（t0 = -早几帧），进来以后比人类多走几帧才碰到，还是比人类早：等到人类碰到的那一刻才算没碰到。没碰到之前首领一直停在原处，表只查到人类碰到的前一行
    int hRow(const S &s) const {
        const int r = std::max(0, brow(s) - 1 + s.bsP);
        return s.bhk < (int)W.bhit.size() ? std::min(r, std::max(0, W.bhit[s.bhk].t - 1)) : r;
    }
    void bossUpd(S &s) const {
        int lt = brow(s);
        const World::BH *h = s.bhk > 0 && s.bhk <= (int)W.bhit.size() ? &W.bhit[s.bhk - 1] : nullptr;
        if (s.bhk < (int)W.bhit.size() && s.st != ATTRACT && s.st != DUM &&
            lt + s.bsP >= W.bhit[s.bhk].t + std::max(0, -s.t0) + (W.evK == 11 ? 3 : 0)) {
            die(s);
            return;
        }  // 人类这一帧碰到首领（巴德琳弹射）了，自己没碰到：表里首领照样飞走，后面全是假的，也合并不回去，早剪掉
        if (s.st == ATTRACT && s.atP) {
            bool at = (float)s.x + s.rx == (float)s.atx && (float)s.y + s.ry == (float)s.aty, go = false;
            if (s.atP == 3)
                go = !h || lt >= h->p;
            else if (s.atP == 1) {
                if (s.atN)
                    s.atW -= DT;
                if (at) {
                    if (s.atW > 0)
                        s.atP = 2;
                    else
                        go = true;
                }
            } else if (s.atW > 0)
                s.atW -= DT;
            else
                go = true;
            if (go) {
                s.atP = 0;
                s.vx = h ? h->vx : -252.f;
                s.vy = -150.f;
                s.autoJ = true;
                s.dashes = std::max<int>(s.dashes, W.maxDash);
                s.stam = 110;
                s.dcd = 0.28f;
                s.laOn = false;
                setState(s, LAUNCH);
                frz(s, 6);
                s.bsP = h ? h->p - lt : 0;
            }
        }
        if (s.st == DUM &&
            s.atP) {  // 巴德琳弹射（BadelineBoost.BoostRoutine）：拉 0.2 秒，0.1 秒后往下放 5 像素，再 0.1 秒弹出去
            s.vx = s.vy = 0;
            auto to = [&](float x, float y) {
                moveH(s, (float)((double)x - (double)s.x - (double)s.rx), false);
                moveV(s, (float)((double)y - (double)s.y - (double)s.ry), false);
            };
            if (s.atP == 1 || s.atP == 7) {
                int sd = sgn(s.x - s.lax);
                if (!sd)
                    sd = -1;
                s.face = -sd;
                s.bfx = s.x;
                s.bfy = s.y;
                s.btx = s.lax + sd * 4;
                to(s.bfx, s.bfy);
                s.bbp = 0;
                s.atP = 6;
            } else if (s.atP == 6) {
                s.bbp += DT / 0.2f;
                if (s.bbp < 1.f)
                    to(s.bfx + (s.btx - s.bfx) * s.bbp, s.bfy + (s.bty - s.bfy) * s.bbp);
                else {
                    s.atP = 2;
                    s.atW = 0.1f;
                }
            } else if (s.atW > 0)
                s.atW -= DT;
            else if (s.atP == 2) {
                moveV(s, 5.f, false);
                s.atP = 4;
                s.atW = 0.1f;
            } else if (h) {
                s.atP = 0;
                s.laOn = true;
                s.vx = 0;
                s.vy = -330.f;
                s.autoJ = true;
                s.dashes = std::max<int>(s.dashes, W.maxDash);
                s.stam = 110;
                s.dcd = 0.2f;
                setState(s, LAUNCH);
                s.bsP = h->p - lt;
            }
        }
        if (!W.dbk.empty() && !W.bossT.empty()) {
            auto &b = W.bossT[std::min<size_t>(std::max(0, lt + s.bsP), W.bossT.size() - 1)];
            if (b.x != 0 || b.y != 0)
                for (size_t i = 0; i < W.dbk.size(); i++)
                    if (!(s.dbx >> i & 1)) {
                        const R &r = W.dbk[i].r;
                        float cy = b.y - 6, dx = b.x - std::max(r.x, std::min(b.x, r.x + r.w)),
                              dy = cy - std::max(r.y, std::min(cy, r.y + r.h));
                        if (dx * dx + dy * dy < 36.f) {
                            s.dbx |= 1 << i;
                            s.pfz = 1;
                            break;
                        }
                    }
        }
    }
    // 首领的激光和子弹：什么时候起手、锁死、射出来只看首领到位多久，照 bmT、shT；躲人的偏移、激光方向、子弹往哪飞跟着自己的路线算
    mutable int bmP = 0;
    mutable float bmX = 0, bmY = 0, bmS = 0;  // 这一帧激光走到哪一步、从哪射出来、首领左右缩放
    float bmCy(const S &s) const { return s.y - (s.st == STAR ? 6 : s.duck ? 3 : 5.5f); }
    void bmAim(S &s, const World::BP &b) const {
        float dx = s.x - b.x - s.bqx / 512.f, dy = bmCy(s) - (b.y - 20 + s.bqy / 512.f),
              l = std::sqrt(dx * dx + dy * dy);
        int n = (float)s.y <= b.y + 16 ? 1 : -1;
        if ((float)s.x >= b.x)
            n = -n;
        float k = l > 0 ? 100.f * n / l : 0, vx = dx - dy * k, vy = dy + dx * k;
        if (vx == 0 && vy == 0)
            vx = 1;
        norm2(vx, vy, 1, s.bux, s.buy);
    }  // 起手：对准人再偏 100 像素
    bool shHit(S &s, float hx, float ht, float hw,
               float hh) const {  // 子弹 4×4，位置是上一帧末的；飞出来 0.15 秒内碰到只是散掉
        int r = brow(s) - 1 + s.bsP;
        if (r < 0 || r >= (int)W.bmT.size())
            return false;
        const auto &b = W.bossT[r];
        for (int i = W.bmT[r].a; i < W.bmT[r].b; i++) {
            const auto &q = W.shT[i];
            if (q.st < 5 || (s.shD >> q.k & 1))
                continue;
            const auto &h = s.sh[q.k];
            const float u = h.dx / 32767.f, v = h.dy / 32767.f;
            if (!hit(hx, ht, hw, hh, b.x + h.x / 512.f + u * q.d - v * q.w - 2,
                     b.y + h.y / 512.f + v * q.d + u * q.w - 2, 4, 4))
                continue;
            if (q.st == 6)
                return true;
            s.shD |= 1 << q.k;
        }
        return false;
    }
    // 首领自己那一帧（人之后）：先出手，再摆动、躲人（离人 88 像素以内往外躲，最多 12 像素，每秒 40）、转身
    void bmBoss(S &s) const {
        int r = brow(s) + s.bsP, n = (int)W.bmT.size();
        const bool in = r >= 0 && r < n;
        bmP = in ? W.bmT[r].ph : 0;
        const auto &b = W.bossT[std::min<size_t>(std::max(0, r), W.bossT.size() - 1)];
        float px = s.bax, py = s.bay;
        if (s.bfw < 40)
            s.bfw++;
        if (s.st == ATTRACT || !b.on) {
            if (s.st == ATTRACT && !s.atN && bmP > 1) {
                appr2(s.bqx / 512.f, s.bqy / 512.f, 0, 0, 12.f * DT, bmX, bmY);
                bmX += b.x;
                bmY += b.y - 20;
            } else
                bmP = 0;
            s.bax = s.bay = 0;
            s.bmL = s.shL = 0;
            return;
        }  // 碰到首领：这一帧激光还在，下一帧才没
        if (bmP == 1)
            bmAim(s, b);
        if (in)
            for (int i = W.bmT[r].a; i < W.bmT[r].b; i++) {
                const auto &q = W.shT[i];
                if (q.st > 2)
                    continue;
                auto &h = s.sh[q.k];
                if (q.st == 2)
                    h = s.sh[(q.k + 3) & 3];
                else {
                    float u, v;
                    norm2(s.x - b.x, bmCy(s) - (b.y - 6), 32767.f, u, v);
                    auto e = [](float d, float c) {
                        float k = std::ldexp(1.6666667f, 23 - std::ilogb(std::max(1.f, std::fabs(c))));
                        return (int16_t)rnd(rnd(d / 32767.f * k) / k * 32767.f);
                    };
                    h.dx = e(u, b.x);
                    h.dy = e(v, b.y);
                } /* 坐标大，每帧加上去的零头会被舍掉一点 */
                s.shD &= ~(1 << q.k);
            }
        if (in) {
            px += W.bmT[r].sx;
            py += W.bmT[r].sy;
        }
        s.bqx = (int16_t)rnd(px * 512);
        s.bqy = (int16_t)rnd(py * 512);
        bmX = b.x + px;
        bmY = b.y - 20 + py;
        s.bmL = in && W.bmT[r].nr && ((bmP > 0 && bmP < 4) || (bmP == 4 && r + 1 < n && W.bmT[r + 1].ph == 4));
        bmS = s.bfc;
        if (s.bfw < 37) {
            float a = (s.bfw - 1) * 0.0166667f;
            bmS *= 1.f + 0.2f * (float)std::cos(18.849556 * a) * std::max(0.f, 1.f - a / 0.6f);
        }
        if (r > 0 && r < (int)W.bossT.size() && !W.bossT[r - 1].on)
            s.bfc = s.x > b.x ? 1 : -1;
        if (s.bfc < 0 ? s.x > b.x + 20 : s.x < b.x - 20) {
            s.bfc = -s.bfc;
            s.bfw = 0;
        }
        float dx = b.x - s.x, dy = b.y - 6 - bmCy(s), l = std::sqrt(dx * dx + dy * dy),
              v = std::max(0.f, std::min(1.f, (l - 32.f) / 56.f)) * -12.f + 12.f, tx = 0, ty = 0;
        if (v > 0)
            norm2(dx, dy, v, tx, ty);
        appr2(s.bax, s.bay, tx, ty, 40.f * DT, s.bax, s.bay);
    }
    // 激光、子弹自己那一帧（深度 -1000000，排在所有东西后面）：激光前 0.9 秒跟着人的中心转，每秒 200 像素；有伤害那 0.12 秒三条平行线碰到人就死
    static int sect(float x, float y, float w, float h, float px, float py) {
        return (px < x ? 1 : px >= x + w ? 2 : 0) | (py < y ? 4 : py >= y + h ? 8 : 0);
    }
    static bool bmLn(float ax, float ay, float bx, float by, float cx, float cy, float dx, float dy) {
        float px = bx - ax, py = by - ay, qx = dx - cx, qy = dy - cy, n = px * qy - py * qx;
        if (n == 0)
            return false;
        float rx = cx - ax, ry = cy - ay, u = (rx * qy - ry * qx) / n, v = (rx * py - ry * px) / n;
        return u >= 0 && u <= 1 && v >= 0 && v <= 1;
    }
    static bool lnHit(float x, float y, float w, float h, float ax, float ay, float bx, float by) {
        int p = sect(x, y, w, h, ax, ay), q = sect(x, y, w, h, bx, by);
        if (!p || !q)
            return true;
        if (p & q)
            return false;
        p |= q;
        return ((p & 4) && bmLn(x, y, x + w, y, ax, ay, bx, by)) ||
               ((p & 8) && bmLn(x, y + h, x + w, y + h, ax, ay, bx, by)) ||
               ((p & 1) && bmLn(x, y, x, y + h, ax, ay, bx, by)) ||
               ((p & 2) && bmLn(x + w, y, x + w, y + h, ax, ay, bx, by));
    }
    void bmUpd(S &s) const {
        if (int r = brow(s) + s.bsP; s.st != ATTRACT && r >= 0 && r < (int)W.bmT.size()) {
            s.shL = 0;
            for (int i = W.bmT[r].a; i < W.bmT[r].b; i++) {
                const auto &q = W.shT[i];
                if (q.st == 4) {
                    const auto &b = W.bossT[r];
                    auto &h = s.sh[q.k];
                    h.x = (int16_t)rnd((bmX - b.x + 6.f * bmS) * 512.f);
                    h.y = (int16_t)rnd((bmY - b.y + 16.f) * 512.f);
                }
                if (q.nr && !(s.shD >> q.k & 1))
                    s.shL |= 1 << q.k;
            }
        }
        if (bmP == 2) {
            float dx = s.x - bmX, dy = bmCy(s) - bmY;
            if (dx == 0 && dy == 0)
                return;
            float t = std::max(0.f, std::min(2000.f, dx * s.bux + dy * s.buy)), qx, qy;
            appr2(s.bux * t, s.buy * t, dx, dy, 200.f * DT, qx, qy);
            if (qx == 0 && qy == 0)
                qx = 1;
            norm2(qx, qy, 1, s.bux, s.buy);
            return;
        }
        if (bmP != 4)
            return;
        const bool z = s.st == STAR;
        float w = 8, h = z ? 8 : ph(s), x = s.x - 4, y = z ? s.y - 10 : s.y - h, ax = bmX + s.bux * 12.f,
              ay = bmY + s.buy * 12.f, bx = bmX + s.bux * 2000.f, by = bmY + s.buy * 2000.f, nx = -s.buy * 2.f,
              ny = s.bux * 2.f;
        for (int k = -1; k <= 1; k++)
            if (lnHit(x, y, w, h, ax + nx * k, ay + ny * k, bx + nx * k, by + ny * k)) {
                die(s);
                return;
            }
    }
    // 碰到首领：被吸过去
    // 同一帧里被弹簧挪了位置以后，排在它后面的刺、圆刺按新位置判：od 是弹簧在房间实体里排第几。录下来的会动的刺不知道排第几，都判
    __attribute__((noinline, cold)) bool sprDie(const S &s, int od) const {
        const float hh = s.duck ? 4 : 9, ht = s.duck ? s.y - 6 : s.y - 11, hx = s.x - 4;
        for (auto &k : W.spikes)
            if (k.od > od || !k.od) {
                R r = spk(s, k);
                if (hit(hx, ht, 8, hh, r.x, r.y, r.w, r.h) && (k.dir == 0   ? (s.vy >= 0 && ht + hh <= r.y + 3)
                                                               : k.dir == 1 ? s.vy <= 0
                                                               : k.dir == 2 ? s.vx >= 0
                                                                            : s.vx <= 0))
                    return true;
            }
        for (size_t i = 0; i < W.spin.size(); i++)
            if ((i >= W.spOd.size() || W.spOd[i] > od) && std::fabs(W.spin[i].first - s.x) < 24 &&
                std::fabs(W.spin[i].second - s.y) < 32 && spOn(s, (int)i, s.igt) &&
                World::spinHit(W.spin[i].first, W.spin[i].second, hx, ht, 8, hh))
                return true;
        return aspHit(s, hx, ht, 8, hh) ||
               (W.osS ? osTrk(s, hx, ht, 8, hh) : W.trkHit(s.igt - 1 - s.t0 + W.trkOff, hx, ht, 8, hh));
    }
    // TempleFall：竖着每帧加 3.75、最多 320，横着往房间左沿 160 像素处靠；落地横速清零，等 60 帧再放人
    __attribute__((noinline, cold)) int tfUpd(S &s) const {
        s.face = 1;
        if (!s.og) {
            const float d = W.bl + 160 - s.x;
            s.vx = appr(s.vx, 54.000004f * (std::fabs(d) > 4 ? sgn(d) : 0), 325.f * DT);
            s.vy = appr(s.vy, 320.f, 225.f * DT);
        }
        if (!s.atN) {
            if (s.og) {
                s.vx = 0;
                s.scaleY = 0.7f;
                s.atN = 1;
            }
            return TFALL;
        }
        if (++s.atN > 60) {
            s.bhk = 1;
            return NORMAL;
        }
        return TFALL;
    }
    int attUpd(S &s) const {
        if (s.atN < 200)
            s.atN++;
        float ex = s.x + s.rx, ey = s.y + s.ry, dx = s.atx - ex, dy = s.aty - ey, l = std::sqrt(dx * dx + dy * dy),
              m = 200.f * DT;
        if (l <= 1.5f) {
            s.x = s.atx;
            s.y = s.aty;
            s.rx = s.ry = 0;
        } else {
            if (l <= m) {
                ex = s.atx;
                ey = s.aty;
            } else {
                ex += dx / l * m;
                ey += dy / l * m;
            }
            moveH(s, (float)((double)ex - (double)s.x - (double)s.rx), false);
            moveV(s, (float)((double)ey - (double)s.y - (double)s.ry), false);
        }
        return ATTRACT;
    }
    int boostUpd(S &s) const {
        auto &B = W.boost[s.bi < 0 ? 0 : s.bi];
        float tx = B.x + cur.fx * 3, ty = B.y + 2 + ph(s) / 2.f + cur.fy * 3, ex = (float)((double)s.x + (double)s.rx),
              ey = (float)((double)s.y + (double)s.ry), dx = tx - ex, dy = ty - ey, l = std::sqrt(dx * dx + dy * dy),
              m = 80.f * DT;
        if (l <= m || l == 0) {
            ex = tx;
            ey = ty;
        } else {
            ex += dx / l * m;
            ey += dy / l * m;
        }
        moveH(s, (float)((double)ex - (double)s.x - (double)s.rx), false);
        moveV(s, (float)((double)ey - (double)s.y - (double)s.ry), false);
        if (cur.xp || cur.zp || s.xb > 0 || s.zb > 0) {
            s.demo = s.zb > 0 || cur.zp;
            s.xb = s.zb = 0;
            cur.xp = cur.zp = false;
            return B.red ? RDASH : DASH;
        }
        if (++s.boN > 17)
            s.dead = true;
        return BOOST;  // 等满 0.25 秒自动冲出：不模拟
    }
    int rdashUpd(S &s) const {
        const In &in = cur;
        s.gbT = 0.05f;
        if (dashReady(s))
            return startDash(s);
        if (s.ddy == 0) {
            for (const R &r : jl(s))
                if (hit(s.x - 4, s.y - ph(s), 8, ph(s), r.x, r.y, r.w, r.h) && s.y - r.y <= 6)
                    moveVx(s, (int)(r.y - s.y));
            if (canUn(s) && jumpP(s) && s.grace > 0) {
                superJump(s);
                return NORMAL;
            }
        }
        if (swAng(s)) {
            if (jumpP(s) && canUn(s)) {
                if (wjc(s, 1)) {
                    superWall(s, -1);
                    return NORMAL;
                }
                if (wjc(s, -1)) {
                    superWall(s, 1);
                    return NORMAL;
                }
            }
        } else if (jumpP(s) && canUn(s)) {
            if (wjc(s, 1)) {
                if (s.face == 1 && in.gc && s.stam > 0 && !s.hold && !cbk(s, 3, 0, false))
                    climbJump(s);
                else
                    wallJump(s, -1);
                return NORMAL;
            }
            if (wjc(s, -1)) {
                if (s.face == -1 && in.gc && s.stam > 0 && !s.hold && !cbk(s, -3, 0, false))
                    climbJump(s);
                else
                    wallJump(s, 1);
                return NORMAL;
            }
        }
        return RDASH;
    }
    int squashUpd(S &s) const {
        const In &in = cur;
        s.vx = appr(s.vx, 0, 800.f * DT);
        s.vy = appr(s.vy, 0, 800.f * DT);
        if (jumpP(s)) {
            if (s.og)
                jump(s);
            else if (wjc(s, 1)) {
                if (s.face == 1 && in.gc && s.stam > 0 && !s.hold && !cbk(s, 3, 0, false))
                    climbJump(s);
                else
                    wallJump(s, -1);
            } else if (wjc(s, -1)) {
                if (s.face == -1 && in.gc && s.stam > 0 && !s.hold && !cbk(s, -3, 0, false))
                    climbJump(s);
                else
                    wallJump(s, 1);
            } else
                useJ(s);
            return NORMAL;
        }
        if (dashReady(s))
            return startDash(s);
        if (in.gc && climbChk(s, s.face, 0))
            return CLIMB;
        if (s.hsT > 0) {
            s.hsT -= DT;
            return SQUASH;
        }
        return NORMAL;
    }
    // 泡泡自己的计时（Booster.Update，排在人物后面）
    void boostUpdE(S &s) const {
        if (s.bop >= 0 && ((s.st != DASH && s.st != RDASH) || s.bopx)) {
            s.bcu[s.bop] = 0;
            s.brs[s.bop] = 1.f;
            s.bop = -1;
            s.bopx = false;
        }
        for (size_t i = 0; i < W.boost.size(); i++) {
            if (s.bcu[i] > 0)
                s.bcu[i] -= DT;
            if (s.brs[i] > 0)
                s.brs[i] -= DT;
        }
    }
    // 轨道块（ZipMover.Sequence）：踩上或抓住 → 0.1 秒 → 半秒加速冲到头 → 0.5 秒 → 2 秒慢慢回
    bool zRide(const S &s, int i) const {
        if (s.st == DREAM)
            return false;
        int h = ph(s);
        float w = W.zips[i].r.w, hh = W.zips[i].r.h;
        return s.st == CLIMB || s.st == SQUASH ? hit(s.x + s.face - 4, s.y - h, 8, h, s.z[i].x, s.z[i].y, w, hh)
               : s.ctd                         ? hit(s.x + s.ctd - 4, s.y - h, 8, h, s.z[i].x, s.z[i].y, w, hh)
                                               : hit(s.x - 4, s.y + 1 - h, 8, h, s.z[i].x, s.z[i].y, w, hh);
    }
    bool ride(const S &s, float X, float Y, float w, float hh) const {
        if (s.st == DREAM)
            return false;
        int h = ph(s);
        return s.st == CLIMB || s.st == SQUASH ? hit(s.x + s.face - 4, s.y - h, 8, h, X, Y, w, hh)
               : s.ctd                         ? hit(s.x + s.ctd - 4, s.y - h, 8, h, X, Y, w, hh)
                                               : hit(s.x - 4, s.y + 1 - h, 8, h, X, Y, w, hh);
    }
    bool solZ(const S &s, int x, int y, long long sk) const {
        int h = ph(s);
        return W.tile(x - 4, y - h, x + 4, y) || dyn(s, x - 4, y - h, 8, h, sk);
    }
    // 一块会动的实心走 (mx,my)：Solid.MoveHExact / MoveVExact
    void squish(S &s, int tx, int ty, long long sk) const {
        bool fl = false;
        auto fr = [&](int x, int y) {
            return !solZ(s, x, y, 0);
        };
        if (!s.duck && s.st != CLIMB) {
            fl = true;
            s.duck = true;
            if (fr(s.x, s.y))
                return;
            if (fr(tx, ty)) {
                s.x = tx;
                s.y = ty;
                return;
            }
        }
        for (int k = 0; k < 2; k++) {
            int bx = k ? tx : s.x, by = k ? ty : s.y;
            for (int i = 0; i <= 3; i++)
                for (int j = 0; j <= 5; j++) {
                    if (!i && !j)
                        continue;
                    for (int a = 1; a >= -1; a -= 2)
                        for (int b = 1; b >= -1; b -= 2)
                            if (fr(bx + i * a, by + j * b)) {
                                s.x = bx + i * a;
                                s.y = by + j * b;
                                if (fl && !sol(s, s.x, s.y, 11, sk))
                                    s.duck = false;
                                return;
                            }
                }
        }
        die(s);
    }
    void plat(S &s, int &X, int &Y, float w, float hh, float lx, float ly, long long sk, int mx, int my) const {
        if (W.glN)
            glPush(s, X, Y, w, hh, lx, ly, sk, mx, my, false);
        if (s.th && !s.hold)
            thPush(s, X, Y, w, hh, lx, ly, sk, mx, my);
        int h = ph(s);
        float ob = Y + hh, ot = Y, ol = X, orr = X + w;
        bool pr = ride(s, X, Y, w, hh);
        if (mx && cur.mx == sgn((float)mx) && sgn(s.vx) == sgn((float)mx) && !pr &&
            hit(s.x - 4, s.y - h, 8, h, X + mx, Y - 1, w, hh))
            moveV(s, 1.f, false);
        X += mx;
        Y += my;
        int m = 0;
        bool in = hit(s.x - 4, s.y - h, 8, h, X, Y, w, hh);
        if (!in && !pr)
            return;
        if (in)
            m = my ? (my <= 0 ? my - (int)(s.y - ot) : my - (int)(s.y - h - ob))
                   : (mx <= 0 ? mx - (int)(s.x + 4 - ol) : mx - (int)(s.x - 4 - orr));
        else
            m = my ? my : mx;
        int d = m > 0 ? 1 : -1, tx = s.x + (my ? 0 : m), ty = s.y + (my ? m : 0);
        while (m) {
            int nx = s.x + (my ? 0 : d), ny = s.y + (my ? d : 0);
            if (solZ(s, nx, ny, sk) || (my && d > 0 && jtD(s, s.x, s.y))) {
                if (my)
                    s.ry = 0;
                else
                    s.rx = 0;
                if (in) {
                    squish(s, tx, ty, sk);
                    if (s.dead)
                        return;
                }
                break;
            }
            s.x = nx;
            s.y = ny;
            m -= d;
        }
        setLift(s, lx, ly);
    }
    void zMove(S &s, int i, int mx, int my) const {
        auto &z = s.z[i];
        plat(s, z.x, z.y, W.zips[i].r.w, W.zips[i].r.h, z.lx, z.ly, 1 << (8 + i), mx, my);
    }
    // Kevin 块（CrushBlock.AttackSequence）：撞一下 → 0.4 秒 → 加速冲到撞墙 → 0.4 秒 → 慢慢回
    bool kFree(S &s, int i, int x, int y, bool brk) const {
        float w = W.kev[i].r.w, h = W.kev[i].r.h;
        if (W.tile(x, y, x + (int)w, y + (int)h))
            return false;
        for (size_t q = 0; q < W.dbk.size(); q++)
            if (!(s.dbx >> q & 1) && hit(x, y, w, h, W.dbk[q].r.x, W.dbk[q].r.y, W.dbk[q].r.w, W.dbk[q].r.h)) {
                if (brk) {
                    s.dbx |= 1 << q;
                    s.pfz = 1;
                } else
                    return false;
            }
        return !dyn(s, x, y, w, h, 1 << (16 + i));
    }
    void kevUpd(S &s) const {
        for (size_t i = 0; i < W.kev.size(); i++) {
            auto &k = s.k[i];
            if (!k.ph)
                continue;
            float w = W.kev[i].r.w, h = W.kev[i].r.h;
            int sk = 1 << (16 + i);
            if (k.ph == 9) {
                k.ph = 1;
                continue;
            }  // 被撞那一帧协程刚起步
            if (k.t > 0) {
                k.t -= DT;
                continue;
            }
            const bool chl = W.kev[i].chill;
            if (k.ph == 1) {
                k.can = !chl;
                k.ph = 2;
                k.sp = 0;
                k.slow = 0;
            }
            if (k.ph == 2) {
                if (chl && (k.slow || W.tile(k.x + k.dx * 256, k.y + k.dy * 256, k.x + k.dx * 256 + (int)w,
                                             k.y + k.dy * 256 + (int)h))) {
                    k.sp = appr(k.sp, 24.f, 500.f * DT * 0.25f);
                    k.slow = 1;
                } else
                    k.sp = appr(k.sp, 240.f, 500.f * DT);
                float a = k.sp * (k.dx ? k.dx : k.dy) * DT, L = a / DT;
                bool stop = false;
                float &rm = k.dx ? k.rx : k.ry;
                rm += a;
                int n = rnd(rm);
                if (n) {
                    rm -= n;
                    int d = n > 0 ? 1 : -1, g = 0;
                    bool bd = false;
                    for (; g < std::abs(n); g++) {
                        int nx = k.x + (k.dx ? d * (g + 1) : 0), ny = k.y + (k.dx ? 0 : d * (g + 1));
                        if (k.dx ? (nx < W.bl || nx + w > W.br) : ny < W.bt) {
                            bd = true;
                            break;
                        }
                        if (!kFree(s, i, nx, ny, true))
                            break;
                    }
                    if (g) {
                        plat(s, k.x, k.y, w, h, k.dx ? L : 0, k.dx ? 0 : L, sk, k.dx ? d * g : 0, k.dx ? 0 : d * g);
                        if (s.dead)
                            return;
                    }
                    if (g < std::abs(n)) {
                        stop = true;
                        if (!bd)
                            for (int q = 1; q <= 4 && stop; q++)
                                for (int e = 1; e >= -1; e -= 2) {
                                    int ox = k.dx ? d : q * e, oy = k.dx ? q * e : d;
                                    if (kFree(s, i, k.x + ox, k.y + oy, false)) {
                                        plat(s, k.x, k.y, w, h, k.dx ? L : 0, k.dx ? 0 : L, sk, k.dx ? 0 : ox,
                                             k.dx ? oy : 0);
                                        plat(s, k.x, k.y, w, h, k.dx ? L : 0, k.dx ? 0 : L, sk, k.dx ? ox : 0,
                                             k.dx ? 0 : oy);
                                        if (s.dead)
                                            return;
                                        stop = false;
                                        break;
                                    }
                                }
                    }
                }
                if (stop) {
                    for (size_t q = 0; q < W.flb.size(); q++)
                        if (s.F(q).ph != 9 &&
                            hit(k.x + k.dx, k.y + k.dy, w, h, s.F(q).x, s.F(q).y, W.flb[q].r.w, W.flb[q].r.h)) {
                            s.F(q).tr = true;
                            break;
                        }
                    k.dx = k.dy = 0;
                    k.t = 0.4f;
                    k.ph = chl ? 0 : 3;
                }
                continue;
            }
            if (k.ph == 3) {
                k.sp = 0;
                k.ph = 4;
                continue;
            }
            if (k.ph == 4) {
                k.sp = appr(k.sp, 60.f, 160.f * DT);
                float &rm = k.qx ? k.rx : k.ry;
                int &P = k.qx ? k.x : k.y;
                float F = k.qx ? k.fx : k.fy, ex = P + rm, to = appr(ex, F, k.sp * DT),
                      m = (float)((double)to - (double)P - (double)rm);
                rm += m;
                int n = rnd(rm);
                if (n) {
                    rm -= n;
                    plat(s, k.x, k.y, w, h, k.qx ? m / DT : 0, k.qx ? 0 : m / DT, sk, k.qx ? n : 0, k.qx ? 0 : n);
                    if (s.dead)
                        return;
                }
                if (P + rm == F) {
                    k.qx = k.qy = 0;
                    k.sp = 0;
                    k.t = 0.2f;
                    k.ph = 5;
                }
                continue;
            }
            if (k.ph == 5)
                k.ph = 0;
        }
    }
    // 箭头块（MoveBlock.Controller）
    bool mbFree(const S &s, int i, int x, int y) const {
        float w = W.mbs[i].r.w, h = W.mbs[i].r.h;
        return !W.tile(x, y, x + (int)w, y + (int)h) && !dyn(s, x, y, w, h, 1 << (3 + i));
    }
    void mbPlat(S &s, int i, float lx, float ly, int mx, int my) const {
        auto &b = s.mb[i];
        const R &r = W.mbs[i].r;
        if (mx || my)
            plat(s, b.x, b.y, r.w, r.h, lx, ly, 1 << (3 + i), mx, my);
        else if (ride(s, b.x, b.y, r.w, r.h))
            setLift(s, lx, ly);
    }
    bool mbColl(S &s, int i, bool hor, float mv, float &lx, float &ly) const {
        auto &b = s.mb[i];
        (hor ? lx : ly) = mv / DT;
        float &rm = hor ? b.rx : b.ry;
        rm += mv;
        int n = rnd(rm);
        if (!n)
            return false;
        rm -= n;
        int d = n > 0 ? 1 : -1, g = 0;
        bool col = false;
        for (; g < std::abs(n); g++)
            if (!mbFree(s, i, b.x + (hor ? d * (g + 1) : 0), b.y + (hor ? 0 : d * (g + 1)))) {
                col = true;
                break;
            }
        mbPlat(s, i, lx, ly, hor ? d * g : 0, hor ? 0 : d * g);
        return col;
    }
    bool mbCheck(S &s, int i, bool hor, float mv, float &lx, float &ly) const {
        if (mv == 0)
            return false;
        if (!mbColl(s, i, hor, mv, lx, ly))
            return false;
        auto &b = s.mb[i];
        int d = sgn(mv);
        for (int q = 1; q <= 3; q++)
            for (int e = 1; e >= -1; e -= 2) {
                int ox = hor ? d : q * e, oy = hor ? q * e : d;
                if (mbFree(s, i, b.x + ox, b.y + oy)) {
                    mbPlat(s, i, lx, ly, hor ? 0 : ox, hor ? oy : 0);
                    mbPlat(s, i, lx, ly, hor ? ox : 0, hor ? 0 : oy);
                    return false;
                }
            }
        return true;
    }
    void mbUpd(S &s) const {
        const float PI = 3.1415927f;
        for (size_t i = 0; i < W.mbs.size(); i++) {
            auto &b = s.mb[i];
            const auto &B = W.mbs[i];
            float home = B.dir == 0 ? PI : B.dir == 1 ? 0 : B.dir == 2 ? -PI / 2 : PI / 2;
            int as = B.dir == 1 || B.dir == 2 ? 1 : -1;
            bool hor = B.dir < 2;
            int h = ph(s);
            if (b.t > 0) {
                b.t -= DT;
                continue;
            }
            if (b.ph == 6)
                b.ph = 0;
            if (b.ph == 0) {
                if (b.tr || ride(s, b.x, b.y, B.r.w, B.r.h)) {
                    b.ph = 1;
                    b.t = 0.2f;
                    b.tr = false;
                }
                continue;
            }
            if (b.ph == 1) {
                b.ph = 2;
                b.sp = 0;
                b.an = b.ta = home;
                b.ct = 0.15f;
                b.cr = 0.1f;
                b.ns = 0.2f;
            }
            if (b.ph == 2) {
                if (B.steer) {
                    b.ta = home;
                    bool on = hor ? hit(s.x - 4, s.y - h, 8, h, b.x, b.y - 1, B.r.w, B.r.h)
                                  : s.st == CLIMB && hit(s.x - 4, s.y - h, 8, h, b.x - s.face, b.y, B.r.w, B.r.h);
                    if (on && b.ns > 0)
                        b.ns -= DT;
                    if (on) {
                        if (b.ns <= 0)
                            b.ta = home + PI / 4 * as * (hor ? cur.my : cur.mx);
                    } else
                        b.ns = 0.2f;
                }
                b.sp = appr(b.sp, B.fast ? 75.f : 60.f, 300.f * DT);
                b.an = appr(b.an, b.ta, PI * 16.f * DT);
                float vx = (float)std::cos((double)b.an) * b.sp, vy = (float)std::sin((double)b.an) * b.sp,
                      ex = vx * DT, ey = vy * DT, lx = 0, ly = 0;
                bool bl;
                if (hor) {
                    bl = mbCheck(s, i, true, ex, lx, ly);
                    if (s.dead)
                        return;
                    mbColl(s, i, false, ey, lx, ly);
                } else {
                    bl = mbCheck(s, i, false, ey, lx, ly);
                    if (s.dead)
                        return;
                    mbColl(s, i, true, ex, lx, ly);
                    if (B.dir == 3 && b.y > W.bb + 32)
                        bl = true;
                }
                if (s.dead)
                    return;
                bool brk = false;
                if (bl) {
                    b.cr = 0.1f;
                    if (!(b.ct > 0))
                        brk = true;
                    else
                        b.ct -= DT;
                } else if (b.cr > 0)
                    b.cr -= DT;
                else
                    b.ct = 0.15f;
                if (!brk && (b.x < W.bl || b.y < W.bt || b.x + B.r.w > W.br))
                    brk = true;
                if (brk) {
                    b.ph = 3;
                    b.sp = 0;
                    b.t = 0.2f;
                }
                continue;
            }
            if (b.ph == 3) {
                b.x = (int)B.r.x;
                b.y = (int)B.r.y;
                b.ph = 4;
                b.t = 2.2f;
                continue;
            }
            if (b.ph == 4) {
                if (hit(s.x - 4, s.y - h, 8, h, b.x, b.y, B.r.w, B.r.h) || !mbFree(s, (int)i, b.x, b.y))
                    continue;
                b.ph = 5;
                b.t = 0.2f;
                continue;
            }
            if (b.ph == 5) {
                b.ph = 6;
                b.t = 0.6f;
            }
        }
    }
    // 核心弹跳块（BounceBlock.Update）
    static void appr2(float x, float y, float tx, float ty, float m, float &ox, float &oy) {
        ox = x;
        oy = y;
        if (m == 0 || (x == tx && y == ty))
            return;
        float a = tx - x, b = ty - y, l = std::sqrt(a * a + b * b);
        if (l < m) {
            ox = tx;
            oy = ty;
            return;
        }
        float k = 1.f / l;
        a *= k;
        b *= k;
        ox = x + a * m;
        oy = y + b * m;
    }
    static void norm2(float x, float y, float len, float &ox, float &oy) {
        if (x == 0 && y == 0) {
            ox = oy = 0;
            return;
        }
        float k = 1.f / std::sqrt(x * x + y * y);
        ox = x * k * len;
        oy = y * k * len;
    }
    bool bbOn(const S &s, int i) const {
        auto &b = s.bb[i];
        const R &r = W.bbs[i].r;
        int h = ph(s);
        if (hit(s.x - 4, s.y - h, 8, h, b.x, b.y - 1, r.w, r.h) && !(s.vy < 0))
            return true;
        if (s.st != CLIMB)
            return false;
        return s.face == -1 ? hit(s.x - 4, s.y - h, 8, h, b.x + 1, b.y, r.w, r.h)
                            : hit(s.x - 4, s.y - h, 8, h, b.x - 1, b.y, r.w, r.h);
    }
    void bbMove(S &s, int i, float px, float py, float lx, float ly) const {
        auto &b = s.bb[i];
        const R &r = W.bbs[i].r;
        int sk = 1 << (i < 5 ? 3 + i : 15);
        b.lx = lx;
        b.ly = 0;
        {
            float m = (float)((double)px - (double)b.x - (double)b.rx);
            b.rx += m;
            int n = rnd(b.rx);
            if (n) {
                b.rx -= n;
                plat(s, b.x, b.y, r.w, r.h, b.lx, b.ly, sk, n, 0);
                if (s.dead)
                    return;
            }
        }
        b.ly = ly;
        {
            float m = (float)((double)py - (double)b.y - (double)b.ry);
            b.ry += m;
            int n = rnd(b.ry);
            if (n) {
                b.ry -= n;
                plat(s, b.x, b.y, r.w, r.h, b.lx, b.ly, sk, 0, n);
            }
        }
    }
    void bbUpd(S &s) const {
        for (size_t i = 0; i < W.bbs.size(); i++) {
            auto &b = s.bb[i];
            const R &r = W.bbs[i].r;
            float X = b.x + b.rx, Y = b.y + b.ry, nx, ny, lx, ly;
            b.lx = b.ly = 0;
            if (b.rf > 0)
                b.rf -= DT;
            int h = ph(s);
            float pcx = s.x, pcy = s.y - h / 2.f;
            auto dir = [&]() {
                if (b.ice) {
                    b.dx = 0;
                    b.dy = -1;
                } else
                    norm2(pcx - (b.x + r.w / 2), pcy - (b.y + r.h / 2), 1, b.dx, b.dy);
            };
            if (b.st == 0) {
                b.ice = W.bbs[i].ncm || !s.hot;
                b.ms = appr(b.ms, 100.f, 400.f * DT);
                appr2(X, Y, r.x, r.y, b.ms * DT, nx, ny);
                norm2(nx - X, ny - Y, b.ms, lx, ly);
                bbMove(s, (int)i, nx, ny, lx * 0.75f, ly);
                if (s.dead)
                    return;
                if (bbOn(s, (int)i)) {
                    b.ms = 80;
                    dir();
                    b.st = 1;
                }
            } else if (b.st == 1) {
                if (bbOn(s, (int)i))
                    dir();
                b.ms = appr(b.ms, b.ice ? 35.f : 40.f, 600.f * DT);
                float k = b.ice ? 0.333f : 1.f, q = b.ice ? 16.f : 10.f, tx = r.x - b.dx * q, ty = r.y - b.dy * q;
                appr2(X, Y, tx, ty, b.ms * k * DT, nx, ny);
                norm2(nx - X, ny - Y, b.ms * k, lx, ly);
                bbMove(s, (int)i, nx, ny, lx * 0.75f, ly);
                if (s.dead)
                    return;
                float ax = b.x + b.rx - tx, ay = b.y + b.ry - ty;
                if (ax * ax + ay * ay <= 2.f) {
                    if (b.ice) {
                        b.st = 4;
                        b.rt = 1.6f;
                    } else
                        b.st = 2;
                    b.ms = 0;
                }
            } else if (b.st == 2) {
                b.ms = appr(b.ms, 140.f, 800.f * DT);
                float tx = r.x + b.dx * 24.f, ty = r.y + b.dy * 24.f;
                appr2(X, Y, tx, ty, b.ms * DT, nx, ny);
                norm2(nx - X, ny - Y, std::min(b.ms * 3, 200.f), lx, ly);
                lx *= 0.75f;
                bbMove(s, (int)i, nx, ny, lx, ly);
                if (s.dead)
                    return;
                bool on = bbOn(s, (int)i);
                if ((b.x + b.rx == tx && b.y + b.ry == ty) || (!b.ice && !on)) {
                    b.st = 3;
                    b.ms = 0;
                    b.be = 0.05f;
                    if (on) {
                        setState(s, NORMAL);
                        s.vx = lx;
                        s.vy = ly;
                        s.grace = 0.1f;
                    }
                }
            } else if (b.st == 3) {
                b.be -= DT;
                if (b.be <= 0) {
                    b.st = 4;
                    b.rt = 1.6f;
                }
            } else {
                if (b.rt > 0) {
                    b.rt -= DT;
                    continue;
                }
                if (!hit(s.x - 4, s.y - h, 8, h, r.x, r.y, r.w, r.h)) {
                    b.x = (int)r.x;
                    b.y = (int)r.y;
                    b.ice = W.bbs[i].ncm || !s.hot;
                    b.st = 0;
                    b.rf = 0.35f;
                }
            }
        }
    }
    // 风（WindController.Update、Player.WindMove）
    bool noWind(const S &s) const {
        return s.jr || s.nwT > 0 || s.st == DASH || s.st == 4 || s.st == 10 || s.st == ATTRACT ||
               (s.st == DUM && s.atP != 1) || s.st == 13;
    }  // 弹射那一帧风还吹得动，之后不行
    void windY(S &s) const {
        if (s.wy == 0 || noWind(s))
            return;
        if (!(s.y > W.bt) || (!(s.vy < 0) && onGr(s, s.x, s.y)))
            return;
        float mv = s.wy * 0.1f * DT;
        if (s.st == CLIMB) {
            if (!(mv > 0) || !(s.cnm <= 0))
                return;
            mv *= 0.4f;
        }
        if (mv < 0)
            s.wmu = true;
        moveV(s, mv, false);
    }
    void windStep(S &s) const {
        if (!W.wtT.empty() && W.wts.empty()) {
            auto &q = W.wtT[std::min<size_t>(std::max(s.igt - s.t0 + W.wtOff, 0), W.wtT.size() - 1)];
            s.wto = q.first;
            s.wyt = q.second;
        }
        float d = 1000.f * DT;
        s.wx = appr(s.wx, s.wto, d);
        s.wy = appr(s.wy, s.wyt, d);
        if (s.wx != 0)
            windMoveX(s);
        windY(s);
        if (W.glN && (s.wx != 0 || s.wy != 0))
            glWind(s);
    }
    void crumUpd(S &s) const {
        int h = ph(s);
        for (size_t i = 0; i < W.crb.size(); i++) {
            auto &c = s.cb[i];
            const R &r = W.crb[i].r;
            bool top = hit(s.x - 4, s.y - h, 8, h, r.x, r.y - 1, r.w, r.h),
                 cl = s.st == CLIMB && hit(s.x - 4, s.y - h, 8, h, r.x - s.face, r.y, r.w, r.h);
            if (c.t > 0 && c.ph != 2) {
                c.t -= DT;
                continue;
            }
            if (c.ph == 0) {
                if (top) {
                    c.ph = 1;
                    c.n = 1;
                    c.t = 0.2f;
                } else if (cl) {
                    c.ph = 1;
                    c.n = 13;
                    c.t = 0.2f;
                }
                continue;
            }
            if (c.ph == 1) {
                int k = c.n % 10;
                if (k > 1) {
                    c.n--;
                    c.t = 0.2f;
                    continue;
                }
                c.ph = 2;
                c.t = 0.4f;
                if (!(c.n >= 10 || top)) {
                    c.ph = 4;
                    c.t = 2.f;
                }
                continue;
            }
            if (c.ph == 2) {
                c.t -= DT;
                if (!(c.t > 0 && (c.n >= 10 || top))) {
                    c.ph = 4;
                    c.t = 2.f;
                }
                continue;
            }
            if (c.ph == 4) {
                if (!hit(s.x - 4, s.y - h, 8, h, r.x, r.y, r.w, r.h)) {
                    c.ph = 0;
                    c.t = 0;
                }
            }
        }
    }
    void zipUpd(S &s) const {
        for (size_t i = 0; i < W.zips.size(); i++) {
            auto &z = s.z[i];
            const auto &Q = W.zips[i];
            if ((z.ph == 1 || z.ph == 3 || z.ph == 5) && z.t > 0) {
                z.t -= DT;
                continue;
            }
            if (z.ph == 0 || z.ph == 5) {
                z.ph = 0;
                if (zRide(s, i)) {
                    z.t = 0.1f;
                    z.ph = 1;
                }
                continue;
            }
            if (z.ph == 1 || z.ph == 3) {
                z.at = 0;
                z.ph++;
                continue;
            }
            bool go = z.ph == 2;
            z.at = appr(z.at, 1.f, (go ? 2.f : 0.5f) * DT);
            float p = 0.f - (float)std::cos((double)(1.5707964f * z.at)) + 1.f;
            float ax = go ? Q.r.x : Q.tx, ay = go ? Q.r.y : Q.ty, bx = go ? Q.tx : Q.r.x, by = go ? Q.ty : Q.r.y,
                  px = ax + (bx - ax) * p, py = ay + (by - ay) * p;
            z.ly = 0;
            {
                float m = (float)((double)px - (double)z.x - (double)z.rx);
                z.lx = m / DT;
                z.rx += m;
                int n = rnd(z.rx);
                if (n) {
                    z.rx -= n;
                    zMove(s, i, n, 0);
                    if (s.dead)
                        return;
                }
            }
            {
                float m = (float)((double)py - (double)z.y - (double)z.ry);
                z.ly = m / DT;
                z.ry += m;
                int n = rnd(z.ry);
                if (n) {
                    z.ry -= n;
                    zMove(s, i, 0, n);
                    if (s.dead)
                        return;
                }
            }
            if (z.at >= 1.f) {
                z.t = 0.5f;
                z.ph++;
            }
        }
    }
    void swOn(S &s, int i) const {
        s.swOn |= 1 << i;
        if (s.swOn == (1 << W.sw.size()) - 1)
            s.fin = true;
    }
    // 出房（Level.EnforceBounds）：旁边真有房间才换房。没有的话，上面能多飞 24 像素，下面掉过 4 像素才死
    void bounds(S &s) const {
        float cx = s.x, cy = s.y - ph(s) / 2.f;
        bool in = s.y - ph(s) >= W.bt && s.y < W.bb;
        const World::CM *c = nullptr;
        if (!W.cam.empty()) {
            c = &W.cam[std::min<size_t>(std::max(brow(s) + s.bsP, 0), W.cam.size() - 1)];
            if (c->m != 1)
                c = nullptr;
        }  // 首领战：不许跑出画面左右边（画面跟着人类那一遍）
        if (c && s.x - 4 < c->x) {
            s.x = c->x + 4;
            s.vx = 0;
        } else if (s.x - 4 < W.bl) {
            if (W.exitL && in && W.can(cx - 8, cy)) {
                s.exit = 2;
                return;
            }
            s.x = W.bl + 4;
            s.vx = 0;
        }
        if (s.th && !s.hold && s.x + 4 > W.br - 1)
            s.x = W.br - 1 - 4;
        else if (c && s.x + 4 > c->x + 320 && c->x + 320 < W.br - 4) {
            s.x = c->x + 316;
            s.vx = 0;
        } else if (s.x + 4 > W.br) {
            if (W.exitR && in && W.can(cx + 8, cy)) {
                s.exit = 1;
                return;
            }
            s.x = W.br - 4;
            s.vx = 0;
        }
        if (cy < W.bt) {
            if (W.exitU && W.can(s.x, cy - 12)) {
                s.exit = 3;
                return;
            }
            if (s.y - ph(s) < W.bt - 24) {
                s.y = W.bt - 24 + ph(s);
                s.vy = 0;
            }
        }
        if (s.y > W.bb && W.exitD && W.can(s.x, s.y - ph(s) / 2.f + 12)) {
            if (!sol(s, s.x, s.y + 4))
                s.exit = 4;
        } else if (s.y - ph(s) > W.bb + 4)
            die(s);
    }
    // ---- Theo
    bool thGr(const S &s, float x, float y) const {
        if (thSol(s, x, y + 1))
            return true;
        for (const R &r : jl(s))
            if (!hit(x - 4, y - 10, 8, 10, r.x, r.y, r.w, r.h) && hit(x - 4, y - 9, 8, 10, r.x, r.y, r.w, r.h))
                return true;
        return false;
    }
    bool thMH(S &s, int n) const {
        int d = n > 0 ? 1 : -1;
        while (n) {
            if (thSol(s, s.tx + d, s.ty)) {
                s.trx = 0;
                return true;
            }
            s.tx += d;
            n -= d;
        }
        return false;
    }
    bool thMV(S &s, int n) const {
        int d = n > 0 ? 1 : -1;
        while (n) {
            if (thSol(s, s.tx, s.ty + d) || (d > 0 && !thSol(s, s.tx, s.ty + d) && thJt(s))) {
                s.try_ = 0;
                return true;
            }
            s.ty += d;
            n -= d;
        }
        return false;
    }
    bool thJt(const S &s) const {
        for (const R &r : jl(s))
            if (!hit(s.tx - 4, s.ty - 10, 8, 10, r.x, r.y, r.w, r.h) &&
                hit(s.tx - 4, s.ty - 9, 8, 10, r.x, r.y, r.w, r.h))
                return true;
        return false;
    }
    void theo(S &s) const {
        if (!s.hold && s.tx - 12 > W.br) {
            s.th = false;
            return;
        }  // 扔出右边界：RemoveSelf 到下一帧才真的没了，当帧人还出不去
        s.tclx = s.tcly = 0;
        if (s.tlT > 0) {
            s.tlT -= DT;
            if (s.tlT <= 0)
                s.tllx = s.tlly = 0;
        }
        if (s.tcT > 0)
            s.tcT -= DT;
        if (s.tgT > 0)
            s.tgT -= DT;
        if (s.hold)
            s.tplx = s.tply = 0;
        else {
            if (thGr(s, s.tx, s.ty)) {
                float t = !thGr(s, s.tx + 3, s.ty) ? 20.f : thGr(s, s.tx - 3, s.ty) ? 0.f : -20.f;
                s.tvx = appr(s.tvx, t, 800.f * DT);
                float lx = s.tllx, ly = s.tlly;
                if (lx == 0 && ly == 0 && (s.tplx != 0 || s.tply != 0)) {
                    s.tvx = s.tplx;
                    s.tvy = std::min(s.tply * 0.6f, 0.f);
                    s.tplx = s.tply = 0;
                    if (s.tvx != 0 && s.tvy == 0)
                        s.tvy = -60;
                    if (s.tvy < 0)
                        s.tnog = 0.15f;
                } else {
                    s.tplx = lx;
                    s.tply = ly;
                    if (ly < 0 && s.tvy < 0)
                        s.tvy = 0;
                }
            } else if (s.tgT <= 0) {
                float n = 800;
                if (std::fabs(s.tvy) <= 30)
                    n *= 0.5f;
                float n2 = 350;
                if (s.tvy < 0)
                    n2 *= 0.5f;
                s.tvx = appr(s.tvx, 0, n2 * DT);
                if (s.tnog > 0)
                    s.tnog -= DT;
                else
                    s.tvy = appr(s.tvy, 200.f, n * DT);
            }
            s.tpx = s.tx + s.trx;
            s.tpy = s.ty + s.try_;
            {
                s.trx += s.tvx * DT;
                int n = rnd(s.trx);
                if (n) {
                    s.trx -= n;
                    if (thMH(s, n)) {
                        thDsw(s, sgn(s.tvx), 0);
                        s.tvx *= -0.4f;
                    }
                }
            }
            {
                s.try_ += s.tvy * DT;
                int n = rnd(s.try_);
                if (n) {
                    s.try_ -= n;
                    int by = (int)s.ty;
                    (void)by;
                    if (thMV(s, n)) {
                        uint8_t d0 = s.dsp;
                        thDsw(s, 0, sgn(s.tvy));
                        bool onSwap = s.dsp != d0;
                        if (s.tvy > 0)
                            for (size_t i = 0; i < W.sbs.size(); i++)
                                onSwap |= hit(s.tx - 4, s.ty + 1 - 10, 8, 10, s.sb[i].x, s.sb[i].y, W.sbs[i].r.w,
                                              W.sbs[i].r.h);
                        if (s.tvy > 140 && !onSwap)
                            s.tvy *= -0.6f;
                        else
                            s.tvy = 0;
                    }
                }
            }
            if (s.tx > W.br) {
                s.trx += 32.f * DT;
                int n = rnd(s.trx);
                if (n) {
                    s.trx -= n;
                    thMH(s, n);
                }
            } else if (s.tx - 4 < W.bl) {
                s.tx = W.bl + 4;
                s.tvx *= -0.4f;
            } else if (s.ty - 10 < W.bt - 4) {
                s.ty = W.bt + 4 + 10;
                s.tvy = 0;
            } else if (s.ty - 10 > W.bb) {
                die(s);
                return;
            }
            if (s.tx < W.bl + 10) {
                s.trx += 32.f * DT;
                int n = rnd(s.trx);
                if (n) {
                    s.trx -= n;
                    thMH(s, n);
                }
            }
            for (size_t i = 0; i < W.gates.size(); i++)
                if (s.g[i].h > 0 && hit(s.tx - 4, s.ty - 10, 8, 10, W.gates[i].x, W.gates[i].y,
                                        W.gates[i].type == 2 ? 16 : 8, s.g[i].h)) {
                    float h = s.g[i].h;
                    s.g[i].h = 0;
                    s.trx += sgn(s.x - s.tx) * 32.f * DT;
                    int n = rnd(s.trx);
                    if (n) {
                        s.trx -= n;
                        thMH(s, n);
                    }
                    s.g[i].h = h;
                    break;
                }
        }
        for (auto &p : W.springs) {
            if (s.hold)
                break;
            if (p.o == 0) {
                if (hit(s.tx - 4, s.ty - 10, 8, 10, p.x - 8, p.y - 6, 16, 6) && s.tvy >= 0) {
                    s.tvx *= 0.5f;
                    s.tvy = -160;
                    s.tnog = 0.15f;
                }
            } else {
                float lx = p.o == 1 ? p.x : p.x - 6;
                if (hit(s.tx - 4, s.ty - 10, 8, 10, lx, p.y - 8, 6, 16)) {
                    if (p.o == 1 ? s.tvx <= 0 : s.tvx >= 0) {
                        float ey = (float)((double)s.ty + (double)s.try_), to = appr(ey, p.y + 5.f, 4.f);
                        s.try_ += (float)((double)to - (double)s.ty - (double)s.try_);
                        int n = rnd(s.try_);
                        if (n) {
                            s.try_ -= n;
                            thMV(s, n);
                        }
                        s.tvx = p.o == 1 ? 220.f : -220.f;
                        s.tvy = -80;
                        s.tnog = 0.1f;
                    }
                }
            }
        }
        if (W.skS)
            skTheo(s);
        else if (!W.skT.empty())
            thSeek(s);
        for (size_t i = 0; i < W.sw.size(); i++)
            if (!(s.swOn >> i & 1) && hit(s.tx - 4, s.ty - 10, 8, 10, W.sw[i].first - 10, W.sw[i].second - 10, 20, 20))
                swOn(s, i);
        if (!s.hold && s.tvx * s.tvx + s.tvy * s.tvy < 1e-4f && s.tclx == 0 && s.tcly == 0 && s.tllx == 0 &&
            s.tlly == 0 && std::fabs(s.tpx - s.tx - s.trx) + std::fabs(s.tpy - s.ty - s.try_) < 0.01f &&
            thGr(s, s.tx, s.ty))
            for (size_t i = 0; i < W.spin.size(); i++)
                if (auto &p = W.spin[i]; World::spinHit(p.first, p.second, s.tx - 4, s.ty - 10, 8, 10) &&
                                         spOn(s, (int)i, s.igt) && std::fabs(p.first - s.x) < 128 &&
                                         std::fabs(p.second - s.y) < 128) {
                    int n = sgn(s.tx - p.first);
                    if (!n)
                        n = 1;
                    s.tvx = n * 120.f;
                    s.tvy = -30;
                    break;
                }  // 弹过一次就有速度了，后面的刺不再管
    }
    // ---- 手里的东西（西奥、水母共用）：Player.NormalUpdate 里 Holding != null 那一段，UpdateCarry，Throw / Drop
    void dropHeld(S &s, float fx) const {
        if (!s.hold)
            return;
        if (s.gh >= 0)
            glRel(s, fx);
        else
            release(s, fx);
    }
    void holdUpd(S &s) const {
        const In &in = cur;
        if (!in.gc && s.minHold <= 0) {
            if (in.my == 1)
                dropHeld(s, 0);
            else {
                dropHeld(s, s.face);
                s.vx += 80.f * -s.face;
            }
        }
        if (!s.duck && s.og && in.my == 1 && s.vy >= 0 && !s.hcd) {
            dropHeld(s, 0);
            s.duck = true;
            s.scaleY = 0.6f;
        } else if (s.og && s.duck && s.vy >= 0) {
            if (canUn(s))
                s.duck = false;
            else
                dropHeld(s, 0);
        } else if (s.og && in.my != 1 && s.hcd)
            s.hcd = false;
    }
    // 手里东西的高低跟着动作图走（PlayerSprite.CarryYOffset）：上升 -3，下落 -1，站着和跑按帧表，冲刺、蹲、正在抓起来是 0
    float carryY(S &s) const {
        static const int8_t RN[12] = {-1, 0, 0, 0, -3, -2, -1, 0, 0, 0, -3, -1},
                            ID[9] = {-1, -1, -1, 0, 0, 0, 0, 0, -1};
        if (s.ca == 1 || s.ca == 2) {
            s.caT += DT * (W.space ? 0.5f : 1.f);
            float d = s.ca == 1 ? 0.07f : 0.1f;
            if (s.caT >= d) {
                s.caT -= d;
                if (++s.caF >= (s.ca == 1 ? 12 : 9)) {
                    s.caF = 0;
                    if (s.ca == 1)
                        s.ca = 0;
                }
            }
        }  // 跑的那套放完要从头再放，站着的自己循环
        int8_t a = s.st == PICKUP || dba(s) || s.duck ? 5
                   : s.og                             ? (std::fabs(s.vx) <= 25.f && s.moveX == 0 ? 2 : 1)
                   : s.vy < 0                         ? 3
                                                      : 4;
        if (a != s.ca) {
            s.ca = a;
            s.caF = 0;
            s.caT = 0;
        }
        return a == 1 ? RN[s.caF] : a == 2 ? ID[s.caF] : a == 3 ? -3.f : a == 4 ? -1.f : 0.f;
    }
    RARE9 bool thWig(S &s, float zx, float zy, const R &p, long long sk) const {
        for (int k = 0; k < 2; k++)
            for (int i = 0; i <= 3; i++)
                for (int j = 0; j <= 3; j++) {
                    if (!i && !j)
                        continue;
                    for (int a = 1; a >= -1; a -= 2)
                        for (int b = 1; b >= -1; b -= 2) {
                            const float x = (k ? zx : s.tx) + i * a, y = (k ? zy : s.ty) + j * b;
                            if (thSol(s, x, y, sk) || hit(x - 4, y - 10, 8, 10, p.x, p.y, p.w, p.h))
                                continue;
                            s.tx = x;
                            s.ty = y;
                            return true;
                        }
                }
        return false;
    }  // 被挤住：三像素以内有空就挪过去（TrySquishWiggle），没有才碎
    // 平台走 (mx,my) 时带着、推着没被拿着的西奥走（竖速不是 0 时不算站在上面）
    void thPush(S &s, float X, float Y, float w, float hh, float lx, float ly, long long sk, int mx, int my) const {
        bool pr = s.tvy == 0 && hit(s.tx - 4, s.ty - 9, 8, 10, X, Y, w, hh),
             in = hit(s.tx - 4, s.ty - 10, 8, 10, X + mx, Y + my, w, hh);
        if (!in && !pr)
            return;
        int m = in   ? (my ? (my <= 0 ? my - (int)(s.ty - Y) : my - (int)(s.ty - 10 - (Y + hh)))
                           : (mx <= 0 ? mx - (int)(s.tx + 4 - X) : mx - (int)(s.tx - 4 - (X + w))))
                : my ? my
                     : mx,
            d = m > 0 ? 1 : -1;
        const float zx = s.tx + (my ? 0 : m), zy = s.ty + (my ? m : 0);
        while (m) {
            if (thSol(s, s.tx + (my ? 0 : d), s.ty + (my ? d : 0), sk) || (my && d > 0 && thJt(s))) {
                (my ? s.try_ : s.trx) = 0;
                if (in && !thWig(s, zx, zy, {X + mx, Y + my, w, hh}, sk))
                    die(s);
                break;
            }
            (my ? s.ty : s.tx) += d;
            m -= d;
        }
        s.tclx = lx;
        s.tcly = ly;
        if (lx != 0 || ly != 0) {
            s.tllx = lx;
            s.tlly = ly;
            s.tlT = 0.1f;
        }
    }
    // 追踪怪碰到西奥（Seeker.OnHoldable）：抱着时被冲过来的怪撞掉，横 160 竖 -50，人不受力；没抱着又在动就被弹开
    void thSeek(S &s) const {
        if (s.tsw > 0)
            s.tsw -= DT;
        auto &Q = W.skT[std::min<size_t>(std::max(s.igt - 1 - s.t0 + W.skOff, 0), W.skT.size() - 1)];
        auto on = [&](size_t i) {
            auto &q = Q[i];
            return q.on && hit(s.tx - 4, s.ty - 10, 8, 10, q.x - 6, q.y - 2, 12, 8);
        };
        for (size_t i = 0; i < Q.size() && i < 8; i++) {
            auto &q = Q[i];
            if (!on(i))
                continue;
            if (q.st != 6 && !s.hold && (s.tvx != 0 || s.tvy != 0) && s.thk != (int)i + 1) {
                float dx = s.tx - q.x, dy = s.ty - 5 - q.y, l = std::sqrt(dx * dx + dy * dy);
                if (l > 0) {
                    float k = 1.f / l;
                    dx *= k;
                    dy *= k;
                }
                s.tvx = dx * 120.f;
                s.tvy = dy * 120.f;
            } else if ((q.st == 3 || q.st == 5) && s.hold && s.gh < 0 && !s.thk && !W.skD.empty()) {
                s.tsw = 0.1f;
                s.thk = (int8_t)(i + 1);
                auto &D = W.skD[std::min<size_t>(std::max(s.igt - 1 - s.t0 + W.skOff, 0), W.skD.size() - 1)];
                release(s, 0.8f * (i < D.size() ? D[i] : 0));
                s.tvy = -0.25f * 200.f;
                s.tnog = 0.1f;
            }
        }
        if (s.thk && s.tsw <= 0 && !(s.thk <= (int)Q.size() && on(s.thk - 1)))
            s.thk = 0;
    }
    // ---- 冲刺开关（DashSwitch）：冲进去、西奥砸进去、抱着东西踩上去，都会一下缩进去 8 像素，踩着的跟着；空手踩着慢慢陷 2 像素
    void dswPress(S &s, int i, bool upd = false) const {
        auto &B = W.dsw[i];
        int o = s.dsm >> (2 * i) & 3, X = (int)B.r.x, Y = (int)B.r.y + o, mx = 8 * B.dx, my = B.dy ? 8 * B.dy - o : 0;
        s.dsp |= 1 << i;
        s.dsm &= ~(3 << (2 * i));
        if (s.dsi == (int)i) {
            s.dsi = -1;
            s.dso = s.dsv = 0;
        }
        plat(s, X, Y, B.r.w, B.r.h, mx / DT, my / DT, 0, mx, my);
        if (W.gtOn)
            swGate(s, i, upd);
    }
    void dswUpd(S &s) const {
        int h = ph(s);
        for (size_t i = 0; i < W.dsw.size(); i++) {
            auto &B = W.dsw[i];
            if (B.dy <= 0 || (s.dsp >> i & 1))
                continue;
            int o = s.dsm >> (2 * i) & 3;
            bool on = hit(s.x - 4, s.y - h, 8, h, B.r.x, B.r.y + o - 1, B.r.w, B.r.h);
            if (on && s.hold) {
                dswPress(s, i, true);
                if (s.dead)
                    return;
                continue;
            }
            if (!on && s.dsi != (int)i)
                continue;
            if (s.dsi != (int)i) {
                s.dsi = (int8_t)i;
                s.dso = (float)o;
                s.dsv = 0;
            }
            if (on)
                s.dsv = appr(std::max(s.dsv, 0.f), 70.f, 200.f * DT);
            else
                s.dsv = appr(std::min(s.dsv, 0.f), -150.f, 200.f * DT);
            float t = appr(B.r.y + s.dso, B.r.y + (on ? 2.f : 0.f), nf(std::fabs(s.dsv) * DT)) - B.r.y,
                  ly = (t - s.dso) / DT; /* 加上开关的高度再算：游戏里存的是绝对位置，末几位跟着变 */
            s.dso = t;
            int n = o + rnd(t - o);
            if (n != o) {
                int X = (int)B.r.x, Y = (int)B.r.y + o;
                s.dsp |= 1 << i;
                plat(s, X, Y, B.r.w, B.r.h, 0, ly, 0, 0, n - o);
                s.dsp &= ~(1 << i);
                s.dsm = (s.dsm & ~(3 << (2 * i))) | n << (2 * i);
                if (s.dead)
                    return;
            }
            if (!on && t == 0)
                s.dsi = -1;
        }
    }
    void thDsw(S &s, int dx, int dy) const {
        if (W.dsw.empty())
            return;
        float x = s.tx + dx - 4, y = s.ty + dy - 10;
        if (W.tile((int)x, (int)y, (int)x + 8, (int)y + 10))
            return;
        for (size_t i = 0; i < W.dsw.size(); i++)
            if (!(s.dsp >> i & 1) && W.dsw[i].dx == dx && W.dsw[i].dy == dy &&
                hit(x, y, 8, 10, W.dsw[i].r.x, W.dsw[i].r.y + (s.dsm >> (2 * i) & 3), W.dsw[i].r.w, W.dsw[i].r.h)) {
                dswPress(s, i);
                return;
            }
    }  // 西奥砸到开关
    // ---- 水母（Glider）。碰撞框和西奥一样大（8x10），抓取框 20x22；拿着时位置记在 tx、ty，松手才写回 gl
    bool glPick(S &s) const {
        int h = ph(s);
        for (int i = 0; i < W.glN; i++) {
            auto &g = s.gl[i];
            if ((g.ph != 1 && g.ph != 3) || g.cT > 0 || !hit(s.x - 4, s.y - h, 8, h, g.x - 10, g.y - 16, 20, 22))
                continue;
            g.ph = 2;
            g.vx = g.vy = 0;
            g.fT = 0.5f;
            s.tx = g.x;
            s.ty = g.y;
            s.gh = i;
            s.hold = true;
            s.duck = false;
            s.minHold = 0.35f;
            return true;
        }
        return false;
    }
    void glRel(S &s, float fx)
        const {  // Holdable.Release + Glider.OnRelease：扔出去横 100 竖 -40，放下是 0；卡在墙里先横着找空位再往下挪
        auto &g = s.gl[s.gh];
        g.x = s.tx;
        g.y = s.ty;
        if (thSol(s, g.x, g.y)) {
            if (fx != 0) {
                bool ok = false;
                int n = sgn(fx), k = 0;
                while (!ok && k++ < 10)
                    if (!thSol(s, g.x + n * k, g.y))
                        ok = true;
                if (ok)
                    g.x += n * k;
            }
            int gd = 0;
            while (thSol(s, g.x, g.y) && gd++ < 400)
                g.y += 1;
        }
        g.gT = 0.1f;
        g.cT = 0.3f;
        g.vx = fx * 100.f;
        g.vy = fx != 0 ? -0.4f * 100.f : 0.f;
        g.ph = 1;
        s.hold = false;
        s.gh = -1;
    }
    void glBoost(S &s) const {  // 抓起来那一刻：0.55 秒内冲过、大跳过，竖速补上去（PickupCoroutine 末尾）
        if (s.datk == 0)
            s.gbT = 0;
        if (s.gbT > 0 && s.gby < 0) {
            s.gbT = 0;
            s.vy = std::min(s.vy, -240.f * std::fabs(s.gby));
        } else if (s.vy < 0)
            s.vy = std::min(s.vy, -105.f);
        if (s.og && cur.my == 1)
            s.hcd = true;
    }
    bool glJt(const S &s, float x, float y) const {
        for (const R &r : jl(s))
            if (!hit(x - 4, y - 10, 8, 10, r.x, r.y, r.w, r.h) && hit(x - 4, y - 9, 8, 10, r.x, r.y, r.w, r.h))
                return true;
        return false;
    }
    bool glGr(const S &s, float x, float y) const { return thSol(s, x, y + 1) || glJt(s, x, y); }
    bool glHx(S &s, S::GL &g, int n, long long sk = 0) const {
        int d = n > 0 ? 1 : -1;
        while (n) {
            if (thSol(s, g.x + d, g.y, sk)) {
                g.rx = 0;
                return true;
            }
            g.x += d;
            n -= d;
        }
        return false;
    }
    bool glVx(S &s, S::GL &g, int n, long long sk = 0) const {
        int d = n > 0 ? 1 : -1;
        while (n) {
            if (thSol(s, g.x, g.y + d, sk) || (d > 0 && glJt(s, g.x, g.y))) {
                g.ry = 0;
                return true;
            }
            g.y += d;
            n -= d;
        }
        return false;
    }
    bool glMH(S &s, S::GL &g, float m) const {
        g.rx += m;
        int n = rnd(g.rx);
        if (!n)
            return false;
        g.rx -= n;
        return glHx(s, g, n);
    }
    bool glMV(S &s, S::GL &g, float m) const {
        g.ry += m;
        int n = rnd(g.ry);
        if (!n)
            return false;
        g.ry -= n;
        return glVx(s, g, n);
    }
    static void glCV(S::GL &g) {
        if (g.vy < 0)
            g.vy *= -0.5f;
        else
            g.vy = 0;
    }
    void glUpd(S &s) const {
        for (int i = 0; i < W.glN; i++) {
            auto &g = s.gl[i];
            if (!g.ph)
                continue;
            if (g.cT > 0)
                g.cT -= DT;
            if (g.gT > 0)
                g.gT -= DT;
            g.cx = g.cy = 0;
            if (g.lT > 0) {
                g.lT -= DT;
                if (g.lT <= 0)
                    g.lx = g.ly = 0;
            }
            if (g.ph == 2) {
                g.px = g.py = 0;
                for (auto &r : W.sbar)
                    if (hit(s.tx - 4, s.ty - 10, 8, 10, r.x, r.y, r.w, r.h)) {
                        dropHeld(s, 0);
                        g.ph = 0;
                        break;
                    }
                continue;
            }  // 带着水母碰到隐形屏障：水母碎掉，手里空了
            {
                bool brk = false;
                for (auto &r : W.sbar)
                    brk |= hit(g.x - 4, g.y - 10, 8, 10, r.x, r.y, r.w, r.h);
                if (brk) {
                    g.ph = 0;
                    continue;
                }
            }
            if (g.ph == 3) {
                g.bc += (float)(6.2831854820251465 * (double)0.3f * (double)DT);
                g.x = g.px;
                g.y = g.py + (float)std::sin((double)g.bc);
                continue;
            }  // 泡泡里：原地上下 1 像素，起点借 px、py 存
            if (g.fT > 0)
                g.fT -= DT;
            if (glGr(s, g.x, g.y)) {
                float t = !glGr(s, g.x + 3, g.y) ? 20.f : glGr(s, g.x - 3, g.y) ? 0.f : -20.f;
                g.vx = appr(g.vx, t, 800.f * DT);
                float lx = g.lx, ly = g.ly;
                if (lx == 0 && ly == 0 && (g.px != 0 || g.py != 0)) {
                    g.vx = g.px;
                    g.vy = std::min(g.py * 0.6f, 0.f);
                    g.px = g.py = 0;
                    if (g.vx != 0 && g.vy == 0)
                        g.vy = -60;
                    if (g.vy < 0)
                        g.nT = 0.15f;
                } else {
                    g.px = lx;
                    g.py = ly;
                    if (ly < 0 && g.vy < 0)
                        g.vy = 0;
                }
            } else if (g.gT <= 0) {
                float a = 200.f;
                if (g.vy >= -30.f)
                    a *= 0.5f;
                g.vx = appr(g.vx, 0, (g.vy < 0 ? 40.f : g.fT > 0 ? 10.f : 40.f) * DT);
                if (g.nT > 0)
                    g.nT -= DT;
                else
                    g.vy = appr(g.vy, (W.dynW ? s.wy : W.wind) < 0 ? 0.f : 30.f, a * DT);
            }
            if (glMH(s, g, g.vx * DT))
                g.vx *= -1.f;
            if (glMV(s, g, g.vy * DT))
                glCV(g);
            if (g.x - 4 < W.bl) {
                g.x = W.bl + 4;
                g.vx *= -1.f;
            } else if (g.x + 4 > W.br) {
                g.x = W.br - 4;
                g.vx *= -1.f;
            }
            if (g.y - 10 < W.bt) {
                g.y = W.bt + 10;
                glCV(g);
            } else if (g.y - 10 > W.bb + 16) {
                g.ph = 0;
                continue;
            }
            for (auto &p0 : W.springs) {
                Spr p = p0;
                if (p.at) {
                    Spike q{{p.x, p.y, 0, 0}, 0, p.at};
                    R r = spk(s, q);
                    p.x = r.x;
                    p.y = r.y;
                }
                if (p.o == 0) {
                    if (hit(g.x - 4, g.y - 10, 8, 10, p.x - 8, p.y - 6, 16, 6) && g.vy >= 0) {
                        g.vx *= 0.5f;
                        g.vy = -160;
                        g.nT = 0.15f;
                        if (p0.at >= 200)
                            fgTrig(s, p0);
                    }
                    continue;
                }
                if (!hit(g.x - 4, g.y - 10, 8, 10, p.o == 1 ? p.x : p.x - 6, p.y - 8, 6, 16) ||
                    (p.o == 1 ? g.vx > 0 : g.vx < 0))
                    continue;
                float ey = (float)((double)g.y + (double)g.ry), to = appr(ey, p.y + 5.f, 4.f);
                glMV(s, g, (float)((double)to - (double)g.y - (double)g.ry));
                g.vx = p.o == 1 ? 160.f : -160.f;
                g.vy = -80;
                g.nT = 0.1f;
                if (p0.at >= 200)
                    fgTrig(s, p0);
            }
            for (size_t k = 0; k < W.sw.size(); k++)
                if (!(s.swOn >> k & 1) &&
                    hit(g.x - 4, g.y - 10, 8, 10, W.sw[k].first - 10, W.sw[k].second - 10, 20, 20))
                    swOn(s, k);
        }
    }
    bool glOn(const S &s, float X, float Y, float w, float hh, bool jt) const {
        for (int i = 0; i < W.glN; i++) {
            auto &g = s.gl[i];
            if ((g.ph == 1 || g.ph == 3) && hit(g.x - 4, g.y - 9, 8, 10, X, Y, w, hh) &&
                !(jt && hit(g.x - 4, g.y - 10, 8, 10, X, Y, w, hh)))
                return true;
        }
        return false;
    }  // 有没有水母压在上面（HasRider 也算它）
    void glWind(S &s) const {
        for (int i = 0; i < W.glN; i++) {
            auto &g = s.gl[i];
            if (g.ph != 1)
                continue;
            if (s.wx != 0)
                glMH(s, g, s.wx * 0.1f * DT * 0.5f);
            if (s.wy != 0)
                glMV(s, g, s.wy * 0.1f * DT);
        }
    }
    // 平台走 (mx,my) 时带着、推着没被拿着的水母走。X、Y 是走之前的位置；jt：单向平台
    void glPush(S &s, float X, float Y, float w, float hh, float lx, float ly, long long sk, int mx, int my,
                bool jt) const {
        for (int i = 0; i < W.glN; i++) {
            auto &g = s.gl[i];
            if (g.ph != 1)
                continue;
            bool now = hit(g.x - 4, g.y - 10, 8, 10, X, Y, w, hh),
                 pr = hit(g.x - 4, g.y - 9, 8, 10, X, Y, w, hh) && !(jt && now),
                 in = hit(g.x - 4, g.y - 10, 8, 10, X + mx, Y + my, w, hh) && (!jt || (my < 0 && !now && !pr));
            if (!in && !pr)
                continue;
            int m = my ? my : mx;
            if (in)
                m = jt   ? (int)(Y + my - g.y)
                    : my ? (my <= 0 ? my - (int)(g.y - Y) : my - (int)(g.y - 10 - (Y + hh)))
                         : (mx <= 0 ? mx - (int)(g.x + 4 - X) : mx - (int)(g.x - 4 - (X + w)));
            if (my ? glVx(s, g, m, sk) : glHx(s, g, m, sk)) {
                if (in && !jt) {
                    g.ph = 0;
                    continue;
                }
            }
            if (jt && !my)
                continue;
            g.cx = lx;
            g.cy = ly;
            if (lx != 0 || ly != 0) {
                g.lx = lx;
                g.ly = ly;
                g.lT = 0.16f;
            }
        }
    }
    // ---- 门、交换块
    bool nearT(const S &s, int i) const {
        if (!s.th || s.tx > W.gates[i].x + 10)
            return true;
        float dx = W.gates[i].x + 4 - s.tx, dy = W.gates[i].y + W.gates[i].h / 2 - (s.ty - 5);
        return dx * dx + dy * dy < (s.g[i].open ? 6400.f : 4096.f);
    }
    void gates(S &s) const {
        for (size_t i = 0; i < W.gates.size(); i++) {
            auto &g = s.g[i];
            if (W.gates[i].type > 2) {
                gtUpd(s, (int)i);
                if (s.dead)
                    return;
                continue;
            }
            if (W.gates[i].type == 1) {
                if (g.open)
                    continue;
                if (g.t > 0) {
                    g.t -= DT;
                    continue;
                }
                if (g.ph == 0) {
                    if (s.fin) {
                        g.t = 0.5f;
                        g.ph = 1;
                    }
                } else if (g.ph == 1) {
                    g.t = 0.2f;
                    g.ph = 2;
                } else {
                    g.open = true;
                    g.h = 0;
                }
            } else {
                if (g.hw > 0)
                    g.hw -= DT;
                else if (!g.lock) {
                    if (g.open && !nearT(s, i)) {
                        g.hw = 0.2f;
                        g.dv = 300;
                        g.dh = 4;
                        g.h = W.gates[i].h;
                        g.open = false;
                        int h = ph(s);
                        if (hit(s.x - 4, s.y - h, 8, h, W.gates[i].x + 8, W.gates[i].y, 16, g.h))
                            die(s);
                    } else if (!g.open && nearT(s, i)) {
                        g.hw = 0.2f;
                        g.dv = 200;
                        g.dh = g.h;
                        g.h = 0;
                        g.open = true;
                    }
                }
                float n = std::max(4.f, g.h);
                if (g.dh != n) {
                    g.lock = true;
                    g.dh = appr(g.dh, n, g.dv * DT);
                } else
                    g.lock = false;
            }
        }
    }
    void swapUpd(S &s) const {
        for (size_t q = 0; q < W.sbs.size(); q++) {
            auto &b = s.sb[q];
            auto &B = W.sbs[q];
            if (b.ret > 0) {
                b.ret -= DT;
                if (b.ret <= 0) {
                    b.t = 0;
                    b.v = 0;
                }
            }
            if (b.t == 1)
                b.v = appr(b.v, B.maxF, B.maxF / 0.2f * DT);
            else
                b.v = appr(b.v, B.maxB, B.maxB / 1.5f * DT);
            float o = b.lerp;
            b.lerp = appr(b.lerp, b.t, b.v * DT);
            b.lx = b.ly = 0;  // 台速每帧先清零（Platform.Update）
            if (b.lerp != o) {
                float k = b.t == 1 ? B.maxF : b.v, lx = (B.x1 - B.r.x) * k, ly = (B.y1 - B.r.y) * k;
                if (b.lerp < o) {
                    lx = -lx;
                    ly = -ly;
                }
                float px = B.r.x + (B.x1 - B.r.x) * b.lerp, py = B.r.y + (B.y1 - B.r.y) * b.lerp;
                b.lx = lx;
                {
                    float m = (float)((double)px - (double)b.x - (double)b.rx);
                    b.rx += m;
                    int n = rnd(b.rx);
                    if (n) {
                        b.rx -= n;
                        sbMove(s, (int)q, n, 0);
                        if (s.dead)
                            return;
                    }
                }
                b.ly = ly;
                {
                    float m = (float)((double)py - (double)b.y - (double)b.ry);
                    b.ry += m;
                    int n = rnd(b.ry);
                    if (n) {
                        b.ry -= n;
                        sbMove(s, (int)q, 0, n);
                        if (s.dead)
                            return;
                    }
                }
            }
            if (b.on && b.lerp >= 1)
                b.on = false;
        }
    }
    void sbMove(S &s, int q, int mx, int my) const {
        auto &b = s.sb[q];
        int h = ph(s), sk = 1 << (20 + q);
        float w = W.sbs[q].r.w, hh = W.sbs[q].r.h;
        float ob = b.y + hh, ot = b.y, ol = b.x, orr = b.x + w;
        bool pr = ride(s, b.x, b.y, w, hh);
        bool tr = s.th && !s.hold && s.tvy == 0 && hit(s.tx - 4, s.ty - 9, 8, 10, b.x, b.y, w, hh);
        if (mx && cur.mx == sgn((float)mx) && sgn(s.vx) == sgn((float)mx) && !pr &&
            hit(s.x - 4, s.y - h, 8, h, b.x + mx, b.y - 1, w, hh))
            moveV(s, 1.f, false);
        b.x += mx;
        b.y += my;
        if (hit(s.x - 4, s.y - h, 8, h, b.x, b.y, w, hh)) {
            bool z;
            int tx = s.x, ty = s.y;
            if (my) {
                int m = my <= 0 ? my - (int)(s.y - ot) : my - (int)(s.y - h - ob);
                ty += m;
                z = pushV(s, m, sk);
            } else {
                int m = mx <= 0 ? mx - (int)(s.x + 4 - ol) : mx - (int)(s.x - 4 - orr);
                tx += m;
                z = pushH(s, m, sk);
            }
            if (z) {
                squish(s, tx, ty, sk);
                if (s.dead)
                    return;
            }
            setLift(s, b.lx, b.ly);
        } else if (pr) {
            if (my)
                pushV(s, my, sk);
            else
                pushH(s, mx, sk);
            setLift(s, b.lx, b.ly);
        }
        if (s.th && !s.hold) {
            bool in = hit(s.tx - 4, s.ty - 10, 8, 10, b.x, b.y, w, hh);
            if (in || tr) {
                if (my) {
                    int m = in ? (my <= 0 ? my - (int)(s.ty - ot) : my - (int)(s.ty - 10 - ob)) : my;
                    int d = m > 0 ? 1 : -1;
                    while (m) {
                        if (thSol(s, s.tx, s.ty + d, sk)) {
                            s.try_ = 0;
                            if (in)
                                die(s);
                            break;
                        }
                        s.ty += d;
                        m -= d;
                    }
                } else {
                    int m = in ? (mx <= 0 ? mx - (int)(s.tx + 4 - ol) : mx - (int)(s.tx - 4 - orr)) : mx;
                    int d = m > 0 ? 1 : -1;
                    while (m) {
                        if (thSol(s, s.tx + d, s.ty, sk)) {
                            s.trx = 0;
                            if (in)
                                die(s);
                            break;
                        }
                        s.tx += d;
                        m -= d;
                    }
                }
                s.tclx = b.lx;
                s.tcly = b.ly;
                if (b.lx != 0 || b.ly != 0) {
                    s.tllx = b.lx;
                    s.tlly = b.ly;
                    s.tlT = 0.1f;
                }
            }
        }
    }
    bool pushV(S &s, int n, long long sk = 1) const {
        int d = n > 0 ? 1 : -1;
        while (n) {
            if (sol(s, s.x, s.y + d, ph(s), sk)) {
                s.ry = 0;
                return true;
            }
            s.y += d;
            n -= d;
        }
        return false;
    }
    bool pushH(S &s, int n, long long sk = 1) const {
        int d = n > 0 ? 1 : -1;
        while (n) {
            if (sol(s, s.x + d, s.y, ph(s), sk)) {
                s.rx = 0;
                return true;
            }
            s.x += d;
            n -= d;
        }
        return false;
    }
    // 一帧（含冻结帧）
    void sinkUpd(S &s) const {
        for (size_t i = 0; i < W.snk.size(); i++) {
            const R p{W.snk[i].x, (float)s.spy[i], W.snk[i].w, 5};
            int h = ph(s);
            bool ride = s.st != CLIMB && s.vy >= 0 && !hit(s.x - 4, s.y - h, 8, h, p.x, p.y, p.w, p.h) &&
                        hit(s.x - 4, s.y + 1 - h, 8, h, p.x, p.y, p.w, p.h);
            if (ride) {
                s.spt[i] = 0.1f;
                s.spv[i] = appr(s.spv[i], s.duck ? 60.f : 30.f, 400.f * DT);
            } else if (s.spt[i] > 0) {
                s.spt[i] -= DT;
                s.spv[i] = appr(s.spv[i], 45.f, 600.f * DT);
            } else
                s.spv[i] = appr(s.spv[i], -50.f, 400.f * DT);
            float mv = 0;
            if (s.spv[i] > 0)
                mv = s.spv[i] * DT;
            else if (s.spv[i] < 0 && s.spy[i] + s.spr[i] > W.snk[i].y) {
                float ex = s.spy[i] + s.spr[i], t = appr(ex, W.snk[i].y, -s.spv[i] * DT);
                mv = t - ex;
            }
            if (mv == 0)
                continue;
            s.spr[i] += mv;
            int n = rnd(s.spr[i]);
            if (n) {
                s.spr[i] -= n;
                if (n > 0) {
                    if (ride) {
                        moveVNo(s, n);
                        setLift(s, 0, mv / DT);
                    }
                } else {
                    if (ride) {
                        moveVNo(s, n);
                        setLift(s, 0, mv / DT);
                    } else if (hit(s.x - 4, s.y - h, 8, h, p.x, p.y + n, p.w, p.h) &&
                               !hit(s.x - 4, s.y - h, 8, h, p.x, p.y, p.w, p.h)) {
                        moveVNo(s, s.spy[i] + n - s.y);
                        setLift(s, 0, mv / DT);
                    }
                }
                s.spy[i] += n;
            }
        }
    }
    // 来回移动的平台（MovingPlatform.Update：先走补间，再算踩下去多少）
    void mpUpd(S &s) const {
        if (W.mpT.empty())
            return;
        const auto &B = W.mpT[std::min<size_t>(std::max(s.igt - s.t0 + W.mpOff, 0), W.mpT.size() - 1)];
        for (size_t i = 0; i < W.mps.size() && i < B.size(); i++) {
            auto &p = s.mp[i];
            float w = W.mps[i].w;
            int h = ph(s);
            auto ride = [&]() {
                return s.st != CLIMB && s.st != 9 && s.vy >= 0 && !hit(s.x - 4, s.y - h, 8, h, p.x, p.y, w, 5) &&
                       hit(s.x - 4, s.y + 1 - h, 8, h, p.x, p.y, w, 5);
            };
            float lx, ly;
            {
                float m = B[i].first - (p.x + p.rx);
                lx = m / DT;
                p.rx += m;
                int n = rnd(p.rx);
                if (n) {
                    p.rx -= n;
                    if (ride())
                        pushH(s, n, 0);
                    p.x += n;
                }
            }
            {
                float m = B[i].second + p.ay - (p.y + p.ry);
                ly = m / DT;
                p.ry += m;
                int n = rnd(p.ry);
                if (n) {
                    p.ry -= n;
                    if (ride()) {
                        moveVNo(s, n);
                        setLift(s, lx, ly);
                    } else if (n < 0 && hit(s.x - 4, s.y - h, 8, h, p.x, p.y + n, w, 5) &&
                               !hit(s.x - 4, s.y - h, 8, h, p.x, p.y, w, 5)) {
                        moveVNo(s, p.y + n - s.y);
                        setLift(s, lx, ly);
                    }
                    p.y += n;
                }
            }
            if (ride()) {
                p.st = 0.2f;
                p.ay = appr(p.ay, 3.f, 50.f * DT);
            } else if (p.st > 0) {
                p.st -= DT;
                p.ay = appr(p.ay, 3.f, 50.f * DT);
            } else
                p.ay = appr(p.ay, 0.f, 20.f * DT);
        }
    }
    // 会掉的块（FallingBlock.Sequence）
    void flUpd(S &s) const {
        for (size_t i = 0; i < W.flb.size(); i++) {
            auto &b = s.F(i);
            const auto &B = W.flb[i];
            if (b.ph >= 8)
                continue;
            int w = (int)B.r.w, hh = (int)B.r.h, h = ph(s);
            if (b.t > 0) {
                b.t -= DT;
                continue;
            }
            auto fall = [&]() {
                return B.cf ? ride(s, b.x, b.y, B.r.w, B.r.h) : hit(s.x - 4, s.y - h, 8, h, b.x, b.y - 1, B.r.w, B.r.h);
            };
            auto wait = [&]() {
                return b.tr || fall() ||
                       (B.cf && (hit(s.x - 4, s.y - h, 8, h, b.x - 1, b.y, B.r.w, B.r.h) ||
                                 hit(s.x - 4, s.y - h, 8, h, b.x + 1, b.y, B.r.w, B.r.h)));
            };
            auto blk = [&](int y, bool jt) {
                if (W.tile(b.x, y, b.x + w, y + hh) || dyn(s, b.x, y, w, hh, (long long)(i + 1) << 40))
                    return true;
                if (jt)
                    for (auto &r : W.jts)
                        if (hit(b.x, y, w, hh, r.x, r.y, r.w, r.h) && !hit(b.x, y - 1, w, hh, r.x, r.y, r.w, r.h))
                            return true;
                return false;
            };
            if (b.ph == 0) {
                if (!b.tr && !fall())
                    continue;
                b.ph = 1;
                b.t = 0.2f;
                continue;
            }
            if (b.ph == 1) {
                b.ph = 2;
                b.sp = 0.4f;
            } else if (b.ph == 2)
                b.sp -= DT;
            if (b.ph == 2) {
                if (b.sp > 0 && wait())
                    continue;
                b.ph = 3;
                b.sp = 0;
            }
            if (b.ph == 3) {
                b.sp = appr(b.sp, 160.f, 500.f * DT);
                float mv = b.sp * DT;
                b.ry += mv;
                int n = rnd(b.ry);
                if (n) {
                    b.ry -= n;
                    int g = 0;
                    bool col = false;
                    for (; g < n; g++)
                        if (blk(b.y + g + 1, true)) {
                            col = true;
                            break;
                        }
                    if (g) {
                        plat(s, b.x, b.y, B.r.w, B.r.h, 0, mv / DT, (long long)(i + 1) << 40, 0, g);
                        if (s.dead)
                            return;
                    }
                    if (col) {
                        b.ph = 4;
                        b.t = 0.2f;
                        continue;
                    }
                }
                if (b.y > W.bb + 16 || (b.y > W.bb - 1 && blk(b.y + 1, false)))
                    b.ph = 9;
                continue;
            }
            if (b.ph == 4) {
                b.ph = W.tile(b.x, b.y + 1, b.x + w, b.y + 1 + hh) ? 8 : 5;
                if (b.ph == 8)
                    continue;
            }
            if (b.ph == 5) {
                if (blk(b.y + 1, true)) {
                    b.t = 0.1f;
                    continue;
                }
                b.ph = 1;
                b.t = 0.2f;
            }
        }
    }
    // 按时间走的实心块
    void tsMv(S &s, int o, int n, bool pre) const {
        const auto &A = W.tsT[o], &B = W.tsT[n];
        struct Z {
            uint32_t &m;
            ~Z() { m = 0; }
        } z9{tsMk};
        tsMk = 0;
        tsNw = n;
        uint32_t dn = 0;  // dn：处理过的；处理完一块才让别的块看到它的新位置
        for (int ps = 0; ps < 2; ps++)
            for (size_t i = 0; i < W.tsK(); i++) {
                if ((dn >> i & 1) || B[i].pre != pre || (!B[i].on && !A[i].on))
                    continue;
                int X = A[i].x, Y = A[i].y, dx = B[i].x - X, dy = B[i].y - Y;
                float w = W.tsb[i].w, hh = A[i].h >= 0 ? A[i].h : W.tsb[i].h;
                if (!ps && !ride(s, X, Y, w, hh))
                    continue;
                tsMk = dn;
                dn |= 1u << i;  // 人踩着的先挪（FloatySpaceBlock.MoveToTarget）
                if (!A[i].on) {
                    int h = ph(s);
                    auto in = [&](int q) {
                        return hit(s.x - 4, s.y - q - h, 8, h, X, Y, w, hh);
                    };
                    if (in(0))
                        for (int q = 1; q <= 4; q++)
                            if (!in(q) && !solZ(s, s.x, s.y - q, 1LL << (48 + i))) {
                                s.y -= q;
                                break;
                            }
                }  // 磁带块刚变实压住人：往上挪最多 4 像素
                if ((!dx && !dy) || std::abs(dx) > 16 || std::abs(dy) > 16)
                    continue;
                float lx = B[i].ex / DT, ly = B[i].ey / DT;
                if ((W.tsDr >> i & 1) && s.st == DREAM) {
                    int h = ph(s);
                    if (hit(s.x - 4, s.y - h, 8, h, X, Y, w, hh)) {
                        s.x += dx;
                        s.y += dy;
                        setLift(s, lx, ly);
                    }
                    continue;
                }
                const bool yf = W.tsYf >> i & 1;
                if (yf && dy)
                    plat(s, X, Y, w, hh, 0, ly, 1LL << (48 + i), 0, dy);
                if (s.dead)
                    return;
                if (dx)
                    plat(s, X, Y, w, hh, lx, yf ? ly : 0, 1LL << (48 + i), dx, 0);
                if (s.dead)
                    return;
                if (dy && !yf)
                    plat(s, X, Y, w, hh, lx, ly, 1LL << (48 + i), 0, dy);
                if (s.dead)
                    return;
            }
    }
    // 锁着的方块（1）、水晶之心大门（2）：人走近了才开始开，之后走法定死。比人类早 k 帧走近，整张表就提前 k 帧；还没走近就停在开始前那一行。
    // 锁还要等钥匙自己的动画转到某一张，等多久看走近那一刻动画在哪：seek.py 的 lockshift 按帧算好放在 trS
    RARE9 bool trHit(const S &s) const {
        if (W.trK == 2)
            return std::fabs((float)s.x - W.trX) < 80.f && (float)s.x < W.trX;
        const bool z = s.st == STAR;
        const float x = z ? s.x - 3 : s.x - 4,
                    y = z        ? s.y - 9
                        : s.duck ? s.y - 6
                                 : s.y - 11,
                    w = z ? 6 : 8,
                    h = z        ? 6
                        : s.duck ? 4
                                 : 9,
                    a = W.trX - std::max(x, std::min(W.trX, x + w)), b = W.trY - std::max(y, std::min(W.trY, y + h));
        if (a * a + b * b >= 3600.f || grLine((float)s.x, hcY(s), W.trX, W.trY))
            return false;
        bool r = false;
        skSol(s, [&](float X, float Y, float w9, float h9) {
            if (X != W.trX - 16 || Y != W.trY - 16)
                r = r || rcLine(X, Y, w9, h9, (float)s.x, hcY(s), W.trX, W.trY);
        });
        return !r;
    }
    RARE9 bool keyHit(const S &s) const {
        const bool z = s.st == STAR;
        return z ? hit(s.x - 3, s.y - 9, 6, 6, W.trQx - 6, W.trQy - 6, 12, 12)
                 : hit(s.x - 4, s.duck ? s.y - 6 : s.y - 11, 8, s.duck ? 4 : 9, W.trQx - 6, W.trQy - 6, 12, 12);
    }
    void tsUpd(S &s) const {
        if (W.tsT.empty())
            return;
        if (W.trKey && !s.kyg && keyHit(s))
            s.kyg = 1;
        if (W.trK == 3) {
            clUpd(s);
            if (s.dead)
                return;
        } else if (W.trK && !s.bhk && (!W.trKey || s.kyg) && trHit(s)) {
            const int b9 = W.trKey ? s.t0 : 0, k = W.trR - (s.igt - b9 + W.tsOff), n = (int)W.trS.size() / 2;
            s.bhk = 1;
            s.bsT = (int16_t)((std::abs(k) <= n && n ? W.trS[n - k] : k) + s.t0 - b9);
        }
        int n = std::min<int>(std::max(W.trK && !s.bhk ? std::min(s.igt - s.t0 + W.tsOff, W.trR - 2 * (W.trK == 3))
                                                       : s.igt - s.t0 + W.tsOff + s.bsT,
                                       0),
                              (int)W.tsT.size() - 1),
            o = std::max<int>(0, std::min<int>(s.tsi, (int)W.tsT.size() - 1));
        if (n == o)
            return;
        tsMv(s, o, n, false);
        s.tsi = n;
    }
    // 单向平台走 (mx,my)：先竖后横，站在上面的跟着，往上走顶到的也跟着
    bool jtRide(const S &s, float X, float Y, float w) const {
        int h = ph(s);
        return s.st != CLIMB && s.st != DREAM && s.vy >= 0 && !hit(s.x - 4, s.y - h, 8, h, X, Y, w, 5) &&
               hit(s.x - 4, s.y + 1 - h, 8, h, X, Y, w, 5);
    }
    void jtMove(S &s, float X, float Y, float w, int mx, int my, float ly) const {
        int h = ph(s);
        if (my) {
            if (W.glN)
                glPush(s, X, Y, w, 5, 0, ly, 0, 0, my, true);
            if (jtRide(s, X, Y, w)) {
                moveVNo(s, my);
                setLift(s, 0, ly);
            } else if (my < 0 && hit(s.x - 4, s.y - h, 8, h, X, Y + my, w, 5) &&
                       !hit(s.x - 4, s.y - h, 8, h, X, Y, w, 5)) {
                moveVNo(s, (int)(Y + my - s.y));
                setLift(s, 0, ly);
            }
            Y += my;
        }
        if (mx) {
            if (W.glN)
                glPush(s, X, Y, w, 5, 0, 0, 0, mx, 0, true);
            if (jtRide(s, X, Y, w))
                pushH(s, mx, 0);
        }
    }
    // ---- 浮空块（FloatySpaceBlock）：正弦上下 4 像素、踩着沉 12 像素、冲刺撞上推开 8 像素
    void fgOff(const S &s, int i, int &ox, int &oy) const {
        if (i == s.fgc) {
            ox = s.fgx - (int)W.fgp[i].r.x;
            oy = s.fgy - (int)W.fgp[i].r.y;
        } else if (s.fgm >> i & 1) {
            ox = s.fgnx;
            oy = s.fgny;
        } else {
            for (auto &f : s.fgl)
                if (f.i == i) {
                    ox = f.ox;
                    oy = f.oy;
                    return;
                }
            auto &g = s.fg[W.fgp[i].g];
            ox = g.ox;
            oy = g.oy;
        }
    }
    static uint64_t fgOdd(const S &s) {
        uint64_t d = s.fgm;
        if (s.fgc >= 0)
            d |= 1ULL << s.fgc;
        for (auto &f : s.fgl)
            if (f.i >= 0)
                d |= 1ULL << f.i;
        return d;
    }  // 哪几块不跟着整组的偏移走
    int fgHit(const S &s, float x, float y, float w, float h, bool skc) const {
        if (far && !far->fb.empty()) {
            const uint64_t d = fgOdd(s);
            for (int gi = 0; gi < W.fgN; gi++) {
                const auto &q = far->fb[gi];
                const auto &g = s.fg[gi];
                if (!(d & q.m) && !(x + w > q.l + g.ox && x < q.r + g.ox && y + h > q.t + g.oy && y < q.b + g.oy))
                    continue;
                for (int i = W.fgr[gi].first; i < W.fgr[gi].second; i++) {
                    auto &p = W.fgp[i];
                    if (p.jt || (skc && i == s.fgc))
                        continue;
                    int ox = g.ox, oy = g.oy;
                    if (d & q.m)
                        fgOff(s, i, ox, oy);
                    if (hit(x, y, w, h, p.r.x + ox, p.r.y + oy, p.r.w, p.r.h))
                        return i;
                }
            }
            return -1;
        }
        for (size_t i = 0; i < W.fgp.size(); i++) {
            auto &p = W.fgp[i];
            if (p.jt || (skc && (int)i == s.fgc))
                continue;
            int ox, oy;
            fgOff(s, (int)i, ox, oy);
            if (hit(x, y, w, h, p.r.x + ox, p.r.y + oy, p.r.w, p.r.h))
                return (int)i;
        }
        return -1;
    }
    bool fgDash(S &s, int dx, int dy) const {  // OnDash：冲刺攻击中、方向对、撞到的先是它（格子砖优先）
        if (!dba(s) || s.st == STAR || (dx ? dx != sgn(s.ddx) : dy != sgn(s.ddy)))
            return false;
        int h = ph(s), x = s.x + dx - 4, y = s.y + dy - h;
        if (W.tile(x, y, x + 8, y + h))
            return false;
        int i = fgHit(s, x, y, 8, h, false);
        if (i < 0 && dy > 0)
            for (size_t k = 0; k < W.fgp.size(); k++)
                if (W.fgp[k].jt) {
                    int ox, oy;
                    fgOff(s, (int)k, ox, oy);
                    auto &r = W.fgp[k].r;
                    if (hit(x, y, 8, h, r.x + ox, r.y + oy, r.w, 5) &&
                        !hit(x, y - 1, 8, h, r.x + ox, r.y + oy, r.w, 5)) {
                        i = (int)k;
                        break;
                    }
                }
        if (i < 0 || W.fgp[i].t == 1)
            return false;
        auto &g = s.fg[W.fgp[i].g];
        if (g.de <= 0.2f) {
            g.de = 1;
            g.dx = (int8_t)dx;
            g.dy = (int8_t)dy;
        }
        return true;
    }
    void fgTrig(S &s, const Spr &p) const {
        int i = p.at - 200, g = W.fgp[i].g;
        if (i != W.fgr[g].first)
            return;
        if (p.o == 0)
            s.fg[g].sk = 0.5f;
        else {
            s.fg[g].de = 1;
            s.fg[g].dx = p.o == 1 ? -1 : 1;
            s.fg[g].dy = 0;
        }
    }  // 弹簧只惊动它长着的那块，组长才管用
    static double fgY(const S::FG &g, float vy) {
        float num = (float)(4.0 * std::sin((double)g.sw)),
              e = (float)((0.0 - (double)(float)std::cos(3.14159265358979323846 * (double)g.yl)) / 2.0 + 0.5);
        return 12.0 * (double)e + (double)num + (double)vy;
    }
    struct Memo {
        uint32_t k = 0xffffffffu;
        float v = 0;
    };
    mutable Memo mS[64], mC[64];  // 正弦余弦：同一层里相位就那么几个，算过的记着（按原数的每一位认）
    template <class F>
    static float memo(Memo *m, float x, F f) {
        uint32_t u;
        std::memcpy(&u, &x, 4);
        Memo &q = m[(u * 2654435769u) >> 26];
        if (q.k != u) {
            q.v = f(x);
            q.k = u;
        }
        return q.v;
    }
    double fgYm(const S::FG &g, float vy) const {
        float num = memo(mS, g.sw, [](float q) { return (float)(4.0 * std::sin((double)q)); }),
              e = memo(mC, g.yl, [](float q) {
                  return (float)((0.0 - (double)(float)std::cos(3.14159265358979323846 * (double)q)) / 2.0 + 0.5);
              });
        return 12.0 * (double)e + (double)num + (double)vy;
    }
    static float fgV(const S::FG &g) {
        float q = (float)((double)g.de * (double)g.de);
        return q <= 0.5f ? q * 2.f : 1.f - (q - 0.5f) * 2.f;
    }
    void fgUpd(S &s) const {
        for (int gi = 0; gi < W.fgN; gi++) {
            auto &g = s.fg[gi];
            int a = W.fgr[gi].first, b = W.fgr[gi].second;
            bool on = false;
            auto rd = [&](int i) {
                auto &p = W.fgp[i];
                int ox, oy;
                fgOff(s, i, ox, oy);
                return p.jt ? jtRide(s, p.r.x + ox, p.r.y + oy, p.r.w) : ride(s, p.r.x + ox, p.r.y + oy, p.r.w, p.r.h);
            };
            if (far && !far->fb.empty() && !(fgOdd(s) & far->fb[gi].m) && [&] {
                    const auto &q = far->fb[gi];
                    return s.x + 12 <= q.l2 + g.ox || s.x - 12 >= q.r2 + g.ox || s.y + 4 <= q.t2 + g.oy ||
                           s.y - 16 >= q.b2 + g.oy;
                }()) {
            } else /* 人离这一组的外框还远：没人踩 */
                for (int i = a; i < b && !on; i++)
                    on = rd(i);
            bool star = W.fgp[a].t == 1;
            if (on)
                g.sk = star ? 0.1f : 0.3f;
            else if (g.sk > 0)
                g.sk -= DT;
            g.yl = appr(g.yl, g.sk > 0 ? 1.f : 0.f, 1.f * DT);
            if (!star)
                g.sw += DT;
            g.de = appr(g.de, 0.f, DT * 1.5f);
            float yo = fgV(g), vx = yo * g.dx * 8.f;
            double ny = fgYm(g, yo * g.dy * 8.f);
            int nox = g.ox + rnd((float)((double)(W.fgp[a].r.x + vx) - (double)(W.fgp[a].r.x + g.ox))),
                noy = g.oy + rnd((float)((double)(float)((double)W.fgp[a].r.y + ny) - (double)(W.fgp[a].r.y + g.oy)));
            bool lag = false;
            for (auto &f : s.fgl)
                lag |= f.i >= a && f.i < b;
            if (nox != g.ox || noy != g.oy || lag) {
                S::FGL nl[3];
                int nn = 0;
                s.fgnx = (int16_t)nox;
                s.fgny = (int16_t)noy;
                s.fgm = 0;
                for (int ps = 0; ps < 2; ps++)
                    for (int i = a; i < b; i++) {
                        if (s.fgm >> i & 1)
                            continue;
                        auto &p = W.fgp[i];
                        int cx, cy;
                        fgOff(s, i, cx, cy);
                        int X = (int)p.r.x + cx, Y = (int)p.r.y + cy, dx = nox - cx, dy = noy - cy;
                        double py = g.py;
                        float px = g.px;
                        for (auto &f : s.fgl)
                            if (f.i == i) {
                                py = f.py;
                                px = f.px;
                            }
                        bool rr = rd(i) || glOn(s, X, Y, p.r.w, p.r.h, p.jt);
                        if (rr != !ps) {
                            if (ps && nn < 3) {
                                auto &f = nl[nn++];
                                f.py = py;
                                f.px = px;
                                f.ox = (int16_t)cx;
                                f.oy = (int16_t)cy;
                                f.i = (int8_t)i;
                            }
                            continue;
                        }
                        float ly = (float)((double)(float)((double)p.r.y + ny) - (double)(float)((double)p.r.y + py)) /
                                   DT,
                              lx = (float)((double)(p.r.x + vx) - (double)(p.r.x + px)) / DT;
                        if (p.jt)
                            jtMove(s, X, Y, p.r.w, dx, dy, ly);
                        else {
                            s.fgc = (int8_t)i;
                            s.fgx = X;
                            s.fgy = Y;
                            if (dy)
                                plat(s, s.fgx, s.fgy, p.r.w, p.r.h, 0, ly, 1LL << 46, 0, dy);
                            if (s.dead)
                                return;
                            if (dx)
                                plat(s, s.fgx, s.fgy, p.r.w, p.r.h, lx, ly, 1LL << 46, dx, 0);
                            if (s.dead)
                                return;
                            s.fgc = -1;
                        }
                        s.fgm |= 1ULL << i;
                    }
                s.fgm = 0;
                if (lag || nn) {
                    for (auto &f : s.fgl)
                        if (f.i >= a && f.i < b)
                            f.i = -1;
                    for (auto &f : s.fgl)
                        if (nn && f.i < 0)
                            f = nl[--nn];
                }
            }
            if (star)
                g.ly =
                    (float)((double)(float)((double)W.fgp[a].r.y + ny) - (double)(float)((double)W.fgp[a].r.y + g.py)) /
                    DT;
            g.ox = (int16_t)nox;
            g.oy = (int16_t)noy;
            g.py = ny;
            g.px = vx;
        }
    }
    // 被平台带着走：平台自己不挡
    void moveVNo(S &s, int n) const {
        int d = n > 0 ? 1 : -1;
        while (n) {
            if (sol(s, s.x, s.y + d)) {
                s.ry = 0;
                return;
            }
            s.y += d;
            n -= d;
        }
    }
    // 上升风（WindController 比 Player 先更新）
    void windMoveX(S &s) const {
        float w = W.wts.empty() && !W.dynW ? W.wxAt(s.igt) : s.wx;
        if (w == 0 || noWind(s) || s.st == CLIMB)
            return;
        float mv = w * 0.1f * DT;
        if (sol(s, s.x - sgn(mv) * 3, s.y))
            return;
        if (s.duck && s.og)
            mv = 0;
        if (mv < 0)
            mv = std::max(mv, W.bl - (s.x + s.rx - 4));
        else
            mv = std::min(mv, W.br - (s.x + s.rx + 4));
        moveH(s, mv, false);
    }
    void windMove(S &s) const {
        if (noWind(s) || s.st == CLIMB || !(s.y > W.bt))
            return;
        if (s.vy >= 0 && onGr(s, s.x, s.y))
            return;
        moveV(s, W.wind * DT, false);
    }
    // 云（比 Player 后更新）
    void cloudUpd(S &s) const {
        for (size_t i = 0; i < W.clouds.size(); i++) {
            auto &c = s.cl[i];
            const auto &C = W.clouds[i];
            if (c.ph == 0 && !(s.y <= C.y + 1 && s.y >= C.y - 1 && s.x > C.x - 8 && s.x < C.x + 40))
                continue;
            if (c.resp > 0) {
                c.resp -= DT;
                if (c.resp <= 0) {
                    c.ph = 0;
                    c.dy = 0;
                    c.sp = 0;
                    c.off = false;
                }
                continue;
            }
            int h = ph(s);
            R p{C.x, C.y + c.dy, C.w, 5};
            bool ride = !c.off && s.st != CLIMB && s.vy >= 0 && !hit(s.x - 4, s.y - h, 8, h, p.x, p.y, p.w, p.h) &&
                        hit(s.x - 4, s.y + 1 - h, 8, h, p.x, p.y, p.w, p.h);
            if (c.ph == 0) {
                if (ride) {
                    c.sp = 180;
                    c.ph = 1;
                }
                continue;
            }
            float mv, lf;
            if (c.ph == 2) {
                c.sp = appr(c.sp, 180.f, 600.f * DT);
                float ex = C.y + c.dy + c.rem, t = appr(ex, C.y, c.sp * DT);
                mv = t - ex;
                lf = mv / DT;
                if (t == C.y) {
                    c.ph = 0;
                    c.sp = 0;
                }
            } else {
                if (C.frag && !c.off && !ride)
                    c.off = true;
                if (c.dy >= 0)
                    c.sp -= 1200.f * DT;
                else {
                    c.sp += 1200.f * DT;
                    if (c.sp >= -100.f) {
                        if (ride)
                            s.vy = -200;
                        if (C.frag) {
                            c.off = true;
                            c.resp = 2.5f;
                        } else
                            c.ph = 2;
                    }
                }
                mv = c.sp * DT;
                lf = c.sp < 0 ? -220.f : c.sp;
            }
            c.rem += mv;
            int n = rnd(c.rem);
            if (!n)
                continue;
            c.rem -= n;
            if (c.off) {
                c.dy += n;
                continue;
            }
            bool r2 = s.st != CLIMB && s.vy >= 0 && !hit(s.x - 4, s.y - h, 8, h, p.x, p.y, p.w, p.h) &&
                      hit(s.x - 4, s.y + 1 - h, 8, h, p.x, p.y, p.w, p.h);
            if (r2) {
                moveVNo(s, n);
                setLift(s, 0, lf);
            } else if (n < 0 && hit(s.x - 4, s.y - h, 8, h, p.x, p.y + n, p.w, p.h) &&
                       !hit(s.x - 4, s.y - h, 8, h, p.x, p.y, p.w, p.h)) {
                moveVNo(s, (int)(p.y + n - s.y));
                setLift(s, 0, lf);
            }
            c.dy += n;
        }
    }
    // SwitchGate：只做水平移动
    void sgUpd(S &s) const {
        if (s.sgP == 4) {
            s.sgT -= DT;
            float p = 1 - std::max(0.f, s.sgT) / 2.f, q = 1 - p, e = 1 - q * q * q;
            if (s.sgT <= 0)
                s.sgP = 5;
            if (W.sgV) {
                float to = W.sg.y + (W.sgny - W.sg.y) * e, m = to - (W.sg.y + s.sgx + s.sgrx);
                s.sgrx += m;
                int n = rnd(s.sgrx);
                if (!n)
                    return;
                s.sgrx -= n;
                int h = ph(s);
                float T0 = W.sg.y + s.sgx;
                bool clr = s.st == CLIMB && hit(s.x - 4 + s.face, s.y - h, 8, h, W.sg.x, T0, W.sg.w, W.sg.h),
                     top = !clr && hit(s.x - 4, s.y + 1 - h, 8, h, W.sg.x, T0, W.sg.w, W.sg.h) && s.y <= T0;
                s.sgx += n;
                if (clr || top) {
                    s.y += n;
                    setLift(s, 0, m / DT);
                }
                return;
            }  // 竖直门：只处理抓着侧面或站在顶上被带着走
            float to = W.sg.x + (W.sgnx - W.sg.x) * e, m = to - (W.sg.x + s.sgx + s.sgrx);
            s.sgrx += m;
            int n = rnd(s.sgrx);
            if (!n)
                return;
            s.sgrx -= n;
            int h = ph(s);
            float L = W.sg.x + s.sgx, Rr = L + W.sg.w;
            const bool rd = ride(s, L, W.sg.y, W.sg.w, W.sg.h);
            s.sgx += n;  // 踩着的、抓在侧面的都带着走
            if (hit(s.x - 4, s.y - h, 8, h, L + n, W.sg.y, W.sg.w, W.sg.h)) {
                int k = n < 0 ? n - (int)(s.x + 4 - L) : n - (int)(s.x - 4 - Rr);
                if (pushH(s, k)) {
                    die(s);
                    return;
                }
                setLift(s, m / DT, 0);
            } else if (rd) {
                pushH(s, n);
                setLift(s, m / DT, 0);
            }
            return;
        }
        if (s.sgP == 5)
            return;
        if (s.sgT > 0) {
            s.sgT -= DT;
            return;
        }
        if (s.sgP == 0) {
            if (s.fin) {
                s.sgT = 0.1f;
                s.sgP = 1;
            }
        } else if (s.sgP == 1 || s.sgP == 2) {
            s.sgP = 2;
            if (s.sgR < 1)
                s.sgR += DT * 2;
            else {
                s.sgT = 0.1f;
                s.sgP = 3;
            }
        } else if (s.sgP == 3) {
            s.sgP = 4;
            s.sgT = 2.f;
        }
    }
    void fbUpd(S &s) const {
        if (W.fb.empty())
            return;
        s.fbM = appr(s.fbM, s.hot ? 1.f : 0.5f, 2.f * DT);
        for (size_t g = 0; g < W.fb.size() && g < 10; g++) {
            float o = s.fbP[g];
            s.fbP[g] += W.fb[g].spd * s.fbM * DT;
            if (s.fbB[g])
                for (int i = 0; i < W.fb[g].amt; i++) {
                    float a = o + (float)i / W.fb[g].amt, b = s.fbP[g] + (float)i / W.fb[g].amt;
                    if ((int)a != (int)b && (W.fb[g].n[0].first != W.fb[g].n.back().first ||
                                             W.fb[g].n[0].second != W.fb[g].n.back().second))
                        s.fbB[g] &= ~(1 << i);
                }
            if (s.fbP[g] >= 1)
                s.fbP[g] -= 1;
        }
    }
    // 晕着的追踪怪被弹开以后（Seeker.StunnedUpdate + Update）：每帧减速 150，撞墙反弹两成
    void skUpd(S &s) const {
        auto &Q = W.skT[std::min<size_t>(std::max(s.igt - s.t0 + W.skOff, 0), W.skT.size() - 1)];
        if (s.skq > Q.size() || !Q[s.skq - 1].on || Q[s.skq - 1].st != 4) {
            s.skq = 0;
            return;
        }
        auto &m = s.skm;
        float l = std::sqrt(m.vx * m.vx + m.vy * m.vy), k = 150.f * DT;
        if (l < k)
            m.vx = m.vy = 0;
        else {
            m.vx -= m.vx / l * k;
            m.vy -= m.vy / l * k;
        }
        auto bad = [&](int x, int y) {
            return W.tile(x - 3, y - 3, x + 3, y + 3) || dyn(s, x - 3, y - 3, 6, 6);
        };
        m.rx += m.vx * DT;
        int n = rnd(m.rx);
        m.rx -= n;
        for (int d = n > 0 ? 1 : -1; n; n -= d) {
            if (bad(m.x + d, m.y)) {
                m.rx = 0;
                m.vx *= -0.2f;
                break;
            }
            m.x += d;
        }
        m.ry += m.vy * DT;
        n = rnd(m.ry);
        m.ry -= n;
        for (int d = n > 0 ? 1 : -1; n; n -= d) {
            if (bad(m.x, m.y + d)) {
                m.ry = 0;
                m.vy *= -0.2f;
                break;
            }
            m.y += d;
        }
    }
    // 追踪怪养好以后炸开（RegenerateCoroutine 末尾）：40 像素以内、中间没有墙就被推飞。自己这一遍没踩过它就不算
    void skBoom(S &s) const {
        int r = s.igt - s.t0 + W.skOff;
        if (r < 1 || r >= (int)W.skT.size())
            return;
        auto &A = W.skT[r - 1], &B = W.skT[r];
        for (size_t i = 0; i < B.size() && i < A.size() && i < 7; i++)
            if (A[i].st == 6 && B[i].st == 7) {
                int q = r - 1;
                while (q > 0 && W.skT[q - 1][i].st == 6)
                    q--;
                if (q > W.skOff && !(s.skb >> i & 1))
                    continue;
                float X = B[i].x, Y = B[i].y, h = (float)ph(s), dx = X - std::max(s.x - 4.f, std::min(X, s.x + 4.f)),
                      dy = Y - std::max(s.y - h, std::min(Y, (float)s.y));
                if (dx * dx + dy * dy >= 1600.f)
                    continue;
                float cx = (float)s.x, cy = s.y - h / 2;
                int n = std::max(1, (int)std::max(std::fabs(cx - X), std::fabs(cy - Y)));
                bool w = false;
                for (int k = 0; k <= n && !w; k++) {
                    int px = (int)std::floor(X + (cx - X) * k / n), py = (int)std::floor(Y + (cy - Y) * k / n);
                    w = W.tile(px, py, px + 1, py + 1) || dyn(s, px, py, 1, 1);
                }
                if (!w)
                    explode(s, X, Y, true);
            }
    }
#include "seek.inc"
#include "osh.inc"
#include "snow.inc"
    void setDT(const S &s) const {
        if (W.skS)
            DT = skDT(s);
        else if (W.osS)
            DT = osDT(s);
        else if (!W.dts.empty()) {
            int q = brow(s) + s.bsP;
            DT = q >= 0 && q < (int)W.dts.size() ? W.dts[q] : 0.0166667f;
        }
    }  // 有慢动作的房间：这个状态下一帧有多长
    bool evHit(const S &s) const {
        const World &w = W;
        const bool st9 = s.st == STAR;
        switch (w.evK) {
        case 10:
        case 11:
            return s.bhk > (int)w.evA;
        case 1: {
            const int h = st9 ? 8 : ph(s);
            return hit(s.x - 4, st9 ? s.y - 10 : s.y - h, 8, h, w.evA, w.evB, w.evC, w.evD);
        }
        case 2:
            return s.x > w.evA;
        case 3:
            return std::fabs(s.x - w.evA) < w.evB;
        case 4:
            return s.y <= w.evA;
        case 5: {
            const float dx = s.x - w.evA, dy = s.y - w.evB;
            return dx * dx + dy * dy <= w.evC * w.evC;
        }
        case 6:
            return onGr(s, s.x, s.y);
        case 7: {
            const int t = st9 ? 9 : ph(s), w9 = st9 ? 6 : 8, h = st9 ? 6 : s.duck ? 4 : 9;
            return hit(s.x - w9 / 2, s.y - t, w9, h, w.evA, w.evB, w.evC, w.evD);
        }
        case 8:
            return s.hgt;
        case 9: {
            const int h = ph(s);
            return s.st == NORMAL && s.y < w.evB + w.evD + 4 &&
                   hit(s.x - 4, s.y - h, 8, h, w.evA, w.evB, w.evC, w.evD) && onGr(s, s.x, s.y);
        }
        }
        return false;
    }
    static inline uint64_t nst = 0;  // 一共走了多少步
    // 飞上山顶那次弹射：起飞高度 = to − (to − 碰到时的整数 y)/12 − 跳势多升 + 5，to = 弹射 y − 3；跳势多升 = max(0, varT − 0.2 + 0.00833)·|varS|，要一直按着跳。之后每帧升 4 像素，升到线为止（在真模拟器里量出来的）
    static inline thread_local int evX = 0;
    void flyUp(const S &s) const {
        const float to = W.evB - 3, bon = s.varS < 0 ? std::max(0.f, s.varT - 0.2f + 0.00833f) * -s.varS : 0.f,
                    yl = to - (to - (float)s.y) / 12 - bon + 5;
        evX = (int)std::ceil((yl - W.evC) / 4 - 1e-4f);
    }
    void step(S &s, const In &in0) const {
        nst++;
        step0(s, in0);
        if (W.evK && !s.dead && !s.exit && s.igt > s.t0 && evHit(s)) {
            s.exit = 5;
            if (W.evK == 11 && W.evE > 0)
                s.igt += evX - W.evE;
        }
    }  // 11：把起飞高低折成帧，早碰到、起飞低的和晚碰到、起飞高的放在一起比
    void step0(S &s, const In &in0) const {
        cur = in0;
        setDT(s);  // 这一帧多长要先定：按键缓冲也按它减
        s.jb = in0.jp ? 0.08f : in0.jc ? s.jb - DT : 0;
        s.xb = in0.xp ? 0.08f : in0.xc ? s.xb - DT : 0;
        s.zb = in0.zp ? 0.08f : in0.zc ? s.zb - DT : 0;
        if (s.freeze > 0) {
            s.freeze--;
            return;
        }
        if (!W.pz.empty() && s.igt + 1 >= 0 && s.igt + 1 < (int)W.pz.size() && W.pz[s.igt + 1]) {
            if (W.pz[s.igt + 1] == 2)
                setState(s, NORMAL);
            s.igt++;
            return;
        }  // 暂停：计时走，人和机关都不动
        if (W.skS)
            s.sk9.ta += DT;
        if (W.osS && (s.os9.fl & OPD))
            osNew(s);
        if (W.snS && (s.sn9.fl & NPD))
            snNew(s);
        if (W.bcS) {
            s.bc9.p = s.bc9.t;
            s.bc9.t += DT;
        }
        s.igt++;
        struct Fz {
            S &s;
            const World &W;
            int8_t p;
            const LSim &m;
            ~Fz() {
                if (p)
                    s.freeze = std::max<int8_t>(s.freeze, 3);
                if (!W.xfz.empty()) {
                    int t = s.igt - s.t0;
                    if (t > 0 && t < (int)W.xfz.size() && W.xfz[t] > s.freeze) {
                        if (W.casN)
                            m.casAdv(s, (W.xfz[t] - s.freeze) * DT);
                        s.freeze = W.xfz[t];
                    }
                }
            }
        } fz{s, W, s.pfz, *this};
        s.pfz = 0;
        const uint16_t cL = W.casN ? s.cs.on & s.cs.low : 0, cH = W.casN ? s.cs.on & (uint16_t)~s.cs.low : 0;
        if (W.casN) {
            if (fz.p)
                frz(s, 3);
            casOff(s);
            if (s.dead)
                return;
        }
        if (W.tsPre && s.tsi > 0 && s.tsi < (int)W.tsT.size()) {
            tsMv(s, s.tsi - 1, s.tsi, true);
            if (s.dead)
                return;
        }
        const bool th9 = s.th && s.hold && s.gh < 0 && s.st == PICKUP && s.pk == 1;
        if (s.th && !th9) {
            theo(s);
            if (s.dead)
                return;
        }  // th9：刚抓起来的下一帧，西奥的深度是 -1，排到人物和慢动作后面
        if (W.dynW && !W.windLate)
            windStep(s);
        if (!W.dynW && !W.wts.empty() && W.wtx != 0) {
            float d = 1000.f * DT;
            s.wx = s.wx < s.wto ? std::min(s.wx + d, s.wto) : std::max(s.wx - d, s.wto);
        }
        if (W.hasSink)
            sinkUpd(s);
        if (!W.dynW && W.wind != 0 && !W.windLate)
            windMove(s);
        if (!W.dynW && W.wtx != 0 && !W.windLate)
            windMoveX(s);
        if (W.pfN) {
            pfUpd(s, 0);
            if (s.freeze > 0 && s.st == LAUNCH)
                s.pfz = 0;
        }
        const bool dr0 = s.st == DREAM && !W.tsb.empty();
        if (W.casN) {
            casUpd(s, cL);
            if (!s.dead && (dr0 || s.cs.fl & 2))
                casMgr(s);
            if (!s.dead && dr0)
                casUpd(s, cH);
            if (s.dead)
                return;
        }
        const bool cM = W.casN && !dr0 && !(s.cs.fl & 2);
        if (dr0) {
            tsUpd(s);
            if (s.dead)
                return;
        }  // 穿果冻块时人物排到最后（深度 -12000）：块先动、人后动
        bool dz = s.st == DREAM;
        if (W.spx.n && dz)
            spUpd(s);
        if (W.skS && W.skPre)
            skCtl(s);
        if (W.fbPre)
            fbUpd(s);
        player(s);
        if (s.dead)
            return;
        if (W.casN) {
            if (cM)
                casMgr(s);
            if (s.dead)
                return;
            if (dr0 && s.st != DREAM)
                s.cs.fl |= 2;
        }
        if (W.skS && !W.skPre)
            skCtl(s);
        if (th9) {
            theo(s);
            if (s.dead)
                return;
        }
        if (W.skS) {
            skStep(s);
            if (s.dead)
                return;
        }
        if (!W.fbPre)
            fbUpd(s);
        const int8_t st9 = s.st;
        if (s.exit >= 3 && s.st != RDASH && s.st != 10 && s.st != STAR)
            s.st = NORMAL;  // 上下换房那一帧先变回普通状态，风才吹得动
#ifndef CHKSC
        if (far && far->idle) {
            s.st = st9;
            return;
        }  // 这间房里人走完以后没有别的要更新
#else
        struct Idle {
            const S &s;
            bool on;
            int8_t st;
            char b[sizeof(S)];
            Idle(const S &q, bool o, int8_t t) : s(q), on(o), st(t) {
                if (o)
                    std::memcpy(b, &q, sizeof(S));
            }
            ~Idle() {
                if (!on)
                    return;
                std::memcpy(b + offsetof(S, st), &st, 1);
                if (std::memcmp(b, &s, sizeof(S)))
                    bad9("idle");
            }
        } id9{s, far && far->idle, st9};
#endif
        if (W.dynW && !W.wts.empty()) {
            int h = ph(s);
            for (auto &t : W.wts)
                if (hit(s.x - 4, s.y - h, 8, h, t.r.x, t.r.y, t.r.w, t.r.h)) {
                    s.wto = t.to;
                    s.wyt = t.ty;
                }
        }
        if (W.space && !W.spT.empty()) {
            int c = W.spT[std::min<size_t>(std::max(s.igt - s.t0 + W.hOff, 0), W.spT.size() - 1)], h = ph(s);
            if (s.y - h > c + 192)
                s.y = c - 4;
            else if (s.y < c - 4)
                s.y = c + 192 + h;
        }  // SpaceController：从镜头下面掉出去就从上面回来
        if (W.glN)
            glUpd(s);
        for (size_t i = 0; i < W.refills.size(); i++)
            if (s.rfT[i] > 0)
                s.rfT[i] -= DT;
        if (s.fth)
            for (size_t i = 0; i < W.feath.size(); i++)
                if (int q = feS(i); (s.fth >> i & 1) && q >= 0 && s.rfT[q] > 0) {
                    s.rfT[q] -= DT;
                    if (s.rfT[q] <= 0)
                        s.fth &= ~(1 << i);
                }
        if (!W.dynW && W.wind != 0 && W.windLate)
            windMove(s);
        if (!W.dynW && W.wtx != 0 && W.windLate)
            windMoveX(s);
        if (W.dynW && W.windLate)
            windStep(s);
        s.st = st9;
        if (W.casN && !dr0) {
            casUpd(s, cH);
            if (s.dead)
                return;
        }  // 深度 -10：排在风、太空房上下接通之后
        if (!W.exb.empty() && s.exb != 0xff) {
            int h = ph(s);
            for (size_t i = 0; i < W.exb.size(); i++)
                if (!(s.exb >> i & 1) && !hit(s.x - 4, s.y - h, 8, h, W.exb[i].x, W.exb[i].y, W.exb[i].w, W.exb[i].h))
                    s.exb |= 1 << i;
        }
        if (W.pfN)
            pfUpd(s, 1);
        if (W.fgN) {
            fgUpd(s);
            if (s.dead)
                return;
        }
        if (!W.skS) {
            if (s.skq)
                skUpd(s);
            if (!W.skT.empty())
                skBoom(s);
            for (auto &z : W.dbT)
                if (brow(s) >= z.second)
                    s.dbx |= 1 << z.first;
        }
        if (!W.look.empty() && s.lk != 9)
            lookUpd(s);
        if (!W.skS)
            for (auto &z : W.swX)
                if (!(s.swOn >> z.first & 1) && brow(s) >= z.second)
                    swOn(s, z.first);  // 人类那一遍里不是人碰亮的开关（追踪怪、西奥碰的）：到时间就亮
        if (!W.bossT.empty() || !W.bbT.empty())
            bossUpd(s);
        if (s.dead)
            return;
        if (W.bmOn)
            bmBoss(s);
        if (!W.tsb.empty() && !dr0) {
            tsUpd(s);
            if (s.dead)
                return;
        }
        if (!W.mps.empty())
            mpUpd(s);
        if (!W.clouds.empty())
            cloudUpd(s);
        if (W.hasSG)
            sgUpd(s);
        if (s.dead)
            return;
        if (!W.dynW && !W.wts.empty()) {
            int h = ph(s);
            for (auto &t : W.wts)
                if (hit(s.x - 4, s.y - h, 8, h, t.r.x, t.r.y, t.r.w, t.r.h)) {
                    s.wto = t.to;
                    s.wyt = t.ty;
                }
            if (!W.dynW && W.wtx == 0) {
                float d = 1000.f * DT;
                s.wx = s.wx < s.wto ? std::min(s.wx + d, s.wto) : std::max(s.wx - d, s.wto);
                windMoveX(s);
            }
        }
        if (!W.boost.empty())
            boostUpdE(s);
        if (!W.mbs.empty()) {
            mbUpd(s);
            if (s.dead)
                return;
        }
        if (W.spx.n && !dz)
            spUpd(s); /* 圆刺深度 -8500：排在人、风、云、箭头块之后，一般实心块之前 */
        if (!W.bbs.empty()) {
            bbUpd(s);
            if (s.dead)
                return;
        }
        if (!W.dsw.empty()) {
            dswUpd(s);
            if (s.dead)
                return;
        }
        gates(s);
        if (!W.crb.empty())
            crumUpd(s);
        if (W.hasSwap)
            swapUpd(s);
        if (!W.zips.empty())
            zipUpd(s);
        if (!W.kev.empty())
            kevUpd(s);
        if (!s.dead && !W.flb.empty())
            flUpd(s);
        if (W.bmOn && !s.dead)
            bmUpd(s);
        if (W.osS && !s.dead)
            osUpd(s);
        if (W.snS && !s.dead)
            snUpd(s);
    }
};
}  // namespace lite
