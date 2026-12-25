// 雪球（Snowball，第 4、7 章）：照规则算，跟着镜头和人走。lite2.hpp 在 LSim 里面 include 这一份（osh.inc 之后）
// 碰到触发区以后下一帧出来：从镜头右边外 10 像素、人的中心那么高的地方，每帧往左 3.33 像素、上下晃 4 像素；出了镜头左边 60 像素再等 0.8 秒重来。只在 ext 给了 snb 时自己算（W.snS），算不对就退回照底稿的表
enum { NON = 1, NCO = 2, NPD = 4 };  // SNB.fl：在场、碰得到、下一帧才出来
void snReset(S &s) const {
    auto &o = s.sn9;
    if ((float)s.x + 4.f < W.br - 64.f) {
        o.fl |= NCO;
        o.rt = 0;
        o.x = std::floor(s.cmx) + 320.f + 10.f;
        o.ay = pcY(s);
        o.sc = 0;
        o.y = o.ay;
    } else
        o.rt = 0.05f;
}
RARE9 void snNew(S &s) const {
    auto &o = s.sn9;
    o = SNB{};
    o.fl = NON | NCO;
    snReset(s);
}
RARE9 void snUpd(S &s) const {  // Snowball.Update，深度 -12500，排在最后
    auto &o = s.sn9;
    if (!(o.fl & NON))
        return;
    static const double P4 = 25.132741928100586;
    const float v = nf(o.sc + (float)(6.2831854820251465 * 0.5 * (double)DT));
    o.sc = (float)std::fmod((double)v + P4, P4);
    o.x -= nf(200.f * DT);
    o.y = nf(o.ay + nf(4.f * (float)std::sin((double)o.sc)));
    if (o.x < std::floor(s.cmx) - 60.f) {
        o.rt += DT;
        if (o.rt >= 0.8f)
            snReset(s);
    }
}
// 人碰到它：身子碰到就死；踩到头顶那一条弹起来，它就碎了
bool snHit(S &s, float hx, float ht, float hw, float hh) const {
    auto &o = s.sn9;
    if ((o.fl & (NON | NCO)) != (NON | NCO))
        return false;
    if (hit(hx, ht, hw, hh, o.x - 5.f, o.y - 2.f, 12.f, 9.f)) {
        die(s);
        return true;
    }
    if (hit(hx, ht, hw, hh, o.x - 6.f, o.y - 8.f, 16.f, 6.f)) {
        o.fl &= ~NCO;
        bounceUp(s, o.y - 4.f);
        frz(s, 6);
    }
    return false;
}
void snTrig(S &s) const {
    auto &o = s.sn9;
    if (o.fl & (NON | NPD))
        return;
    const int h = s.st == STAR ? 8 : ph(s);
    for (auto &r : W.wat)
        if (hit(s.x - 4, s.st == STAR ? s.y - 10 : s.y - h, 8, h, r.x, r.y, r.w, r.h)) {
            o.fl |= NPD;
            return;
        }
}
