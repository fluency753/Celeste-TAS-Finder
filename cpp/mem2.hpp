// 束搜索用的几样存放：大块数组（大页）、状态池（每个状态只占这间房用得到的那么长）、去重、回溯链、排序。只管怎么存、怎么排，不改搜索结果
#pragma once
#include <sys/mman.h>
#include <cstdint>
#include <cstring>
#include <new>
#include <vector>
#include <algorithm>
#include <immintrin.h>
namespace beam2 {
// 大块内存：2 MB 对齐，请内核给大页（随机访问时少查页表）。没碰过的地方不占内存
struct Big {
    char *p = nullptr;
    char *raw = nullptr;
    size_t len = 0;
    Big() {}
    Big(const Big &) = delete;
    Big &operator=(const Big &) = delete;
    ~Big() { drop(); }
    static const size_t M = (size_t)2 << 20;
    void drop() {
        if (raw)
            munmap(raw, len + M);
        p = raw = nullptr;
        len = 0;
    }
    void make(size_t by) {
        drop();
        len = (by + M - 1) & ~(M - 1);
        void *q = mmap(nullptr, len + M, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        if (q == MAP_FAILED) {
            len = 0;
            throw std::bad_alloc();
        }
        raw = (char *)q;
        p = (char *)(((uintptr_t)q + M - 1) & ~(uintptr_t)(M - 1));
        madvise(p, len, MADV_HUGEPAGE);
    }
    void swap(Big &o) {
        std::swap(p, o.p);
        std::swap(raw, o.raw);
        std::swap(len, o.len);
    }
};
template <class T>
struct Arr {
    Big b;
    size_t n = 0, cap = 0;
    T *d() const { return (T *)b.p; }
    T &operator[](size_t i) const { return ((T *)b.p)[i]; }
    void need(size_t k) {
        if (k <= cap)
            return;
        Big q;
        q.make(std::max(k, cap * 2) * sizeof(T));
        if (n)
            std::memcpy(q.p, b.p, n * sizeof(T));
        b.swap(q);
        cap = b.len / sizeof(T);
    }
    void add(const T &v) {
        if (n == cap)
            need(n + 1);
        ((T *)b.p)[n++] = v;
    }
};
// 状态分段存：完整的状态按 64 字节一行看，这间房用得到的行挑出来挨着存。run 是用得到的一段段行，by 是存一个要几个字节
struct Lay {
    struct Run {
        uint32_t at, n;
    } r[24];
    int k = 0;
    size_t by = 0;
    void add(size_t a, size_t b) {
        a &= ~(size_t)63;
        b = (b + 63) & ~(size_t)63;
        if (k && a <= r[k - 1].at + r[k - 1].n) {
            if (b > r[k - 1].at + r[k - 1].n)
                r[k - 1].n = (uint32_t)(b - r[k - 1].at);
        } else
            r[k++] = {(uint32_t)a, (uint32_t)(b - a)};
        by = 0;
        for (int i = 0; i < k; i++)
            by += r[i].n;
    }  // 段要从前往后加
    static void cp(char *a, const char *b, size_t n) {
#ifdef __AVX__
        for (size_t i = 0; i < n; i += 64) {
            __m256i x = _mm256_load_si256((const __m256i *)(b + i)),
                    y = _mm256_load_si256((const __m256i *)(b + i + 32));
            _mm256_store_si256((__m256i *)(a + i), x);
            _mm256_store_si256((__m256i *)(a + i + 32), y);
        }
#else
        std::memcpy(a, b, n);
#endif
    }
    void pack(void *d, const void *s) const {
        char *a = (char *)d;
        for (int i = 0; i < k; a += r[i++].n)
            cp(a, (const char *)s + r[i].at, r[i].n);
    }
    void open(void *d, const void *s) const {
        const char *b = (const char *)s;
        for (int i = 0; i < k; b += r[i++].n)
            cp((char *)d + r[i].at, b, r[i].n);
    }
    void copy(void *d, const void *s) const {
        for (int i = 0; i < k; i++)
            cp((char *)d + r[i].at, (const char *)s + r[i].at, r[i].n);
    }
};
inline void pre64(const void *s, size_t by) {
    for (size_t i = 0; i < by; i += 64)
        _mm_prefetch((const char *)s + i, _MM_HINT_T0);
}
inline void pre64b(const void *s, size_t by) {
    for (size_t i = 0; i < by; i += 64)
        _mm_prefetch((const char *)s + i, _MM_HINT_T1);
}
// 去重：摘要相同的只留名次最靠前的父亲走出来的那个。先按摘要高位分 256 堆，堆里用小表查（表一直在一级缓存里），不用在一张大表里到处跳
struct Uniq {
    struct E {
        uint64_t x;
        uint32_t i, p;
    };
    Arr<E> t;
    std::vector<uint64_t> h;
    std::vector<E *> g;
    std::vector<char> du;
    uint32_t cnt[257];
    void clear() { std::memset(cnt, 0, sizeof cnt); }
    static size_t hi(uint64_t x) { return (size_t)(x >> 56) + 1; }
    void run(const Arr<uint64_t> &ex, const Arr<uint32_t> &par,
             std::vector<uint32_t> &u) {  // cnt[hi(x)] 加的时候就数好；u：留下来的下标，从小到大
        const size_t n = ex.n;
        const uint64_t *e = ex.d();
        const uint32_t *pp = par.d();
        t.need(n);
        E *a = t.d();
        uint32_t mx = 0;
        for (int q = 1; q <= 256; q++)
            mx = std::max(mx, cnt[q]);
        for (int q = 1; q <= 256; q++)
            cnt[q] += cnt[q - 1];
        for (size_t i = 0; i < n; i++)
            a[cnt[hi(e[i]) - 1]++] = {e[i], (uint32_t)i, pp[i]};  // 堆里还是原来的先后；做完 cnt[q] 是第 q 堆的末尾
        du.assign(n, 0);
        size_t lo = 0;
        for (int q = 0; q < 256; q++) {
            const size_t to = cnt[q], m = to - lo;
            size_t c = 64;
            while (c < m * 2)
                c *= 2;
            if (h.size() < c) {
                h.resize(c);
                g.resize(c);
            }
            std::memset(h.data(), 0, c * 8);
            uint64_t *k = h.data();
            E **w = g.data();
            E *z = nullptr;
            auto two = [&](E *&o, E *v) {
                if (v->p < o->p) {
                    du[o->i] = 1;
                    o = v;
                } else
                    du[v->i] = 1;
            };
            for (; lo < to; lo++) {
                const uint64_t x = a[lo].x;
                if (!x) {
                    if (z)
                        two(z, a + lo);
                    else
                        z = a + lo;
                    continue;
                }
                size_t i = x & (c - 1);
                while (k[i] && k[i] != x)
                    i = (i + 1) & (c - 1);
                if (k[i])
                    two(w[i], a + lo);
                else {
                    k[i] = x;
                    w[i] = a + lo;
                }
            }
        }
        u.resize(n);
        size_t m = 0;
        for (size_t i = 0; i < n; i++) {
            u[m] = (uint32_t)i;
            m += !du[i];
        }
        u.resize(m);
    }
};
// 回溯链：每个活着的状态一条记录 → 上一帧那条；没有后代、也没被记下的随时回收
struct Back {
    static const uint32_t NIL = 0xffffffffu;
    struct Rec {
        uint32_t par;
        uint16_t a, rc;
    };
    std::vector<Rec> r;
    std::vector<uint32_t> fre;
    uint32_t nroot = 0;
    void roots(size_t k) {
        nroot = (uint32_t)k;
        for (size_t i = 0; i < k; i++)
            r.push_back({NIL, 0, 2});
    }  // 起点永远不收
    uint32_t mk(uint32_t par, uint16_t a) {
        r[par].rc++;
        uint32_t k;
        if (!fre.empty()) {
            k = fre.back();
            fre.pop_back();
            r[k] = {par, a, 1};
        } else {
            k = (uint32_t)r.size();
            r.push_back({par, a, 1});
        }
        return k;
    }
    uint32_t pin(uint32_t k) {
        r[k].rc++;
        return k;
    }
    void rel(uint32_t k) {
        while (k != NIL && !--r[k].rc) {
            uint32_t p = r[k].par;
            fre.push_back(k);
            k = p;
        }
    }
};
// 挑选用的排序：格子、分数、摘要三级；先按格子的高位分两遍桶，桶里剩两三个再排，和整个排一遍的结果一样（比较到最后一项，没有并列）
struct O9 {
    uint64_t k, ex;
    float sc;
    uint32_t i;
};  // k = 格内名次 << 32 | 分数（倒过来，越大越靠前）
inline uint32_t dsc(float f) {
    f += 0.f;
    uint32_t u;
    std::memcpy(&u, &f, 4);
    return u >> 31 ? u : 0x7fffffffu - u;
}
inline float und(uint32_t d) {
    d = d >> 31 ? d : 0x7fffffffu - d;
    float f;
    std::memcpy(&f, &d, 4);
    return f;
}
struct K9 {
    uint64_t c;
    uint32_t d, i;
};
struct LtK {
    const uint64_t *ex;
    bool operator()(const K9 &a, const K9 &b) const {
        if (a.c != b.c)
            return a.c < b.c;
        if (a.d != b.d)
            return a.d < b.d;
        return ex[a.i] < ex[b.i];
    }
};
struct Sort9 {
    Arr<K9> a, b;
    std::vector<uint32_t> h;
    template <class F>
    void run(const std::vector<uint32_t> &U, const uint64_t *ce, const float *sc, const uint64_t *ex,
             F f) {  // 排好的一段一段交给 f(起, 止)：一段里格子是全的
        const size_t n = U.size();
        a.need(n);
        K9 *x = a.d();
        uint32_t c1[257] = {};
        const LtK lt{ex};
        for (uint32_t i : U)
            c1[(ce[i] >> 56) + 1]++;
        for (int q = 0; q < 256; q++)
            c1[q + 1] += c1[q];
        for (uint32_t i : U)
            x[c1[ce[i] >> 56]++] = {ce[i], dsc(sc[i]), i};
        for (size_t q = 0, lo = 0; q < 256; q++) {
            const size_t hi = c1[q], m = hi - lo;
            if (!m)
                continue;
            int bt = 0;
            while (bt < 12 && (m >> bt) > 2)
                bt++;
            const int sh = 56 - bt;
            const size_t nb = (size_t)1 << bt, mk = nb - 1;
            b.need(m);
            K9 *y = b.d();
            h.assign(nb + 1, 0);
            uint32_t *c = h.data();
            for (size_t i = lo; i < hi; i++)
                c[(x[i].c >> sh & mk) + 1]++;
            for (size_t i = 0; i < nb; i++)
                c[i + 1] += c[i];
            for (size_t i = lo; i < hi; i++)
                y[c[x[i].c >> sh & mk]++] = x[i];
            for (size_t k = 0, s = 0; k < nb; k++) {
                const size_t e = c[k];
                if (e - s > 24)
                    std::sort(y + s, y + e, lt);
                else
                    for (size_t i = s + 1; i < e; i++)
                        if (lt(y[i], y[i - 1])) {
                            const K9 v = y[i];
                            size_t j = i;
                            do {
                                y[j] = y[j - 1];
                                j--;
                            } while (j > s && lt(v, y[j - 1]));
                            y[j] = v;
                        }
                s = e;
            }
            f(y, y + m);
            lo = hi;
        }
    }
};
inline bool ltO(const O9 &a, const O9 &b) {
    return a.k != b.k ? a.k < b.k : a.ex < b.ex;
}
}  // namespace beam2
