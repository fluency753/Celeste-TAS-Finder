// 束搜索用的几样存放：大块数组（大页）、状态池（每个状态只占这间房用得到的那么长）、去重表、回溯链、排序。只管怎么存、怎么排，不改搜索结果
#pragma once
#include <sys/mman.h>
#include <cstdint>
#include <cstring>
#include <new>
#include <vector>
#include <algorithm>
#include <immintrin.h>
#ifdef __SANITIZE_ADDRESS__  // 检查用的编译（-fsanitize=address）：每个状态后面留一大段禁区，读写到截掉的字段就当场报错
#include <sanitizer/asan_interface.h>
#define POIS(p, n) __asan_poison_memory_region((p), (n))
#define REDZ ((sizeof(Node) + 63) & ~(size_t)63)
#else
#define POIS(p, n) ((void)0)
#define REDZ ((size_t)0)
#endif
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
// 整状态拷贝：两头都按 64 字节对齐，长度是 64 的倍数
inline void cpy64(void *d, const void *s, size_t by, size_t us) {
    char *a = (char *)d;
    const char *b = (const char *)s;  // by 整块长度，us 真正用到的长度
#ifdef __SANITIZE_ADDRESS__
    std::memcpy(a, b, us);
#elif defined(__AVX__)
    for (size_t i = 0; i < by; i += 64) {
        __m256i x = _mm256_load_si256((const __m256i *)(b + i)), y = _mm256_load_si256((const __m256i *)(b + i + 32));
        _mm256_store_si256((__m256i *)(a + i), x);
        _mm256_store_si256((__m256i *)(a + i + 32), y);
    }
#else
    std::memcpy(a, b, us);
#endif
}
inline void pre64(const void *s, size_t by) {
    for (size_t i = 0; i < by; i += 64)
        _mm_prefetch((const char *)s + i, _MM_HINT_T0);
}
// 去重表：开放寻址，只存 64 位摘要；先 pre 再过一会儿 add，就不用等内存
struct Seen {
    Big b;
    size_t mask = 0, n = 0, lim = 0;
    bool z = false;
    uint64_t *d() const { return (uint64_t *)b.p; }
    void start(size_t want) {
        size_t c = 1 << 12;
        while (c < want * 2)
            c *= 2;
        if (c * 8 > b.len)
            b.make(c * 8);
        std::memset(b.p, 0, c * 8);
        mask = c - 1;
        n = 0;
        lim = c * 5 / 8;
        z = false;
    }
    void pre(uint64_t k) const { _mm_prefetch((const char *)(d() + (k & mask)), _MM_HINT_T0); }
    bool add(uint64_t k) {
        if (!k) {
            bool o = !z;
            z = true;
            return o;
        }
        uint64_t *t = d();
        size_t i = k & mask;
        while (t[i]) {
            if (t[i] == k)
                return false;
            i = (i + 1) & mask;
        }
        t[i] = k;
        if (++n > lim)
            grow();
        return true;
    }
    void grow() {
        Big o;
        o.swap(b);
        size_t c = mask + 1;
        b.make(c * 16);
        mask = c * 2 - 1;
        lim = c * 5 / 4;
        uint64_t *t = d(), *s = (uint64_t *)o.p;
        for (size_t j = 0; j < c; j++)
            if (s[j]) {
                size_t i = s[j] & mask;
                while (t[i])
                    i = (i + 1) & mask;
                t[i] = s[j];
            }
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
// 挑选用的排序：先按格子的高位分桶，桶里再排；和整个排一遍的结果一样（比较到最后一项，没有并列）
struct K9 {
    uint64_t c, ex;
    float sc;
    uint32_t i;
};
struct O9 {
    uint64_t k, ex;
    float sc;
    uint32_t i;
};  // O9.k = 格内名次 << 32 | 分数（倒过来，越大越靠前）
inline uint32_t dsc(float f) {
    f += 0.f;
    uint32_t u;
    std::memcpy(&u, &f, 4);
    return u >> 31 ? u : 0x7fffffffu - u;
}
inline bool ltK(const K9 &a, const K9 &b) {
    if (a.c != b.c)
        return a.c < b.c;
    if (a.sc != b.sc)
        return a.sc > b.sc;
    return a.ex < b.ex;
}
inline bool ltO(const O9 &a, const O9 &b) {
    return a.k != b.k ? a.k < b.k : a.ex < b.ex;
}
}  // namespace beam2
