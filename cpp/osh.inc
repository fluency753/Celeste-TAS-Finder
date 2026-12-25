// 大堂经理（AngryOshiro）和他引起的慢动作：照规则算，跟着镜头和人走。lite2.hpp 在 LSim 里面 include 这一份（seek.inc 之后）
// 只在 ext 给了 osh 时自己算（W.osS）；算不对时 fp.cpp 退回老做法（照人类那一遍的表）。冲过去出了屏幕、或者被踩了掉出去，下一轮从那一刻重新数：前面镜头快一点，后面他就早来一点
enum {
    OON = 1,
    OVI = 2,
    OCO = 4,
    ODR = 8,
    ORS = 16,
    OLV = 32,
    OPD = 64
};  // OSB.fl：在场、看得见、有碰撞、等着重新出现、正在重新出现、走人、下一帧才出来
static float osDT(const S &s) {
    return s.os9.tr == 1.f ? 0.0166667f : 0.0166667f * s.os9.tr;
}
static float cmap(float v, float a, float b, float c, float d) {
    return nf(clp((v - a) / (b - a), 0.f, 1.f) * (d - c)) + c;
}
static float osCX(const OSB &o) {
    return o.x + ((o.cx - 14.f) + 14.f);
}  // 圆的中心
void osRate(S &s) const {
    auto &o = s.os9;
    o.tr = 1.f;
    if (!(o.fl & OON) || o.st != 2 || !(o.spd > 200.f))
        return;
    const float cx = osCX(o), px = (float)s.x;
    if (cx < px + 4.f)
        o.tr =
            lrp(cmap(px - cx, 30.f, 80.f, 0.5f, 1.f), 1.f, cmap(std::fabs(pcY(s) - (o.y + 4.f)), 32.f, 48.f, 0.f, 1.f));
}  // 冲过来、离人近就放慢，最慢一半
static void osSet(OSB &o, int st) {
    if (o.st == st)
        return;
    o.st = (int8_t)st;
    o.ph = 0;
    o.wt = 0;
    if (st == 2)
        o.spd = 0;
    if (st == 5)
        o.fl &= ~ORS;
}
float osTY(const S &s) const {
    return clp(pcY(s), W.bt + 8.f, W.bb - 8.f);
}
void osNew(S &s) const {
    auto &o = s.os9;
    const float ta = o.ta, tr = o.tr;
    o = OSB{};
    o.ta = ta;
    o.tr = tr;
    o.x = W.bl - 32.f;
    o.y = osTY(s);
    o.fl = OON | OCO;
    o.st = 4;
}
RARE9 void osUpd(S &s) const {  // AngryOshiro.Update，排在所有东西后面（深度 -12500）
    auto &o = s.os9;
    o.ta += DT;
    if (!(o.fl & OON))
        return;
    const float L = std::floor(s.cmx);
    int r = o.st;
    if (o.fl & ORS) {
        o.an += DT;
        if (o.an >= 0.06f) {
            o.af++;
            o.an -= 0.06f;
            if (o.af >= 13)
                o.fl &= ~ORS;
        }
    }
    auto out = [&]() {
        if (o.fl & OLV) {
            o.fl = 0;
            return;
        }
        o.x = L + -48.f;
        o.off = -48.f;
        o.fl |= ODR;
        o.fl &= ~OVI;
        r = 0;
    };
    switch (o.st) {
    case 0:
        if ((o.fl & ODR) && o.off >= 0.f) {
            o.cx = -48.f;
            o.fl |= OVI | ORS;
            o.fl &= ~ODR;
            o.an = 0;
            o.af = 0;
        }
        o.off = appr(o.off, 20.f, nf(80.f * DT));
        o.x = L + o.off;
        o.cx = appr(o.cx, 3.f, nf(DT * 128.f));
        if (o.fl & OVI)
            o.fl |= OCO;
        else
            o.fl &= ~OCO;
        if (!(o.fl & ORS))
            o.y = appr(o.y + 4.f, osTY(s), nf(o.yap * DT)) - 4.f;
        break;
    case 1:
        o.off = appr(o.off, 0.f, nf(40.f * DT));
        o.x = L + o.off;
        o.y = appr(o.y + 4.f, osTY(s), nf(30.f * DT)) - 4.f;
        break;
    case 2:
        o.x += nf(o.spd * DT);
        o.spd = appr(o.spd, 500.f, nf(2000.f * DT));
        if (o.x >= L + 320.f + 48.f)
            out();
        break;
    case 4:
        if ((s.vx != 0 || s.vy != 0) && (float)s.x > W.bl + 48.f)
            r = 0;
        break;
    case 5:
        o.x += nf(100.f * DT);
        o.y += nf(200.f * DT);
        if (o.y + -10.f > W.bb + 20.f)
            out();
        break;
    }
    if (!(o.fl & OON)) {
        o.tr = 1.f;
        return;
    }
    if (r != o.st)
        osSet(o, r);
    static const float CW[5] = {1.f, 2.f, 3.f, 2.f, 3.f};  // A 面每轮等的秒数；别的面都是 1 秒
    if (o.wt > 0)
        o.wt -= DT;
    else if (o.st == 0) {
        if (!o.ph) {
            o.wt = W.osM ? CW[o.ai] : 1.f;
            o.ph = 1;
        } else if (o.ph == 1) {
            if (W.osM)
                o.ai = (int8_t)((o.ai + 1) % 5);
            o.fl &= ~ORS;
            o.wt = 0.7f;
            o.ph = 2;
        } else
            osSet(o, 1);
    } else if (o.st == 1) {
        if (!o.ph) {
            frz(s, 3);
            o.wt = 0.3f;
            o.ph = 1;
        } else
            osSet(o, 2);
    }
    if (!(o.fl & ODR)) {
        if (o.x > W.bl - 14.f)
            o.fl |= OVI;
        else
            o.fl &= ~OVI;
    }
    o.yap = appr(o.yap, 100.f, nf(300.f * DT));
    osRate(s);
}
// 人碰到他（排在人移动之后、他更新之前）：冲过来时踩头顶弹起，别处碰到就死
bool osHit(S &s, float hx, float ht, float hw, float hh) const {
    auto &o = s.os9;
    if (!(o.fl & OON) || !(o.fl & OCO))
        return false;
    if (o.st == 2 && s.y - 2 <= o.y - 10.f + 6.f && hit(hx, ht, hw, hh, o.x - 11.f, o.y - 11.f, 28.f, 6.f)) {
        osSet(o, 5);
        bounceUp(s, o.y - 10.f + 2.f);
        frz(s, 12);
        return false;
    }
    if (o.st == 5)
        return false;
    const float X = o.x + o.cx, Y = o.y + 4.f, nx = std::max(hx, std::min(X, hx + hw)),
                ny = std::max(ht, std::min(Y, ht + hh));
    if ((X - nx) * (X - nx) + (Y - ny) * (Y - ny) < 196.f && (osCX(o) < (float)s.x + 4.f || !(o.fl & ORS))) {
        die(s);
        return true;
    }
    return false;
}
void osTrig(S &s) const {
    auto &o = s.os9;
    if ((o.fl & (OON | OPD)) || W.osG.w <= 0)
        return;
    const int h = s.st == STAR ? 8 : ph(s);
    if (hit(s.x - 4, s.st == STAR ? s.y - 10 : s.y - h, 8, h, W.osG.x, W.osG.y, W.osG.w, W.osG.h))
        o.fl |= OPD;
}
// 会动的灰尘球按关卡时钟走：慢动作的地方和底稿不一样，就不能按“第几帧”查表，按时钟找到前后两行，中间取比例
bool osTrk(const S &s, float x, float y, float w, float h) const {
    if (W.trk.empty())
        return false;
    const auto &C = W.osC;
    const int n = (int)std::min(W.trk.size(), C.size());
    if (n < 2)
        return W.trkHit(s.igt - 1 - s.t0 + W.trkOff, x, y, w, h);
    const float t = s.os9.ta;
    int r = std::min(n - 1, std::max(0, s.igt - 1 - s.t0 + W.trkOff));
    while (r > 0 && C[r] > t + 1e-5f)
        r--;
    while (r + 1 < n && C[r + 1] <= t + 1e-5f)
        r++;
    const float f = r + 1 < n && C[r + 1] > C[r] ? (t - C[r]) / (C[r + 1] - C[r]) : 0;
    auto &A = W.trk[r], &B = W.trk[std::min(r + 1, n - 1)];
    for (size_t i = 0; i < A.size(); i++) {
        float X = A[i].x, Y = A[i].y;
        if (f > .002f && i < B.size() && B.size() == A.size() && std::fabs(B[i].x - X) + std::fabs(B[i].y - Y) < 24) {
            X += (B[i].x - X) * f;
            Y += (B[i].y - Y) * f;
        }
        if (A[i].rot ? World::cirHit(X, Y, x, y, w, h) : World::spinHit(X, Y, x, y, w, h))
            return true;
    }
    return false;
}
