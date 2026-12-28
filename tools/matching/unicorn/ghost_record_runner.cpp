// Native harness for the reconstructed ghost-record functions (4664B0 / 4665E0 /
// 466DD0 / 467A50). It compiles tools/matching/data/src/game/ghost_record.cpp with
// MSVC 14.44 and drives it with stubbed platform calls; compare_ghost_record.py
// runs the same scenarios against the original PC bytes in Unicorn.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

struct Ghost_4662f0
{
    char pad0[0xf8];
    unsigned count;
    char padfc[0x21];
    unsigned char f11d;
    char pad11e[2];
    unsigned char data[1];
};

struct GhostSave_4675f0
{
    int magic;
    unsigned time;
    int times[15][4];
    unsigned count;
    int crc;
    int size;
    char name[0x19];
    unsigned char car;
    char pad11e[0x9cac - 0x11e];
};

char test_name_buf[64];
GhostSave_4675f0 *g_7f9228_s;
char *g_7f9224_g;
int g_7f8ef4;
int g_7f92b8;
int g_7f92c4;

// scenario controls
int s_4505d0 = 601;
int s_450320 = 7;
int s_465ec0 = 1;
short s_48b320 = 3;
int s_4962a0 = 0;
int s_451180 = 1234;

int n_4505d0, n_450320, n_451180, n_450610, n_449a60, n_449a80;
int n_465ec0, n_48b320, n_4675f0, n_4962a0;
int last_4675f0_id;
char last_4675f0_name[64];
int last_449a60_dst, last_449a60_src, last_449a60_n;
int last_449a80_n;
int last_crc_before;

int FUN_4505d0() { n_4505d0++; return s_4505d0; }
int FUN_450320() { n_450320++; return s_450320; }
int FUN_451180(int) { n_451180++; return s_451180; }
int FUN_450610(int a, int b) { n_450610++; return a * 100 + b; }
int FUN_465ec0() { n_465ec0++; return s_465ec0; }
short FUN_48b320() { n_48b320++; return s_48b320; }
int FUN_4962a0() { n_4962a0++; return s_4962a0; }
void FUN_4675f0(short id, const char *name)
{
    n_4675f0++;
    last_4675f0_id = id;
    strncpy(last_4675f0_name, name, 63);
    last_4675f0_name[63] = 0;
}
void FUN_449a60(void *dst, const void *src, unsigned int n)
{
    n_449a60++;
    last_449a60_dst = (int)(size_t)dst;
    last_449a60_src = (int)(size_t)src;
    last_449a60_n = (int)n;
    memmove(dst, src, n);
}
unsigned short FUN_449a80(const unsigned char *p, int n)
{
    n_449a80++;
    last_449a80_n = n;
    last_crc_before = *(const int *)(p + 0xfc);
    unsigned sum = 0;
    for (int i = 0; i < n; i++)
        sum += p[i];
    return (unsigned short)sum;
}

static GhostSave_4675f0 *replacement;

int FUN_4662f0(const Ghost_4662f0 *g)
{
    if (replacement)
        g_7f9228_s = replacement;
    const unsigned char *p = g->data;
    int size = 0x120;
    for (unsigned i = 0; i < g->count; i++)
    {
        if (*p & 1)
        {
            if (i)
            {
                size += 0x10;
                p += 0x10;
            }
            else
            {
                size += 0x1c;
                p += 0x1c;
            }
        }
        else if (i)
        {
            size += 8;
            p += 8;
        }
        else
        {
            size += 0x14;
            p += 0x14;
        }
    }
    return size;
}

void FUN_4664b0(short colour);
void FUN_4665e0(short colour);
char FUN_466dd0();
char FUN_467a50();

static unsigned char ghost_buf[0x9cac];
static unsigned char src_buf[0x20000];

static void reset()
{
    memset(ghost_buf, 0, sizeof ghost_buf);
    memset(src_buf, 0, sizeof src_buf);
    g_7f9228_s = (GhostSave_4675f0 *)ghost_buf;
    g_7f9224_g = (char *)src_buf;
    g_7f8ef4 = 0;
    g_7f92b8 = 0;
    g_7f92c4 = 0x1234;
    s_4505d0 = 601;
    s_450320 = 7;
    s_465ec0 = 1;
    s_48b320 = 3;
    s_4962a0 = 0;
    s_451180 = 1234;
    n_4505d0 = n_450320 = n_451180 = n_450610 = n_449a60 = n_449a80 = 0;
    n_465ec0 = n_48b320 = n_4675f0 = n_4962a0 = 0;
    last_4675f0_id = -1;
    last_4675f0_name[0] = 0;
    last_449a60_dst = last_449a60_src = last_449a60_n = last_449a80_n = last_crc_before = -1;
}

static void dump_ghost(const char *tag)
{
    GhostSave_4675f0 *g = (GhostSave_4675f0 *)ghost_buf;
    printf("%s magic=%08x time=%d count=%u crc=%04x size=%d car=%u name=%s times=%d,%d,%d\n",
           tag, g->magic, (int)g->time, g->count, g->crc & 0xffff, g->size, g->car,
           g->name, g->times[0][0], g->times[14][3], g->times[7][2]);
    printf("%s calls 4505d0=%d 450320=%d 451180=%d 450610=%d 449a60=%d 449a80=%d 465ec0=%d 48b320=%d 4675f0=%d 4962a0=%d\n",
           tag, n_4505d0, n_450320, n_451180, n_450610, n_449a60, n_449a80,
           n_465ec0, n_48b320, n_4675f0, n_4962a0);
}

