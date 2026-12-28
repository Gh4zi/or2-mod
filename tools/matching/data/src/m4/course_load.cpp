#include "matching.h"
// Course data streaming: per-slot load state machine and section pointer setup.

struct Load_43dba0;

struct Course_43dba0
{
    int f0;
    int f4;
    int f8;
    unsigned int count;
    int sections[7];
    int f2c;
    int f30;
};

extern int g_780194[];
extern Load_43dba0 *g_780130[];
extern Course_43dba0 *g_780140[];
extern int g_780180[];
extern char *g_7801e8[];
extern char *g_7801f8[];
extern char *g_780100[];
extern char *g_780110[];
extern char *g_780120[];
extern char *g_780170[];
extern unsigned short *g_780228[];
extern char *g_780160[];
extern int *g_780150[];
extern int g_780238;
extern short *g_780218;
extern char g_780190;
extern int g_780208;
extern int g_78020c;
extern int g_780210;
extern int g_780214;

int FUN_44f880_s(Load_43dba0 *l);
void FUN_44fc60_s(Load_43dba0 *l, Course_43dba0 **data, int *size, int *res);
Load_43dba0 *FUN_44fd80_s(int file, int kind);
short FUN_43d470(int i);
void *FUN_580253(unsigned int);

// NONMATCHING: the EXE keeps 0, 1 and the state pointer in ebx, edi and ebp
int FUN_43dba0(int file, int slot)
{
    enum { idle, loading, complete };
    int *state = &g_780194[slot];
    const int busy = 1;
    switch (*state)
    {
    case idle:
    {
        if (!file)
        {
            *state = complete;
            return 0;
        }
        if (slot == 0)
        {
            g_780130[0] = FUN_44fd80_s(file, 7);
            int n = (unsigned short)FUN_43d470(1);
            if (n)
            {
                g_780208 = g_78020c + n + 1;
                *state = loading;
                return busy;
            }
        }
        else if (slot != 2 && slot != 3)
        {
            g_780130[slot] = FUN_44fd80_s(file, 2);
            int n = (unsigned short)FUN_43d470(0);
            if (n)
            {
                const int next = g_780208 + n + 1;
                g_78020c = next;
                g_780210 = next;
                g_780214 = next;
                *state = loading;
                return busy;
            }
        }
        else
            g_780130[slot] = FUN_44fd80_s(file, 8);
        *state = loading;
        return busy;
    }
    case loading:
    {
        if (!FUN_44f880_s(g_780130[slot]))
            return busy;
        // The section offsets are relative to the completed course image.
        Course_43dba0 **destination = &g_780140[slot];
        FUN_44fc60_s(g_780130[slot], destination, &file, &g_780180[slot]);
        Course_43dba0 *image = *destination;
        char *base = (char *)image;
        g_7801e8[slot] = base + image->sections[0];
        g_7801f8[slot] = base + image->sections[1];
        g_780100[slot] = base + image->sections[2];
        g_780110[slot] = base + image->sections[3];
        g_780120[slot] = base + image->sections[4];
        g_780170[slot] = base + image->sections[5];
        g_780228[slot] = (unsigned short *)(base + image->sections[6]);
        g_780160[slot] = base + image->f30;
        if (image->f2c == -1)
            g_780150[slot] = 0;
        else if (slot == 2 || slot == 3)
            g_780150[slot] = g_780150[1];
        else
        {
            int *t = (int *)((char *)image + image->f2c);
            g_780150[slot] = t;
            // The count precedes the relative offsets in the PC image.
            int *entry = t + 1;
            for (int i = 0; i < *t; ++i, ++entry)
                *entry += (int)t;
        }
        g_780130[slot] = 0;
        *state = complete;
        if (slot == 0)
        {
            g_780238 = (unsigned short)FUN_43d470(0) + 1;
            g_780218 = (short *)FUN_580253(g_780238 * 4);
            g_780218[0] = 0;
            char open = 1;
            g_780190 = open;
            int k = 0;
            unsigned int i;
            for (i = 0; i < g_780140[0]->count; i++)
            {
                if (open && g_780228[0][i] != k)
                {
                    g_780218[k * 2 + 1] = (short)(i - 1);
                    open = 0;
                }
                if (g_780228[0][i] < k)
                    g_780190 = 0;
                if (g_780228[0][i] > k)
                {
                    k++;
                    g_780218[k * 2] = (short)i;
                    open = 1;
                }
            }
            g_780218[k * 2 + 1] = (short)(i - 1);
        }
        break;
    }
    }
    return 0;
}
KEEP_FUNCTION(FUN_43dba0)
