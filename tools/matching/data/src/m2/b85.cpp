#include "matching.h"

struct NetCar_456e40
{
    int f0;
    float f4;
    float f8;
    float a;
    float b;
    float f14;
    float c;
    unsigned int flags;
    unsigned int value;
};

struct Net_456e40
{
    NetCar_456e40 cars[4];
};

extern char g_5a9204[];
int FUN_580f92(const char *, ...);

static __forceinline unsigned short FloatToHalf_456e40(float f)
{
    int bits = *(int *)&f;
    int exp = ((bits >> 23) & 0xff) - 0x7f;
    int sign = bits & 0x80000000;
    int mant = bits & 0x7fffff;
    if (exp != -0x7f)
        mant |= 0x800000;
    if (exp < -0x19)
        return 0;
    if (exp > 6)
    {
        FUN_580f92(g_5a9204);
        return 0xffff;
    }
    unsigned short h = ((exp + 0x19) << 10) | ((mant >> 13) & 0x3ff);
    if (sign)
        h |= 0x8000;
    return h;
}

// NONMATCHING: PC inlines both delta conversions and passes buf in eax.
int FUN_456e40(Net_456e40 *n, unsigned char *buf)
{
    unsigned char *p = buf;
    NetCar_456e40 *c = n->cars;
    for (int i = 4; i; i--, c++)
    {
        unsigned short h = FloatToHalf_456e40(c->a);
        p[0] = (unsigned char)h;
        p[1] = (unsigned char)(h >> 8);
        p += 2;
        h = FloatToHalf_456e40(c->b);
        p[0] = (unsigned char)h;
        p[1] = (unsigned char)(h >> 8);
        p += 2;
        h = (unsigned short)c->c;
        p[0] = (unsigned char)h;
        p[1] = (unsigned char)(h >> 8);
        p += 2;
        unsigned int v = ((c->flags & 1) << 24) | c->value;
        p[0] = (unsigned char)v;
        p[1] = (unsigned char)(v >> 8);
        p[2] = (unsigned char)(v >> 16);
        p[3] = (unsigned char)(v >> 24);
        p += 4;
    }
    float f = n->cars[3].f4;
    unsigned int v = *(unsigned int *)&f;
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
    p += 4;
    f = n->cars[3].f8;
    v = *(unsigned int *)&f;
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
    p += 4;
    unsigned short h = (unsigned short)n->cars[3].f14;
    p[0] = (unsigned char)h;
    p[1] = (unsigned char)(h >> 8);
    return p - buf + 2;
}

struct Peer_7de420
{
    int id;
    char pad4[0x20 - 4];
    unsigned char seq;
    char pad21[0x24 - 0x21];
    unsigned int ack;
    unsigned int t28;
    int v2c;
    char pad30[0x40 - 0x30];
    unsigned char b40;
    char pad41[0x44 - 0x41];
    int v44;
    unsigned int t48;
    char pad4c[0x5c - 0x4c];
    unsigned char b5c;
    char pad5d[0x60 - 0x5d];
    float progress;
    char pad64[0x6c - 0x64];
};

extern unsigned int g_7de418;
extern Peer_7de420 g_7de420[];
union RaceClock_457600
{
    int ticks;
    unsigned short words[2];
};
extern RaceClock_457600 g_7f1938_clock;
extern unsigned char g_7dd138;

static inline int FindPeer_457600(int id)
{
    for (unsigned int i = 0; i < g_7de418; i++)
    {
        if (id == g_7de420[i].id)
            return i;
    }
    return -1;
}

// NONMATCHING: check byte-store scheduling and the spilled v2c slot.
int FUN_457600(int id, unsigned char *buf, Net_456e40 *n)
{
    int slot = FindPeer_457600(id);
    unsigned char *p = buf;
    p[0] = (unsigned char)g_7f1938_clock.ticks;
    p[1] = (unsigned char)(g_7f1938_clock.ticks >> 8);
    const unsigned short high = g_7f1938_clock.words[1];
    p[2] = (unsigned char)high;
    p[3] = (unsigned char)(high >> 8);
    p += 4;
    unsigned char flags = 0;
    p += FUN_456e40(n, p);
    const unsigned int now = g_7f1938_clock.ticks;
    *p++ = (unsigned char)(now - g_7de420[slot].seq);
    const int me = g_7dd138;
    int v = (int)(g_7de420[me].progress * 256.0f);
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p += 3;
    *p++ = g_7de420[me].b5c;
    // The peer's acknowledgement gates each event independently.
    const unsigned int finish = g_7de420[me].t28;
    if (g_7de420[slot].ack - 2 <= finish)
    {
        const unsigned int time = g_7de420[me].v2c;
        if (now - finish < 0x100)
        {
            p[0] = (unsigned char)(now - finish);
            p[1] = (unsigned char)time;
            p[2] = (unsigned char)(time >> 8);
            p[3] = (unsigned char)(time >> 16);
            p[4] = (unsigned char)(time >> 24);
            flags = 1;
            p += 5;
        }
    }
    const unsigned int rankTick = g_7de420[me].t48;
    if (g_7de420[slot].ack - 2 <= rankTick)
    {
        const unsigned char rank = g_7de420[me].b40;
        const int value = g_7de420[me].v44;
        if (now - rankTick < 0x100)
        {
            p[0] = (unsigned char)(now - rankTick);
            p[1] = rank;
            p[2] = (unsigned char)value;
            flags |= 2;
            p += 3;
        }
    }
    *p = flags;
    return p - buf + 1;
}

KEEP_FUNCTION(FUN_457600)