int main()
{
    // 1) 4664B0 early return: no samples
    reset();
    g_7f9228_s->magic = 0x11111111;
    FUN_4664b0(5);
    dump_ghost("4664b0-nosamples");

    // 2) 4664B0 early return: timer <= 600
    reset();
    g_7f9228_s->count = 3;
    s_4505d0 = 600;
    FUN_4664b0(5);
    dump_ghost("4664b0-timer600");

    // 3) 4664B0 full path, colour >= 0
    reset();
    g_7f9228_s->count = 2;
    g_7f8ef4 = 9;
    strcpy(test_name_buf, "ACE");
    FUN_4664b0(0x2a);
    dump_ghost("4664b0-full");
    printf("4664b0-full 449a60=%d,%d,%d 449a80=%d crcBefore=%04x\n",
           last_449a60_dst != (int)(size_t)ghost_buf, last_449a60_src == (int)(size_t)ghost_buf,
           last_449a60_n, last_449a80_n, last_crc_before & 0xffff);

    // 4) 4664B0 negative colour -> 450320
    reset();
    g_7f9228_s->count = 1;
    s_450320 = 99;
    FUN_4664b0((short)-1);
    dump_ghost("4664b0-negcolour");

    // 5) 4665E0 with positive and negative colour
    reset();
    strcpy(test_name_buf, "BOB");
    FUN_4665e0(0x11);
    dump_ghost("4665e0-pos");
    reset();
    s_450320 = 0x77;
    FUN_4665e0((short)-2);
    dump_ghost("4665e0-neg");

    // Stress the lifetime of the record pointer across the size call.
    for (int full = 0; full <= 1; ++full)
    {
        reset();
        GhostSave_4675f0 *record = g_7f9228_s;
        record->count = g_7f8ef4 = 1;
        replacement = (GhostSave_4675f0 *)src_buf;
        if (full)
            FUN_4664b0(1);
        else
            FUN_4665e0(1);
        printf("rebind full=%d size=%d copyOriginal=%d crcMoved=%d\n", full,
               record->size, last_449a60_src == (int)(size_t)record,
               !record->crc && replacement->crc != 0);
        replacement = 0;
    }

    // 6) 466DD0 paths
    reset();
    printf("466dd0-nopending ret=%d\n", (int)(unsigned char)FUN_466dd0());
    dump_ghost("466dd0-nopending");

    reset();
    g_7f92b8 = 1;
    printf("466dd0-nosrc ret=%d\n", (int)(unsigned char)FUN_466dd0());
    dump_ghost("466dd0-nosrc");

    reset();
    g_7f92b8 = 1;
    *(int *)(src_buf + 0x13958) = 0x12345678;
    printf("466dd0-badtag ret=%d\n", (int)(unsigned char)FUN_466dd0());
    dump_ghost("466dd0-badtag");

    reset();
    g_7f92b8 = 1;
    *(int *)(src_buf + 0x13958) = 0x544f484e;
    s_465ec0 = 0;
    printf("466dd0-deny ret=%d\n", (int)(unsigned char)FUN_466dd0());
    dump_ghost("466dd0-deny");

    reset();
    g_7f92b8 = 1;
    *(int *)(src_buf + 0x13958) = 0x544f484e;
    s_465ec0 = 1;
    s_48b320 = 0x21;
    src_buf[0x13958 + 0x104] = 0;
    FUN_466dd0();
    dump_ghost("466dd0-copy");
    printf("466dd0-copy srcword=%08x 7f92c4=%d\n",
           *(unsigned *)(src_buf + 0x13958), g_7f92c4);

    // 7) 467A50 paths
    reset();
    g_7f92b8 = 1;
    int ret = (unsigned char)FUN_467a50();
    printf("467a50-pending ret=%d 7f92c4=%d\n", ret, g_7f92c4);

    reset();
    s_4962a0 = 1;
    ret = (unsigned char)FUN_467a50();
    printf("467a50-4962a0 ret=%d 7f92c4=%d n4962a0=%d\n",
           ret, g_7f92c4, n_4962a0);

    reset();
    s_465ec0 = 0;
    ret = (unsigned char)FUN_467a50();
    printf("467a50-deny ret=%d 7f92c4=%d n465ec0=%d n4675f0=%d\n",
           ret, g_7f92c4, n_465ec0, n_4675f0);

    reset();
    g_7f8ef4 = 4;
    s_48b320 = 0x33;
    strcpy(test_name_buf, "JOE");
    ret = (unsigned char)FUN_467a50();
    printf("467a50-save ret=%d 7f92c4=%d n48b320=%d n4675f0=%d id=%d name=%s\n",
           ret, g_7f92c4, n_48b320, n_4675f0,
           last_4675f0_id, last_4675f0_name);
    dump_ghost("467a50-save");
    return 0;
}
