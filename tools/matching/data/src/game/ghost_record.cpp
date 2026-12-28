// Ghost record maintenance (PC 0x4664B0, 0x4665E0, 0x466DD0, 0x467A50).
// The record lives at 0x7F9228; 0x830C10 holds the local player name.
#include "matching.h"
#include <string.h>
#include <stdlib.h>

// Absolute address of the local player name block in the PC image.
#ifndef GHOST_NAME_ADDR
#define GHOST_NAME_ADDR 0x830c10
#endif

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

extern GhostSave_4675f0 *g_7f9228_s;
extern char *g_7f9224_g;
extern int g_7f8ef4;
extern int g_7f92b8;
extern int g_7f92c4;
int FUN_4505d0();
int FUN_450320();
int FUN_450610(int a, int b);
int FUN_451180(int i);
void FUN_449a60(void *dst, const void *src, unsigned int n);
unsigned short FUN_449a80(const unsigned char *p, int n);
int FUN_465ec0();
short FUN_48b320();
int FUN_4962a0();
int FUN_4662f0(const Ghost_4662f0 *g);
void FUN_4675f0(short id, const char *name);

// 0x4664B0: fill the ghost record 7F9228 with the name at 830C10, tag "NHOT", the car
// colour, the lap table (450610), the sample count (7F8EF4) and its checksum in +FC.
// The colour arrives in AX (short, < 0 asks 450320).
void FUN_4664b0(short colour)
{
    if (!g_7f9228_s->count || FUN_4505d0() <= 600)
        return;
    strcpy(g_7f9228_s->name, (const char *)GHOST_NAME_ADDR);
    g_7f9228_s->magic = 0x544f484e;
    if (colour < 0)
        g_7f9228_s->car = (unsigned char)FUN_450320();
    else
        g_7f9228_s->car = (unsigned char)colour;
    g_7f9228_s->time = FUN_451180(1);
    for (int r = 0; r < 15; r++)
        for (int c = 0; c < 4; c++)
            g_7f9228_s->times[r][c] = FUN_450610(r, c);
    g_7f9228_s->count = g_7f8ef4;
    unsigned char *buf = (unsigned char *)malloc(0x9e00);
    // EBX holds the measured record through the copy. The CRC store reloads the global.
    GhostSave_4675f0 *record = g_7f9228_s;
    int size = FUN_4662f0((Ghost_4662f0 *)record);
    record->size = size;
    memset(buf, 0, 0x9e00);
    FUN_449a60(buf, record, sizeof(*record));
    ((GhostSave_4675f0 *)buf)->crc = 0xffff;
    int crc = FUN_449a80(buf, size);
    ((GhostSave_4675f0 *)buf)->crc = crc;
    g_7f9228_s->crc = crc;
    free(buf);
}

// 0x4665E0: same record update without the sample-count gate, the lap table and the time.
void FUN_4665e0(short colour)
{
    strcpy(g_7f9228_s->name, (const char *)GHOST_NAME_ADDR);
    g_7f9228_s->magic = 0x544f484e;
    if (colour < 0)
        g_7f9228_s->car = (unsigned char)FUN_450320();
    else
        g_7f9228_s->car = (unsigned char)colour;
    unsigned char *buf = (unsigned char *)malloc(0x9e00);
    // EBX holds the measured record through the copy. The CRC store reloads the global.
    GhostSave_4675f0 *record = g_7f9228_s;
    int size = FUN_4662f0((Ghost_4662f0 *)record);
    record->size = size;
    memset(buf, 0, 0x9e00);
    FUN_449a60(buf, record, sizeof(*record));
    ((GhostSave_4675f0 *)buf)->crc = 0xffff;
    int crc = FUN_449a80(buf, size);
    ((GhostSave_4675f0 *)buf)->crc = crc;
    g_7f9228_s->crc = crc;
    free(buf);
}

// 0x466DD0: the downloaded ghost (7F92B8). When its block 7F9224 carries the "NHOT" tag
// at +13958 and 465EC0 agrees, it is copied to 7F9228 (0x272B dwords), 48B320 supplies
// the colour for 4665E0 and 7F92C4 is cleared. Returns AL = 1 unless the tag is absent.
char FUN_466dd0()
{
    if (!g_7f92b8)
        return 1;
    if (!g_7f9224_g || *(int *)(g_7f9224_g + 0x13958) != 0x544f484e)
        return 0;
    if (FUN_465ec0())
    {
        memcpy(g_7f9228_s, g_7f9224_g + 0x13958, 0x272b * 4);
        FUN_4665e0(FUN_48b320());
        g_7f92c4 = 0;
    }
    return 1;
}

// 0x467A50: unless a ghost is pending (7F92B8) or 4962A0 answers, once 465EC0 agrees the
// record 830C10 is saved: 48B320 -> 4675F0(id, 830C10), 48B320 -> 4664B0, 7F92C4 = 0.
char FUN_467a50()
{
    if (!g_7f92b8)
    {
        if ((char)FUN_4962a0())
            g_7f92c4 = 0;
        else if (FUN_465ec0())
        {
            FUN_4675f0(FUN_48b320(), (const char *)GHOST_NAME_ADDR);
            FUN_4664b0(FUN_48b320());
            g_7f92c4 = 0;
        }
    }
    return 1;
}
