// 追踪怪（Seeker）、它引起的慢动作（SeekerEffectsController）、寻路（Pathfinder）、神庙门（TempleGate）：照规则算，跟着人走。lite2.hpp 在 LSim 里面 include 这一份
// 追踪怪只在 ext 给了 sk9 时自己算（W.skS）；算不对时 fp.cpp 退回老做法（照人类那一遍的表）。浮点照游戏的顺序一步一步来：float 乘完先用 nf 定住，免得编译器把乘加合成一步
enum {
    SKC = 1,
    SKSP = 2,
    SKF = 4,
    SKW = 8,
    SKSG = 16,
    SKD = 32
};  // SKN.fl：有碰撞、见过人、找到了路、冲之前在蓄力、急停、没了
static constexpr float PIf = 3.14159274f;
static void vn(float &x, float &y) {
    if (x == 0 && y == 0)
        return;
    double n = 1.0 / (double)(float)std::sqrt((double)x * (double)x + (double)y * (double)y);
    x = (float)((double)x * n);
    y = (float)((double)y * n);
}
static void vnl(float &x, float &y, float L) {
    vn(x, y);
    x = nf(x * L);
    y = nf(y * L);
}
static float vd2(float ax, float ay, float bx, float by) {
    double a = (double)ax - (double)bx, b = (double)ay - (double)by;
    return (float)(a * a + b * b);
}
static void vap(float &x, float &y, float tx, float ty, float m) {
    if (m == 0 || (x == tx && y == ty))
        return;
    float a = tx - x, b = ty - y;
    if ((float)std::sqrt((double)a * (double)a + (double)b * (double)b) < m) {
        x = tx;
        y = ty;
        return;
    }
    vn(a, b);
    x = (float)((double)x + (double)a * (double)m);
    y = (float)((double)y + (double)b * (double)m);
}
static float adf(float a, float b) {
    float n = b - a;
    for (; n > PIf; n -= PIf * 2.f) {
    }
    for (; n <= -PIf; n += PIf * 2.f) {
    }
    return n;
}
static float pcY(const S &s) {
    return s.st == STAR ? s.y - 6.f : s.duck ? s.y - 3.f : s.y - 5.5f;
}  // 人的中心：平常的框
static float hcY(const S &s) {
    return s.st == STAR ? s.y - 6.f : s.duck ? s.y - 4.f : s.y - 6.5f;
}  // 受伤框的中心
static float skDT(const S &s) {
    return s.sk9.tr == 1.f ? 0.0166667f : 0.0166667f * s.sk9.tr;
}
// 它碰得到的实心（格子砖除外）：隐形屏障只有它自己更新的时候才算实心。打开的门高度是 0，但那条顶边还在，照样挡视线
template <class F>
void skSol(const S &s, F f) const {
    for (auto &r : W.solids)
        f(r.x, r.y, r.w, r.h);
    for (size_t i = 0; i < W.gates.size(); i++)
        f(W.gates[i].x, W.gates[i].y, W.gates[i].type == 2 ? 16.f : 8.f, s.g[i].h);
    for (size_t i = 0; i < W.dsw.size(); i++)
        if (!(s.dsp >> i & 1))
            f(W.dsw[i].r.x, W.dsw[i].r.y + (s.dsm >> (2 * i) & 3), W.dsw[i].r.w, W.dsw[i].r.h);
    for (auto &r : W.sbar)
        f(r.x, r.y, r.w, r.h);
    for (size_t i = 0; i < W.dbk.size(); i++)
        if (!(s.dbx >> i & 1))
            f(W.dbk[i].r.x, W.dbk[i].r.y, W.dbk[i].r.w, W.dbk[i].r.h);
    for (size_t i = 0; i < W.crb.size(); i++)
        if (s.cb[i].ph != 4)
            f(W.crb[i].r.x, W.crb[i].r.y, W.crb[i].r.w, W.crb[i].r.h);
    for (size_t i = 0; i < W.sbs.size(); i++)
        f(s.sb[i].x, s.sb[i].y, W.sbs[i].r.w, W.sbs[i].r.h);
    for (size_t i = 0; i < W.exb.size(); i++)
        if (s.exb >> i & 1)
            f(W.exb[i].x, W.exb[i].y, W.exb[i].w, W.exb[i].h);
    for (size_t i = 0; i < W.flb.size(); i++)
        if (s.F(i).ph != 9)
            f((float)s.F(i).x, (float)s.F(i).y, W.flb[i].r.w, W.flb[i].r.h);
    if (W.hasSG)
        f(W.sg.x + (W.sgV ? 0 : s.sgx), W.sg.y + (W.sgV ? s.sgx : 0), W.sg.w, W.sg.h);
    for (int i = 0; i < W.casN; i++)
        if (s.cs.on >> i & 1) {
            const R &r = W.tsb[W.casB + i];
            f(r.x, r.y + casO(s, i), r.w, r.h);
        }
    if (!W.tsb.empty() && !W.tsT.empty()) {
        auto &q = W.tsT[std::min<size_t>(std::max<int>(s.tsi, 0), W.tsT.size() - 1)];
        for (size_t i = 0; i < W.tsK(); i++)
            if (q[i].on)
                f((float)q[i].x, (float)q[i].y, W.tsb[i].w, q[i].h >= 0 ? (float)q[i].h : W.tsb[i].h);
    }
}
// 视线：Scene.CollideCheck<Solid>(from, to)。格子砖照 Grid.Collide（坐标要减整张地图的左上角，减别的数末位会不同，正好擦边时就看得见看不见），方块照 Collide.RectToLine
bool grLine(float fx, float fy, float tx, float ty) const {
    fx = (fx - W.mox) / 8.f;
    fy = (fy - W.moy) / 8.f;
    tx = (tx - W.mox) / 8.f;
    ty = (ty - W.moy) / 8.f;
    const int gi = (W.gx0 - (int)W.mox) >> 3, gj = (W.gy0 - (int)W.moy) >> 3;
    const bool sw = std::fabs(ty - fy) > std::fabs(tx - fx);
    if (sw) {
        std::swap(fx, fy);
        std::swap(tx, ty);
    }
    if (fx > tx) {
        std::swap(fx, tx);
        std::swap(fy, ty);
    }
    float n = 0, d = std::fabs(ty - fy) / (tx - fx);
    const int st = fy < ty ? 1 : -1, e = (int)tx;
    int y = (int)fy;
    for (int i = (int)fx; i <= e; i++) {
        const int a = (sw ? y : i) - gi, b = (sw ? i : y) - gj;
        if (a >= 0 && b >= 0 && a < W.gw && b < W.gh && W.g[(size_t)b * W.gw + a])
            return true;
        n += d;
        if (n >= .5f) {
            y += st;
            n -= 1.f;
        }
    }
    return false;
}
static bool lnX(float ax, float ay, float bx, float by, float cx, float cy, float dx, float dy) {
    const float ux = bx - ax, uy = by - ay, vx = dx - cx, vy = dy - cy, n = nf(ux * vy) - nf(uy * vx);
    if (n == 0)
        return false;
    const float wx = cx - ax, wy = cy - ay, p = (nf(wx * vy) - nf(wy * vx)) / n;
    if (p < 0 || p > 1)
        return false;
    const float q = (nf(wx * uy) - nf(wy * ux)) / n;
    return !(q < 0 || q > 1);
}
static bool rcLine(float x, float y, float w, float h, float fx, float fy, float tx, float ty) {
    auto sec = [&](float a, float b) {
        return (a < x ? 4 : a >= x + w ? 8 : 0) | (b < y ? 1 : b >= y + h ? 2 : 0);
    };
    const int a = sec(fx, fy), b = sec(tx, ty);
    if (!a || !b)
        return true;
    if (a & b)
        return false;
    const int c = a | b;
    return ((c & 1) && lnX(x, y, x + w, y, fx, fy, tx, ty)) ||
           ((c & 2) && lnX(x, y + h, x + w, y + h, fx, fy, tx, ty)) ||
           ((c & 4) && lnX(x, y, x, y + h, fx, fy, tx, ty)) || ((c & 8) && lnX(x + w, y, x + w, y + h, fx, fy, tx, ty));
}
bool skLine(const S &s, float fx, float fy, float tx, float ty) const {
    if (grLine(fx, fy, tx, ty))
        return true;
    bool r = false;
    skSol(s, [&](float x, float y, float w, float h) { r = r || rcLine(x, y, w, h, fx, fy, tx, ty); });
    return r;
}
bool inCam(const S &s, float x, float y, float e = 0) const {
    const float l = std::floor(s.cmx), t = std::floor(s.cmy);
    return x >= l - e && x < l + 320.f + e && y >= t - e && y < t + 180.f + e;
}
bool skSee(const S &s, const SKN &k) const {
    const float cx = k.x, cy = k.y, px = (float)s.x, py = pcY(s);
    if (k.st != 2 && !inCam(s, cx, cy) && vd2(cx, cy, px, py) > 25600.f)
        return false;
    float vx = 0.f - (py - cy), vy = px - cx;
    vnl(vx, vy, 2.f);
    return !skLine(s, cx + vx, cy + vy, px + vx, py + vy) && !skLine(s, cx - vx, cy - vy, px - vx, py - vy);
}
bool skBlk(const S &s, float x, float y) const {
    const int l = (int)(x - 3), t = (int)(y - 3);
    if (W.tile(l, t, l + 6, t + 6) || dyn(s, x - 3, y - 3, 6, 6))
        return true;
    for (auto &r : W.sbar)
        if (hit(x - 3, y - 3, 6, 6, r.x, r.y, r.w, r.h))
            return true;
    return false;
}
// 寻路（Pathfinder.orig_Find）：只取决于起点格、终点格和哪些格子是实心，算过的记下来
const SkPath *skFind(const S &s, float fx, float fy, float tx, float ty) const {
    const int bx = (int)W.bl / 8, by = (int)W.bt / 8, w = (int)(W.br - W.bl) / 8, h = (int)(W.bb - W.bt) / 8,
              ax = (int)std::floor(fx / 8.f) - bx, ay = (int)std::floor(fy / 8.f) - by,
              ex = (int)std::floor(tx / 8.f) - bx, ey = (int)std::floor(ty / 8.f) - by;
    if (ax < 0 || ay < 0 || ax >= w || ay >= h || ex < 0 || ey < 0 || ex >= w || ey >= h)
        return nullptr;
    auto mx = [](uint64_t a, uint64_t v) {
        a ^= v + 0x9e3779b97f4a7c15ull + (a << 6) + (a >> 2);
        a *= 0xff51afd7ed558ccdull;
        return a ^ a >> 32;
    };
    uint64_t key =
        mx((uint64_t)(uint32_t)(ax << 16 | ay) << 32 | (uint32_t)(ex << 16 | ey), (uint64_t)(uint32_t)(bx * 4096 + by));
    skSol(s, [&](float x, float y, float rw, float rh) {
        key = mx(key, (uint64_t)(uint32_t)((int)std::floor(x / 8.f) << 16 ^ (int)std::ceil((x + rw) / 8.f)) << 32 |
                          (uint32_t)((int)std::floor(y / 8.f) << 16 ^ (int)std::ceil((y + rh) / 8.f)));
    });
    static std::mutex mu;
    static std::unordered_map<uint64_t, const SkPath *> memo;
    std::lock_guard<std::mutex> lg(mu);
    auto it = memo.find(key);
    if (it != memo.end())
        return it->second;
    const SkPath *&out = memo[key];
    out = nullptr;
    std::vector<uint8_t> sol((size_t)w * h, 0);
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            const int a = i + (((int)W.bl - W.gx0) >> 3), b = j + (((int)W.bt - W.gy0) >> 3);
            sol[j * w + i] = a >= 0 && b >= 0 && a < W.gw && b < W.gh && W.g[(size_t)b * W.gw + a];
        }
    skSol(s, [&](float x, float y, float rw, float rh) {
        for (int i = (int)std::floor(x / 8.f); i < (int)std::ceil((x + rw) / 8.f); i++)
            for (int j = (int)std::floor(y / 8.f); j < (int)std::ceil((y + rh) / 8.f); j++)
                if (int a = i - bx, b = j - by; a >= 0 && b >= 0 && a < w && b < h)
                    sol[b * w + a] = 1;
    });
    const int st = ay * w + ax, en = ey * w + ex;
    if (sol[st] || sol[en])
        return nullptr;
    std::vector<int> cost((size_t)w * h, INT32_MAX), par((size_t)w * h, -1), ac{st};
    cost[st] = 0;
    bool ok = false;
    static const int DX[4] = {1, 0, -1, 0}, DY[4] = {0, 1, 0, -1};
    while (!ac.empty() && !ok) {
        const int v = ac.back(), vx = v % w, vy = v / w;
        ac.pop_back();
        for (int m = 0; m < 4; m++) {
            const int nx = vx + DX[m], ny = vy + DY[m];
            if (nx < 0 || ny < 0 || nx >= w || ny >= h || sol[ny * w + nx])
                continue;
            int c = 1;
            for (int n = 0; n < 4; n++) {
                const int qx = nx + DX[n], qy = ny + DY[n];
                if (qx >= 0 && qy >= 0 && qx < w && qy < h && sol[qy * w + qx]) {
                    c = 7;
                    break;
                }
            }
            if (par[v] >= 0 && nx != par[v] % w && ny != par[v] / w)
                c += 4;
            const int cv = cost[v];
            if (DY[m])
                c += (int)((float)cv * 0.5f);
            const int z = cv + c, p = ny * w + nx;
            if (cost[p] <= z)
                continue;
            cost[p] = z;
            par[p] = v;
            int lo = 0, hi = (int)ac.size() - 1, at = -1;
            while (lo <= hi) {
                const int i = lo + ((hi - lo) >> 1), o = z - cost[ac[i]];
                if (o == 0) {
                    at = i;
                    break;
                }
                if (o < 0)
                    lo = i + 1;
                else
                    hi = i - 1;
            }
            ac.insert(ac.begin() + (at >= 0 ? at : lo), p);
            if (p == en) {
                ok = true;
                break;
            }
        }
    }
    if (!ok)
        return nullptr;
    auto *P = new SkPath();
    std::vector<std::pair<float, float>> q;
    int n = 0;
    for (int p = en; p != st && n++ < 1000; p = par[p])
        q.push_back({((float)(p % w) + .5f) * 8.f + W.bl, ((float)(p / w) + .5f) * 8.f + W.bt});
    if (n >= 1000) {
        delete P;
        return nullptr;
    }
    for (int i = 1; i < (int)q.size() - 1; i++) {
        if (q.size() <= 2)
            break;
        if ((q[i].first == q[i - 1].first && q[i].first == q[i + 1].first) ||
            (q[i].second == q[i - 1].second && q[i].second == q[i + 1].second)) {
            q.erase(q.begin() + i);
            i--;
        }
    }
    std::reverse(q.begin(), q.end());
    uint64_t id = 7;
    for (auto &z : q)
        id = mx(id, (uint64_t)(uint32_t)(int)z.first << 32 | (uint32_t)(int)z.second);
    P->p = q;
    P->id = (uint32_t)id;
    return out = P;
}
void skPath(const S &s, SKN &k) const {
    k.pi = 0;
    if (auto p = skFind(s, k.x, k.y, k.lx, k.ly - 2.f)) {
        k.pt = p;
        k.fl |= SKF;
    } else
        k.fl &= ~SKF;
}
float skMag(const S &s, const SKN &k, float b) const {
    return nf(b * (vd2(k.x, k.y, (float)s.x, pcY(s)) > 12544.f ? 3.f : 1.5f));
}
void skGo(const SKN &k0, SKN &k, float m, float &x,
          float &y) const {  // 往见到人的地方去：找到了路就沿路走，没找到就直着走
    (void)k0;
    if (!(k.fl & SKF)) {
        x = k.lx - (float)k.x;
        y = k.ly - 2.f - (float)k.y;
        vnl(x, y, m);
        return;
    }
    auto &P = k.pt->p;
    while (k.pi < (int)P.size() && vd2(k.x, k.y, P[k.pi].first, P[k.pi].second) < 36.f)
        k.pi++;
    if (k.pi >= (int)P.size()) {
        x = y = 0;
        return;
    }
    x = P[k.pi].first - (float)k.x;
    y = P[k.pi].second - (float)k.y;
    vnl(x, y, m);
}
int skPatrol(const S &s, SKN &k, int i) const {  // ChoosePatrolTarget：离人最近的三个巡逻点里随便挑一个
    float D[3] = {0, 0, 0};
    std::pair<float, float> Q[3];
    int n = 0;
    const float px = (float)s.x, py = pcY(s);
    for (auto &v : W.skP[i]) {
        if (vd2(k.x, k.y, v.first, v.second) < 576.f)
            continue;
        const float d = vd2(v.first, v.second, px, py);
        for (int j = 0; j < 3; j++)
            if (d < D[j] || D[j] <= 0) {
                n++;
                for (int q = 2; q > j; q--) {
                    D[q] = D[q - 1];
                    Q[q] = Q[q - 1];
                }
                D[j] = d;
                Q[j] = v;
                break;
            }
    }
    if (n <= 0)
        return 0;
    auto &t = Q[(int)(W.skR[std::min<size_t>(k.rn, W.skR.size() - 1)] * std::min(3, n))];
    if (k.rn < 255)
        k.rn++;
    k.lx = t.first;
    k.ly = t.second;
    skPath(s, k);
    return 1;
}
// State.State = st：先收尾、再开头，协程从头来（ph 0 = 还没走第一步）。养伤的时候锁着，只有协程自己能换
void skSet(S &s, SKN &k, int i, int st, bool un = false) const {
    if ((k.st == 6 && !un) || k.st == st)
        return;
    if (k.st == 6)
        k.fl |= SKC;
    k.st = (int8_t)st;
    k.wt = 0;
    k.ph = 0;
    k.u = 0;
    if (st == 1) {
        if (!skPatrol(s, k, i))
            skSet(s, k, i, 0);
    } else if (st == 2)
        k.u = 0.6f;
    else if (st == 3) {
        k.fl |= SKW;
        k.u = -60.f;
        k.vx = k.lx - (float)k.x;
        k.vy = k.ly - 2.f - (float)k.y;
        vnl(k.vx, k.vy, -60.f);
    } else if (st == 5)
        k.fl &= ~SKSG;
    else if (st == 6)
        k.fl &= ~SKC;
}
bool skCan(const S &s, const SKN &k) const {  // CanAttack
    if (std::fabs((float)k.y - k.ly) > 24.f || std::fabs((float)k.x - k.lx) < 16.f)
        return false;
    float x = k.lx - (float)k.x, y = k.ly - 2.f - (float)k.y;
    vn(x, y);
    if (0.f - y > 0.5f || y > 0.5f)
        return false;
    return !skBlk(s, (float)k.x + sgn(k.lx - (float)k.x) * 24.f, k.y);
}
void skCo(S &s, SKN &k, int i) const {  // 各状态的协程，每帧走一步
    if (k.wt > 0) {
        k.wt -= DT;
        return;
    }
    auto wait = [&](float t) {
        k.wt = t;
        k.ph++;
    };
    if (k.st == 0) {
        if (k.ph == 2)
            return;
        if (k.ph == 1) {
            skSet(s, k, i, 1);
            return;
        }
        if (W.skP[i].empty() || !(k.fl & SKSP)) {
            k.ph = 2;
            return;
        }
        if (vd2(k.x, k.y, k.lx, k.ly - 2.f) > 64.f)
            return;
        wait(0.3f);
    } else if (k.st == 2) {
        if (!k.ph)
            wait(0.2f);
        else if (skCan(s, k))
            skSet(s, k, i, 3);
    } else if (k.st == 3) {
        if (!k.ph)
            wait(0.3f);
        else if (k.ph == 1) {
            k.ph = 2;
            k.fl &= ~SKW;
            k.u = 180.f;
            k.vx = k.lx - (float)k.x;
            k.vy = k.ly - 2.f - (float)k.y;
            vnl(k.vx, k.vy, 180.f);
        }
    } else if (k.st == 4) {
        if (!k.ph)
            wait(0.8f);
        else
            skSet(s, k, i, 0);
    } else if (k.st == 5) {
        if (!k.ph)
            wait(0.08f);
        else if (k.ph == 1) {
            k.ph = 2;
            k.fl |= SKSG;
        }
    } else if (k.st == 6) {
        if (k.ph < 4)
            wait(k.ph == 0 ? 1.f : k.ph == 1 ? 0.2f : k.ph == 2 ? 0.5f : 0.15f);
        else {
            skBlast(s, k);
            skSet(s, k, i, 7, true);
        }
    } else if (k.st == 7) {
        if (!k.ph)
            wait(0.3f);
        else
            skSet(s, k, i, 0);
    }
}
void skBlast(S &s,
             const SKN &k) const {  // 养好了炸开：40 像素以内、中间没有墙的人和西奥被推飞，裂开的墙碎掉，触碰开关亮起来
    const float X = k.x, Y = k.y;
    auto in = [&](float x, float y, float w, float h) {
        const float a = X - std::max(x, std::min(X, x + w)), b = Y - std::max(y, std::min(Y, y + h));
        return a * a + b * b < 1600.f;
    };
    const int h = ph(s);
    if (s.st == STAR ? in(s.x - 4, s.y - 10, 8, 8) : in(s.x - 4, s.y - h, 8, h))
        if (!skLine(s, X, Y, (float)s.x, pcY(s)))
            explode(s, X, Y, true);
    if (s.th && in(s.tx - 4, s.ty - 10, 8, 10) && !skLine(s, X, Y, s.tx, s.ty - 5.f) && !s.hold) {
        float a = s.tx - X, b = s.ty - 5.f - Y;
        vnl(a, b, 120.f);
        s.tvx = a;
        s.tvy = b;
    }
    for (size_t i = 0; i < W.dbk.size(); i++)
        if (W.dbk[i].ck && !(s.dbx >> i & 1) && in(W.dbk[i].r.x, W.dbk[i].r.y, W.dbk[i].r.w, W.dbk[i].r.h))
            s.dbx |= 1 << i;
    for (size_t i = 0; i < W.sw.size(); i++)
        if (!(s.swOn >> i & 1) && in(W.sw[i].first - 8, W.sw[i].second - 8, 16, 16))
            swOn(s, (int)i);
}
int skAct(S &s, SKN &k, int i, bool see) const {  // 各状态每帧做的事，返回下一个状态
    float x = 0, y = 0;
    const float X = k.x, Y = k.y;
    switch (k.st) {
    case 0: {
        if (see)
            return 2;
        if ((k.fl & SKSP) && vd2(X, Y, k.lx, k.ly - 2.f) > 64.f)
            skGo(k, k, skMag(s, k, 50.f), x, y);
        if (x == 0 && y == 0) {
            x = nf(skSin(s.sk9.c1, 0) * 6.f);
            y = nf(skSin(s.sk9.c2, 1) * 6.f);
        }
        vap(k.vx, k.vy, x, y, 200.f * DT);
        return 0;
    }
    case 1: {
        if (see)
            return 2;
        if (k.u > 0) {
            k.u -= DT;
            if (k.u <= 0) {
                const float u = k.u;
                const int r = skPatrol(s, k, i);
                k.u = u;
                return r;
            }
        } else if (vd2(X, Y, k.lx, k.ly) < 144.f)
            k.u = 0.4f;
        skGo(k, k, skMag(s, k, 25.f), x, y);
        vap(k.vx, k.vy, x, y, 600.f * DT);
        return 1;
    }
    case 2: {
        if (!see) {
            k.u -= DT;
            if (k.u < 0)
                return 0;
        } else
            k.u = 0.6f;
        skGo(k, k, skMag(s, k, 60.f), x, y);
        const float ty = k.ly - 2.f;
        if (vd2(X, Y, k.lx, ty) < 2500.f && Y < ty) {
            float a = (float)std::atan2((double)y, (double)x);
            if (Y < ty - 2.f)
                a = a + nf(adf(a, PIf / 2.f) * 0.5f);
            else if (Y > ty + 2.f)
                a = a + nf(adf(a, -PIf / 2.f) * 0.5f);
            x = nf((float)std::cos((double)a) * 60.f);
            y = nf((float)std::sin((double)a) * 60.f);
            const float o = sgn(X - k.lx) * 48.f;
            if (std::fabs(X - k.lx) < 36.f && !skBlk(s, X + o, Y) && !skBlk(s, k.lx + o, k.ly))
                x = sgn(X - k.lx) * 60.f;
        }
        vap(k.vx, k.vy, x, y, 600.f * DT);
        return 2;
    }
    case 3: {
        if (k.fl & SKW)
            return 3;
        x = k.lx - X;
        y = k.ly - 2.f - Y;
        vn(x, y);
        float a = k.vx, b = k.vy;
        vn(a, b);
        if ((float)((double)a * (double)x + (double)b * (double)y) < 0.4f)
            return 5;
        k.u = appr(k.u, 260.f, 300.f * DT);
        const float from = (float)std::atan2((double)k.vy, (double)k.vx), to = (float)std::atan2((double)y, (double)x),
                    m = 0.61086524f * DT, d = adf(from, to),
                    L = (float)std::sqrt((double)k.vx * (double)k.vx + (double)k.vy * (double)k.vy),
                    r = std::fabs(d) < m ? to
                                         : from + (d > m         ? m
                                                   : d < 0.f - m ? 0.f - m
                                                                 : d);
        k.vx = nf((float)std::cos((double)r) * L);
        k.vy = nf((float)std::sin((double)r) * L);
        vnl(k.vx, k.vy, k.u);
        return 3;
    }
    case 4:
        vap(k.vx, k.vy, 0, 0, 150.f * DT);
        return 4;
    case 5:
        vap(k.vx, k.vy, 0, 0, ((k.fl & SKSG) ? 400.f : 200.f) * DT);
        if ((float)((double)k.vx * (double)k.vx + (double)k.vy * (double)k.vy) < 400.f)
            return see ? 2 : 0;
        return 5;
    case 6:
        k.vx = appr(k.vx, 0.f, 150.f * DT);
        vap(k.vx, k.vy, 0, 0, 150.f * DT);
        return 6;
    }
    return k.st;
}
static float skSin(float c, int w) {
    static thread_local float kc[2] = {0, 0}, kv[2] = {0, 0};
    if (kc[w] != c) {
        kc[w] = c;
        kv[w] = (float)std::sin((double)c);
    }
    return kv[w];
}
bool skMV(const S &s, SKN &k, int n) const {
    const int d = n > 0 ? 1 : -1;
    for (; n; n -= d) {
        if (skBlk(s, k.x, k.y + d)) {
            k.ry = 0;
            return true;
        }
        k.y += d;
    }
    return false;
}
void skColH(S &s, SKN &k, int i, bool real,
            int sw) const {  // OnCollideH：冲着撞上先上下让 4 像素；够快就撞晕，撞到冲刺开关会按下去，裂开的墙会碎
    const int n = sgn(k.vx);
    if (k.st == 3 && real)
        if ((!skBlk(s, k.x + n, k.y + 4) && !skMV(s, k, 4)) || (!skBlk(s, k.x + n, k.y - 4) && !skMV(s, k, -4)))
            return;
    if (!((k.st == 3 || k.st == 5) && std::fabs(k.vx) >= 100.f)) {
        k.vx = nf(k.vx * -0.2f);
        return;
    }
    if (sw >= 0 && W.dsw[sw].dx == n && !W.dsw[sw].dy)
        dswPress(s, sw);
    for (size_t q = 0; q < W.dbk.size(); q++)
        if (W.dbk[q].ck && !(s.dbx >> q & 1) &&
            hit(k.x + n - 3, k.y - 7, 6, 14, W.dbk[q].r.x, W.dbk[q].r.y, W.dbk[q].r.w, W.dbk[q].r.h))
            s.dbx |= 1 << q;
    k.vx = n * -100.f;
    k.vy = nf(k.vy * 0.4f);
    skSet(s, k, i, 4);
}
void skMove(S &s, SKN &k, int i) const {
    k.rx += nf(k.vx * DT);
    int n = rnd(k.rx);
    k.rx -= n;
    for (int d = n > 0 ? 1 : -1; n; n -= d) {
        if (skBlk(s, k.x + d, k.y)) {
            k.rx = 0;
            int sw = -1;
            if (!W.tile(k.x + d - 3, k.y - 3, k.x + d + 3, k.y + 3))
                for (size_t q = 0; q < W.dsw.size() && sw < 0; q++)
                    if (!(s.dsp >> q & 1) && hit(k.x + d - 3, k.y - 3, 6, 6, W.dsw[q].r.x,
                                                 W.dsw[q].r.y + (s.dsm >> (2 * q) & 3), W.dsw[q].r.w, W.dsw[q].r.h))
                        sw = (int)q;
            skColH(s, k, i, true, sw);
            break;
        }
        k.x += d;
    }
    auto cv = [&]() {
        k.vy = nf(k.vy * (k.st == 3 ? -0.6f : -0.2f));
    };
    k.ry += nf(k.vy * DT);
    n = rnd(k.ry);
    k.ry -= n;
    for (int d = n > 0 ? 1 : -1; n; n -= d) {
        if (skBlk(s, k.x, k.y + d)) {
            k.ry = 0;
            cv();
            break;
        }
        k.y += d;
    }
    if (k.x - 3 < W.bl && k.vx < 0) {
        k.x = (int16_t)(W.bl + 3);
        skColH(s, k, i, false, -1);
    } else if (k.x + 3 > W.br && k.vx > 0) {
        k.x = (int16_t)(W.br - 3);
        skColH(s, k, i, false, -1);
    }
    if (k.y - 3 < W.bt - 8 && k.vy < 0) {
        k.y = (int16_t)(W.bt - 8 + 3);
        cv();
    } else if (k.y + 3 > W.bb && k.vy > 0) {
        k.y = (int16_t)(W.bb - 3);
        cv();
    }
}
RARE9 void skStep(S &s)
    const {  // Seeker.Update，一只一只来。碰触碰开关用的是开关自己 16×16 的框：SeekerCollider 的构造函数把传进去的 24×24 丢了
    for (int i = 0; i < W.skN; i++) {
        auto &k = s.sk9.k[i];
        if (k.fl & SKD)
            continue;
        bool see = false;
        if (k.st != 6 && (see = skSee(s, k))) {
            const float px = (float)s.x, py = pcY(s);
            k.fl |= SKSP;
            if (k.lx != px || k.ly != py) {
                k.lx = px;
                k.ly = py;
                skPath(s, k);
            }
        }
        if (int r = skAct(s, k, i, see); r != k.st)
            skSet(s, k, i, r);
        skCo(s, k, i);
        skMove(s, k, i);
        for (size_t q = 0; q < W.sw.size(); q++)
            if (!(s.swOn >> q & 1) && hit(k.x - 3, k.y - 3, 6, 6, W.sw[q].first - 8, W.sw[q].second - 8, 16, 16) &&
                inCam(s, W.sw[q].first, W.sw[q].second, 10.f))
                swOn(s, (int)q);
        k.bc = k.st == 3 && k.vx > 0 ? 1 : k.st == 3 && k.vy < 0 ? 2 : 3;
    }
    s.sk9.c1 = skWave(s.sk9.c1, 0.5f);
    s.sk9.c2 = skWave(s.sk9.c2, 0.7f);
}
static float skWave(float c, float f) {
    const float v = c + (float)(6.2831854820251465 * (double)f * (double)1.f * (double)DT);
    return (float)std::fmod((double)v + 25.132741928100586, 25.132741928100586);
}
RARE9 void skCtl(S &s) const {  // 慢动作：有怪正冲过来、离人 64 像素以内就放慢，最慢一半
    float m = -1;
    for (int i = 0; i < W.skN; i++) {
        auto &k = s.sk9.k[i];
        if ((k.fl & SKD) || k.st != 3 || (k.fl & SKW))
            continue;
        const float d = vd2((float)s.x, pcY(s), k.x, k.y);
        m = m < 0 ? d : std::min(m, d);
    }
    s.sk9.tr = appr(s.sk9.tr, m < 0 ? 1.f : nf(clp((m - 256.f) / 3840.f, 0.f, 1.f) * 0.5f) + 0.5f, 4.f * DT);
}
// 人碰到它：晕着的弹开人、自己也被推走；别的状态碰身子就死；从上面踩到头顶弹起，它进养伤
RARE9 bool skHurt(S &s) const {
    for (int i = 0; i < W.skN; i++) {
        auto &k = s.sk9.k[i];
        if (!(k.fl & SKC) || (k.fl & SKD))
            continue;
        const float X = k.x, Y = k.y, bx = k.bc == 0 ? -8.f : k.bc == 1 ? -10.f : -6.f, bw = k.bc == 3 ? 12.f : 16.f;
        auto on = [&](float x, float y, float w, float h) {
            const bool z = s.st == STAR;
            return hit(z ? s.x - 3 : s.x - 4,
                       z        ? s.y - 9
                       : s.duck ? s.y - 6
                                : s.y - 11,
                       z ? 6 : 8,
                       z        ? 6
                       : s.duck ? 4
                                : 9,
                       x, y, w, h);
        };
        const bool body = on(X - 6, Y - 2, 12, 8), head = on(X + bx, Y - 8, bw, 6);
        if (body) {
            if (k.st != 4) {
                die(s);
                return true;
            }
            for (int q = 0; q < (head ? 2 : 1); q++) {
                pointBounce(s, X + bx + bw / 2, Y - 5);
                float a = X + bx + bw / 2 - (float)s.x, b = Y - 5 - hcY(s);
                vnl(a, b, 100.f);
                k.vx = a;
                k.vy = b;
            }
        } else if (head) {
            bounceUp(s, Y - 2);
            frz(s, 9);
            float a = X - (float)s.x, b = Y + 2 - hcY(s);
            vnl(a, b, 200.f);
            k.vx = a;
            k.vy = b;
            skSet(s, k, i, 6);
        }
    }
    return false;
}
// 西奥碰到它（Hold.CheckAgainstColliders → Seeker.OnHoldable）
RARE9 void skTheo(S &s) const {
    if (s.tsw > 0)
        s.tsw -= DT;
    auto on = [&](int i) {
        auto &k = s.sk9.k[i];
        return (k.fl & SKC) && !(k.fl & SKD) && hit(s.tx - 4, s.ty - 10, 8, 10, k.x - 6, k.y - 2, 12, 8);
    };
    for (int i = 0; i < W.skN; i++) {
        if (!on(i))
            continue;
        auto &k = s.sk9.k[i];
        auto push = [&]() {
            skSet(s, k, i, 4);
            float a = (float)k.x - s.tx, b = (float)k.y - (s.ty - 5.f);
            vnl(a, b, 120.f);
            k.vx = a;
            k.vy = b;
        };
        if (k.st != 6 && !s.hold && (s.tvx != 0 || s.tvy != 0) && s.thk != i + 1) {
            float a = s.tx - (float)k.x, b = s.ty - 5.f - (float)k.y;
            vnl(a, b, 120.f);
            s.tvx = a;
            s.tvy = b;
            push();
        } else if ((k.st == 3 || k.st == 5) && s.hold && s.gh < 0) {
            if (!s.thk) {
                s.tsw = 0.1f;
                s.thk = (int8_t)(i + 1);
                release(s, 0.8f * sgn(k.vx));
                s.tvy = -0.25f * 200.f;
                s.tnog = 0.1f;
            }
            push();
        }
    }
    if (s.thk && s.tsw <= 0 && !(s.thk <= W.skN && on(s.thk - 1)))
        s.thk = 0;
}
// ---- 神庙门：冲刺开关按下去，最近的那扇还没被认领的门 0.2 + 0.2 秒后打开；身后的门等人（和西奥）整个过去 4 像素就关上
RARE9 void swGate(S &s, int i,
                  bool upd) const {  // upd：开关自己更新时按下的，排在它前面的门这一帧已经更新过了，晚一帧开始数
    const auto &B = W.dsw[i];
    auto op = [&](size_t g) {
        s.g[g].ph = upd && W.gates[g].ord < B.ord ? -1 : 1;
        s.g[g].t = 0.2f;
    };
    auto fre = [&](size_t g) {
        return W.gates[g].type == 3 && !s.g[g].open && !s.g[g].ph;
    };
    if (B.all) {
        for (size_t g = 0; g < W.gates.size(); g++)
            if (fre(g))
                op(g);
        return;
    }
    int b = -1;
    float bd = 0;
    const float x = B.r.x + 6 * B.dx, y = B.r.y + 6 * B.dy;
    for (size_t g = 0; g < W.gates.size(); g++)
        if (fre(g)) {
            const float d = vd2(x, y, W.gates[g].x, W.gates[g].y);
            if (b < 0 || d < bd) {
                b = (int)g;
                bd = d;
            }
        }
    if (b >= 0)
        op(b);
}
void gtShut(S &s, int i) const {
    auto &g = s.g[i];
    const auto &G = W.gates[i];
    g.open = false;
    g.ph = 0;
    float dummy = 0;
    (void)dummy;
    int X = (int)G.x, Y = (int)G.y - 64;
    plat(s, X, Y, 8, 64, 0, 0, 2, 0, (int)G.h);
    g.h = G.h;
}  // SetHeight：一块 64 高的从上面压下来，门里的东西往下推
RARE9 void gtUpd(S &s, int i) const {
    auto &g = s.g[i];
    const auto &G = W.gates[i];
    if (G.type == 3) {
        if (g.open || !g.ph)
            return;
        if (g.ph < 0) {
            g.ph = 1;
            return;
        }
        g.t -= DT;
        if (g.t > 0)
            return;
        if (g.ph == 1) {
            g.ph = 2;
            g.t = 0.2f;
        } else {
            g.open = true;
            g.h = 0;
        }
    } else if (g.ph == 1 && s.x - 4 > G.x + 12 && (G.type != 5 || (s.th && s.tx - 4 > G.x + 12)))
        gtShut(s, i);
}
