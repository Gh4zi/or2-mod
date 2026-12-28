// Native harness for the reconstructed PC PMT loader functions (42E490 / 42E4F0 /
// 42E850 / 42E8C0 / 42E9C0 / 42EAC0 / 42FE20 / 430090 / 430120).
// It compiles tools/matching/data/src/game/pmt_loader.cpp with MSVC and drives it
// with fake device/buffer/texture objects and stubbed platform calls; the line
// output matches compare_pmt_loader.py, which runs the original PC bytes in
// Unicorn over the same scenarios.
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#include <string>
#include <vector>
#include "d3d9_min.h"
#include "pmt_header.h"

typedef unsigned int u32;
typedef unsigned char u8;

// ---- globals defined for pmt_loader.cpp
IDirect3DDevice9 *g_89bd60_device;
u32 g_95b230, g_95b234, g_95b22c;
u8 *g_957be0;
PmtFileHeader g_95a540;
u8 *g_95a548;
u32 g_95b254;
u8 *g_95b258;
u32 g_772464, g_772468;
u32 g_95b25c;
void *g_955a5c;
u32 g_8a89f4;
static u32 sentinel_on_release;
static bool advance_on_create;
static bool move_slots_on_release;
static bool move_slots_on_unlock;
static void put32(u8 *b, u32 off, u32 v);
struct PmtStreamSlot
{
    u32 status0;
    u8 *header;
    u8 *table;
    u8 *records;
    u8 *data;
    int state;
    u8 *block;
    u32 pad1c[3];
    int kind;
};
PmtStreamSlot g_956d88[75];
extern const char g_6255d5[] = "";
extern const char g_6268e0[] = "cx";
extern const char g_6270ec[] = "%s\n";

struct PmtBank
{
    u8 *system;
    u8 *texture_records;
    u8 *video;
    u32 object_count;
    u32 pad10[4];
    u32 *object_table;
    u8 *texture_table;
    u8 **system_ref;
};

void FUN_42e490(PmtBank *bank);
int FUN_42e4f0(PmtBank *bank);
void FUN_42e850(PmtBank *bank);
int FUN_42e8c0(PmtBank *bank);
void FUN_42e9c0(PmtBank *bank, int count);
void FUN_42eac0(PmtBank *bank, int count);
int FUN_42fe20(int index, void *arg2);

static PmtBank bank;
static u8 sys_buf[0x20000];
static u8 vid_buf[0x20000];
static u8 slot_data_buf[0x10000];
static u8 name_buf[256];
static u8 *sys_holder;
static u8 handle_data[64][0x4000];
static u8 mock_file[0x400];
static u32 mock_len, mock_pos;
static u32 heap_cursor;

static std::vector<std::string> g_trace;
static int nobj;
static int fail_vb_at, fail_ib_at, fail_tex_at;
static int vb_calls, ib_calls, tex_calls;
static int s_411a50, s_fail_open;
static int req_counter;

struct FakeObj
{
    void **vtbl;
    int id;
    int kind;
    u8 *data;
    u32 size;
};
static FakeObj objs[64];

static void tr(const char *fmt, ...)
{
    char b[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    g_trace.push_back(b);
}

static void flush_trace(const char *tag)
{
    for (size_t i = 0; i < g_trace.size(); i++)
        printf("%s tr %s\n", tag, g_trace[i].c_str());
    g_trace.clear();
}

static u32 fnv(const void *p, u32 n)
{
    const u8 *b = (const u8 *)p;
    u32 h = 0x811c9dc5u;
    for (u32 i = 0; i < n; i++)
    {
        h ^= b[i];
        h *= 0x01000193u;
    }
    return h;
}

static int handle_id(void *p)
{
    if (!p)
        return 0;
    return ((FakeObj *)p)->id;
}

static const char *handle_str(void *p, char *buf)
{
    if (!p)
        strcpy(buf, "0");
    else
        sprintf(buf, "h%d", ((FakeObj *)p)->id);
    return buf;
}

static void *make_handle(int kind, u32 size)
{
    int i = nobj++;
    FakeObj *o = &objs[i];
    o->id = i + 1;
    o->kind = kind;
    o->size = size;
    o->data = handle_data[i];
    o->vtbl = 0;
    return o;
}

static void *vb_vt[16], *tex_vt[4], *dev_vt[0x70 / 4];
static struct { void **vtbl; } fake_dev;

static HRESULT __stdcall dev_create_vb(void *self, unsigned len, DWORD usage,
    DWORD fvf, int pool, void **pp, void *shared);
static HRESULT __stdcall dev_create_ib(void *self, unsigned len, DWORD usage,
    int format, int pool, void **pp, void *shared);
static DWORD __stdcall fb_release(void *self);
static HRESULT __stdcall fb_lock(void *self, unsigned off, unsigned size, void **ppb, DWORD flags);
static HRESULT __stdcall fb_unlock(void *self);

static void init_device()
{
    memset(vb_vt, 0, sizeof vb_vt);
    memset(tex_vt, 0, sizeof tex_vt);
    memset(dev_vt, 0, sizeof dev_vt);
    vb_vt[2] = (void *)&fb_release;
    vb_vt[11] = (void *)&fb_lock;
    vb_vt[12] = (void *)&fb_unlock;
    tex_vt[2] = (void *)&fb_release;
    dev_vt[0x68 / 4] = (void *)&dev_create_vb;
    dev_vt[0x6c / 4] = (void *)&dev_create_ib;
    fake_dev.vtbl = dev_vt;
    g_89bd60_device = (IDirect3DDevice9 *)&fake_dev;
}

// ---- fake device / buffers
static HRESULT __stdcall dev_create_vb(void *self, unsigned len, DWORD usage,
    DWORD fvf, int pool, void **pp, void *shared)
{
    (void)self;
    vb_calls++;
    bool fail = fail_vb_at && vb_calls == fail_vb_at;
    if (fail)
    {
        if (pp)
            *pp = 0;
    }
    else
    {
        FakeObj *o = (FakeObj *)make_handle(1, len);
        o->vtbl = vb_vt;
        if (pp)
            *pp = o;
    }
    char hb[32];
    handle_str(pp ? *pp : 0, hb);
    tr("CreateVB len=%u usage=%lu fvf=%lu pool=%d shared=%d -> %s",
        len, usage, fvf, pool, shared ? 1 : 0, fail ? "fail" : hb);
    return fail ? (HRESULT)0x8007000E : 0;
}

static HRESULT __stdcall dev_create_ib(void *self, unsigned len, DWORD usage,
    int format, int pool, void **pp, void *shared)
{
    (void)self;
    ib_calls++;
    bool fail = fail_ib_at && ib_calls == fail_ib_at;
    if (fail)
    {
        if (pp)
            *pp = 0;
    }
    else
    {
        FakeObj *o = (FakeObj *)make_handle(2, len);
        o->vtbl = vb_vt;
        if (pp)
            *pp = o;
    }
    char hb[32];
    handle_str(pp ? *pp : 0, hb);
    tr("CreateIB len=%u usage=%lu fmt=%d pool=%d shared=%d -> %s",
        len, usage, format, pool, shared ? 1 : 0, fail ? "fail" : hb);
    return fail ? (HRESULT)0x8007000E : 0;
}

static DWORD __stdcall fb_release(void *self)
{
    FakeObj *o = (FakeObj *)self;
    if (move_slots_on_release)
    {
        const bool vertex = o->kind == 1;
        const u32 dest = vertex ? 0x1000 : 0x1040;
        put32(sys_buf, vertex ? 0x20 : 0x1c, (u32)(size_t)(sys_buf + dest));
        put32(sys_buf, dest, (u32)(size_t)self);
        put32(sys_buf, 0x500, 1);
        put32(sys_buf, 0x424, 1);
    }
    if (sentinel_on_release)
        g_8a89f4 = sentinel_on_release;
    tr("Release h%d kind=%d", o->id, o->kind);
    return 0;
}

static HRESULT __stdcall fb_lock(void *self, unsigned off, unsigned size, void **ppb, DWORD flags)
{
    FakeObj *o = (FakeObj *)self;
    tr("Lock h%d off=%u size=%u flags=%lu", o->id, off, size, flags);
    if (ppb)
        *ppb = o->data;
    return 0;
}

static HRESULT __stdcall fb_unlock(void *self)
{
    FakeObj *o = (FakeObj *)self;
    if (move_slots_on_unlock && o->id == 1)
    {
        memcpy(sys_buf + 0x1000, sys_buf + 0x240, 0x20);
        memcpy(sys_buf + 0x1040, sys_buf + 0x200, 8);
        put32(sys_buf, 0x20, (u32)(size_t)(sys_buf + 0x1000));
        put32(sys_buf, 0x1c, (u32)(size_t)(sys_buf + 0x1040));
        put32(sys_buf, 0x500, 1);
    }
    tr("Unlock h%d size=%u hash=%08x", o->id, o->size, fnv(o->data, o->size));
    return 0;
}

// ---- D3DX stubs
static void *make_texture(u32 size)
{
    FakeObj *o = (FakeObj *)make_handle(3, size);
    o->vtbl = tex_vt;
    return o;
}

extern "C" HRESULT __stdcall D3DXCreateTextureFromFileInMemory(IDirect3DDevice9 *dev,
    const void *data, unsigned int size, void **pp)
{
    (void)dev;
    tex_calls++;
    bool fail = fail_tex_at && tex_calls == fail_tex_at;
    u32 pp0 = (pp && *pp) ? 1u : 0u;
    u32 h = fnv(data, size);
    if (fail)
    {
        if (pp)
            *pp = 0;
    }
    else if (pp)
        *pp = make_texture(size);
    char hb[32];
    handle_str(pp ? *pp : 0, hb);
    if (advance_on_create)
        g_95a548 += 0x14;
    tr("TexMem data=%08x size=%u pp0=%u -> %s", h, size, pp0, fail ? "fail" : hb);
    return fail ? (HRESULT)0x88760B59 : 0;
}

extern "C" HRESULT __stdcall D3DXCreateTextureFromFileInMemoryEx(IDirect3DDevice9 *dev,
    const void *data, unsigned int size, unsigned int width, unsigned int height,
    unsigned int mips, DWORD usage, int format, int pool, DWORD filter, DWORD mip_filter,
    DWORD color_key, void *src_info, void *palette, void **pp)
{
    (void)dev;
    tex_calls++;
    bool fail = fail_tex_at && tex_calls == fail_tex_at;
    u32 h = fnv(data, size);
    if (fail)
    {
        if (pp)
            *pp = 0;
    }
    else if (pp)
        *pp = make_texture(size);
    char hb[32];
    handle_str(pp ? *pp : 0, hb);
    if (advance_on_create)
    {
        ++g_95b22c;
        g_957be0 += 0x14;
    }
    tr("TexEx data=%08x size=%u wh=%u,%u mips=%u usage=%lu fmt=%d pool=%d filter=%lu mipf=%lu key=%lu si=%d pal=%d -> %s",
        h, size, width, height, mips, usage, format, pool, filter, mip_filter,
        color_key, src_info ? 1 : 0, palette ? 1 : 0, fail ? "fail" : hb);
    return fail ? (HRESULT)0x88760B59 : 0;
}

extern "C" HRESULT __stdcall D3DXCreateCubeTextureFromFileInMemoryEx(IDirect3DDevice9 *dev,
    const void *data, unsigned int size, unsigned int size2, unsigned int mips,
    DWORD usage, int format, int pool, DWORD filter, DWORD mip_filter, DWORD color_key,
    void *src_info, void *palette, void **pp)
{
    (void)dev;
    tex_calls++;
    bool fail = fail_tex_at && tex_calls == fail_tex_at;
    u32 h = fnv(data, size);
    if (fail)
    {
        if (pp)
            *pp = 0;
    }
    else if (pp)
        *pp = make_texture(size);
    char hb[32];
    handle_str(pp ? *pp : 0, hb);
    tr("CubeEx data=%08x size=%u sz=%u mips=%u usage=%lu fmt=%d pool=%d filter=%lu mipf=%lu key=%lu si=%d pal=%d -> %s",
        h, size, size2, mips, usage, format, pool, filter, mip_filter, color_key,
        src_info ? 1 : 0, palette ? 1 : 0, fail ? "fail" : hb);
    return fail ? (HRESULT)0x88760B59 : 0;
}

extern "C" __declspec(dllimport) DWORD __stdcall ResumeThread(void *thread);

// ---- stubs for direct callees
static u32 off_sys(const void *p)
{
    if (!p)
        return 0;
    return (u32)(size_t)p - (u32)(size_t)sys_buf;
}

void FUN_40fd70(void *rec, void *material, void *group)
{
    tr("40fd70 rec=%x mat=%x group=%x", off_sys(rec), off_sys(material), off_sys(group));
}

int FUN_440d50(int v)
{
    tr("440d50 %d", v);
    return 0;
}

void FUN_440d90(void *p)
{
    if (!p)
        tr("440d90 null");
    else
        tr("440d90 str=%s", (const char *)p);
}

void FUN_440d70()
{
    tr("440d70");
}

void FUN_440d10(int v)
{
    tr("440d10 %d", v);
}

void FUN_440d30()
{
    tr("440d30");
}

void *FUN_4239c0(void *name, const char *mode)
{
    const char *nm = name ? (const char *)name : "null";
    tr("4239c0 name=%s mode=%s -> %s", nm, mode ? mode : "null", s_fail_open ? "0" : "1111");
    return s_fail_open ? 0 : (void *)0x1111;
}

static const char *classify_dst(void *p)
{
    if (p == (void *)&g_95a540)
        return "hdr";
    PmtStreamSlot *s = &g_956d88[2];
    if (s->block && p == *(void **)s->block)
        return "block";
    if (s->data && p == s->data)
        return "data";
    return "other";
}

u32 FUN_423cf0(void *dst, u32 size, u32 a3, void *handle, void *a5)
{
    u32 ret = 0x2200 + req_counter++;
    tr("423cf0 dst=%s size=%u a3=%u handle=%x a5=%u -> %x",
        classify_dst(dst), size, a3, (u32)(size_t)handle, (u32)(size_t)a5, ret);
    if (mock_pos + size <= mock_len)
    {
        memcpy(dst, mock_file + mock_pos, size);
        mock_pos += size;
    }
    return ret;
}

int FUN_423e30(void *handle, u32 request)
{
    tr("423e30 handle=%x req=%x -> 1", (u32)(size_t)handle, request);
    return 1;
}

void FUN_423bd0(void *handle)
{
    tr("423bd0 handle=%x", (u32)(size_t)handle);
}

void FUN_411940(u32 a, void *out, const char *b, u32 c, const char *d)
{
    tr("411940 size=%u b=%s c=%u d=%s", a, b ? b : "null", c, d ? d : "null");
    *(void **)out = slot_data_buf;
}

int FUN_411a50(void *p)
{
    PmtStreamSlot *s = &g_956d88[2];
    const char *cls = (s->data && p == s->data) ? "data" : "other";
    tr("411a50 ptr=%s -> %d", cls, s_411a50);
    return s_411a50;
}

void FUN_49a650(void *p)
{
    PmtStreamSlot *s = &g_956d88[2];
    const char *cls = (s->block && p == s->block) ? "trailer"
        : (s->header && p == s->header) ? "header" : "other";
    tr("49a650 ptr=%s", cls);
}

const char *__stdcall FUN_536d82(long hr)
{
    tr("536d82 hr=%08lx", (unsigned long)hr);
    return "HRESULT";
}

void FUN_4021b0(const char *format, ...)
{
    va_list ap;
    va_start(ap, format);
    const char *arg = va_arg(ap, const char *);
    va_end(ap);
    char fb[64];
    int j = 0;
    for (const char *p = format; p && *p && j < 60; p++)
    {
        if (*p == '\n')
        {
            fb[j++] = '\\';
            fb[j++] = 'n';
        }
        else
            fb[j++] = *p;
    }
    fb[j] = 0;
    tr("4021b0 fmt=%s arg=%s", format ? fb : "null", arg ? arg : "null");
}

DWORD __stdcall ResumeThread(void *thread)
{
    tr("ResumeThread %x", (u32)(size_t)thread);
    return 0;
}

// ---- scenario helpers
static void put32(u8 *b, u32 off, u32 v)
{
    *(u32 *)(b + off) = v;
}

static void reset_all()
{
    memset(sys_buf, 0, sizeof sys_buf);
    memset(vid_buf, 0, sizeof vid_buf);
    memset(slot_data_buf, 0, sizeof slot_data_buf);
    memset(&bank, 0, sizeof bank);
    memset(g_956d88, 0, sizeof g_956d88);
    memset(handle_data, 0, sizeof handle_data);
    memset(name_buf, 0, sizeof name_buf);
    memset(mock_file, 0, sizeof mock_file);
    nobj = 0;
    vb_calls = ib_calls = tex_calls = 0;
    fail_vb_at = fail_ib_at = fail_tex_at = 0;
    s_411a50 = s_fail_open = 0;
    req_counter = 0;
    mock_len = mock_pos = 0;
    heap_cursor = 0;
    g_trace.clear();
    g_95b230 = g_95b234 = g_95b22c = g_95b25c = 0;
    g_957be0 = 0;
    g_95a540.systemSize = g_95a540.dataSize = 0;
    g_95a548 = 0;
    g_95b254 = 0;
    g_95b258 = 0;
    g_772464 = g_772468 = 0;
    g_955a5c = 0;
    g_8a89f4 = 0;
    sentinel_on_release = 0;
    move_slots_on_release = false;
    move_slots_on_unlock = false;
    advance_on_create = false;
    sys_holder = sys_buf;
    bank.system_ref = &sys_holder;
    bank.video = vid_buf;
}

static void setup_objects(int obj_count)
{
    memset(sys_buf, 0, sizeof sys_buf);
    memset(vid_buf, 0, sizeof vid_buf);
    for (u32 i = 0; i < sizeof vid_buf; i++)
        vid_buf[i] = (u8)(i * 7 + 3);
    put32(sys_buf, 4, obj_count);
    u8 *o = sys_buf + 0x18;
    put32(o, 0x04, 0x200);
    put32(o, 0x08, 0x240);
    put32(o, 0x0c, 0x300);
    put32(o, 0x10, 0x110);
    put32(o, 0x14, 0x120);
    put32(o, 0x18, 0x400);
    put32(o, 0x1c, 0x130);
    put32(o, 0x20, 0x140);
    put32(o, 0x24, 0x150);
    put32(o, 0x28, 0x160);
    put32(o, 0x2c, 0x170);
    put32(o, 0x30, 0x500);
    put32(o, 0x34, 0x700);
    put32(o, 0x38, 0x100);
    put32(sys_buf, 0x400 + 0x24, 2);
    put32(sys_buf, 0x400 + 0x2c, 2);
    put32(sys_buf, 0x500 + 0, 2);
    put32(sys_buf, 0x500 + 0x18, 0x10);
    put32(sys_buf, 0x500 + 0x1c, 0x20);
    put32(sys_buf, 0x52c + 0, 1);
    put32(sys_buf, 0x52c + 0x18, 0x08);
    put32(sys_buf, 0x52c + 0x1c, 0x10);
    put32(sys_buf, 0x240 + 0 * 4, 0x600);
    put32(sys_buf, 0x240 + 1 * 4, 0x620);
    put32(sys_buf, 0x240 + 4 * 4, 0x640);
    put32(sys_buf, 0x600 + 4, 0x40);
    put32(sys_buf, 0x620 + 4, 0x60);
    put32(sys_buf, 0x640 + 4, 0x80);
    put32(sys_buf, 0x200 + 0 * 4, 0x660);
    put32(sys_buf, 0x200 + 1 * 4, 0x680);
    put32(sys_buf, 0x660 + 4, 0x100);
    put32(sys_buf, 0x680 + 4, 0x120);
    if (obj_count > 1)
    {
        u8 *o1 = sys_buf + 0x18 + 0x3c;
        put32(o1, 0x04, 0x2c0);
        put32(o1, 0x08, 0x280);
        put32(o1, 0x0c, 0x380);
        put32(o1, 0x10, 0x180);
        put32(o1, 0x14, 0x190);
        put32(o1, 0x18, 0x430);
        put32(o1, 0x30, 0x580);
        put32(o1, 0x34, 0x800);
        put32(o1, 0x38, 0x1a0);
        put32(sys_buf, 0x430 + 0x24, 1);
        put32(sys_buf, 0x430 + 0x2c, 1);
        put32(sys_buf, 0x580 + 0, 1);
        put32(sys_buf, 0x580 + 0x18, 0x08);
        put32(sys_buf, 0x580 + 0x1c, 0x10);
        put32(sys_buf, 0x280 + 0, 0x6a0);
        put32(sys_buf, 0x6a0 + 4, 0x90);
        put32(sys_buf, 0x2c0 + 0, 0x6c0);
        put32(sys_buf, 0x6c0 + 4, 0x140);
    }
}

static int slot_handle(u8 *obj, u32 field_off, u32 table_index)
{
    u32 table = *(u32 *)(obj + field_off);
    u32 entry = *(u32 *)((size_t)table + table_index * 4);
    return handle_id((void *)(size_t)entry);
}

static void dump_obj_slots(const char *tag, int count)
{
    u8 *o0 = sys_buf + 0x18;
    u8 *o1 = sys_buf + 0x18 + 0x3c;
    if (count > 1)
        printf("%s slots o0v=%d,%d,%d o0i=%d,%d o1v=%d o1i=%d\n", tag,
            slot_handle(o0, 8, 0), slot_handle(o0, 8, 1), slot_handle(o0, 8, 4),
            slot_handle(o0, 4, 0), slot_handle(o0, 4, 1),
            slot_handle(o1, 8, 0), slot_handle(o1, 4, 0));
    else
        printf("%s slots o0v=%d,%d,%d o0i=%d,%d\n", tag,
            slot_handle(o0, 8, 0), slot_handle(o0, 8, 1), slot_handle(o0, 8, 4),
            slot_handle(o0, 4, 0), slot_handle(o0, 4, 1));
}

static void dump_reloc(const char *tag, int objidx, u32 objoff)
{
    printf("%s reloc o%d=", tag, objidx);
    for (int i = 0; i < 14; i++)
    {
        u32 v = *(u32 *)(sys_buf + objoff + 4 + i * 4);
        printf("%s%x", i ? "," : "", v ? (v - (u32)(size_t)sys_buf) : 0);
    }
    printf("\n");
}

static void scenario_obj_basic()
{
    reset_all();
    setup_objects(2);
    g_95b230 = 0xdead;
    g_95b234 = 0xbeef;
    FUN_42e490(&bank);
    printf("obj-basic 42e490 b230=%u b234=%u count=%u tbl=%x hdr=%x sys=%d tr=%d\n",
        g_95b230, g_95b234, bank.object_count, off_sys(bank.object_table),
        off_sys((void *)(size_t)*(u32 *)(sys_buf + 0x14)),
        bank.system == sys_buf ? 1 : 0, bank.texture_table == 0 ? 1 : 0);
    for (int i = 0; i < 5; i++)
    {
        int r = FUN_42e4f0(&bank);
        printf("obj-basic 42e4f0[%d] ret=%d b230=%u b234=%u\n", i + 1, r, g_95b230, g_95b234);
        flush_trace("obj-basic");
        if (r)
            break;
    }
    dump_obj_slots("obj-basic", 2);
    dump_reloc("obj-basic", 0, 0x18);
    dump_reloc("obj-basic", 1, 0x18 + 0x3c);
    FUN_42e9c0(&bank, 2);
    flush_trace("obj-basic");
    dump_obj_slots("obj-basic after-release", 2);
    printf("obj-basic after-release tbl=%d\n", bank.object_table == 0 ? 1 : 0);
    g_95b230 = 2;
    g_95b234 = 0x500;
    int r = FUN_42e4f0(&bank);
    printf("obj-basic early ret=%d b230=%u b234=%u\n", r, g_95b230, g_95b234);
}

static void scenario_obj_unlock()
{
    reset_all();
    setup_objects(1);
    FUN_42e490(&bank);
    move_slots_on_unlock = true;
    FUN_42e4f0(&bank);
    flush_trace("obj-unlock");
    printf("obj-unlock old=%d new=%d\n", *(u32 *)(sys_buf + 0x240) == 0x600,
        *(u32 *)(sys_buf + 0x1000) != 0x600);
}

static void scenario_obj_move()
{
    reset_all();
    setup_objects(1);
    FUN_42e490(&bank);
    FUN_42e4f0(&bank);
    flush_trace("obj-move");
    move_slots_on_release = true;
    FUN_42e9c0(&bank, 1);
    flush_trace("obj-move");
    printf("obj-move old=%d,%d new=%d,%d\n",
        *(u32 *)(sys_buf + 0x240) != 0, *(u32 *)(sys_buf + 0x200) != 0,
        *(u32 *)(sys_buf + 0x1000) != 0, *(u32 *)(sys_buf + 0x1040) != 0);
}

static void scenario_obj_fail()
{
    reset_all();
    fail_vb_at = 2;
    fail_ib_at = 2;
    setup_objects(2);
    FUN_42e490(&bank);
    for (int i = 0; i < 5; i++)
    {
        int r = FUN_42e4f0(&bank);
        printf("obj-fail 42e4f0[%d] ret=%d b230=%u b234=%u\n", i + 1, r, g_95b230, g_95b234);
        flush_trace("obj-fail");
        if (r)
            break;
    }
    dump_obj_slots("obj-fail", 2);
    FUN_42e9c0(&bank, 1);
    flush_trace("obj-fail");
    dump_obj_slots("obj-fail after-release1", 2);
    printf("obj-fail after-release1 tbl=%d\n", bank.object_table == 0 ? 1 : 0);
}

static void setup_textures(int count, int cube0)
{
    memset(sys_buf, 0, sizeof sys_buf);
    memset(vid_buf, 0, sizeof vid_buf);
    for (u32 i = 0; i < sizeof vid_buf; i++)
        vid_buf[i] = (u8)(i * 11 + 5);
    put32(sys_buf, 8, count);
    g_95b234 = 0x900;
    g_95b22c = 0xcccc;
    g_957be0 = 0;
    bank.system = sys_buf;
    bank.video = vid_buf;
    bank.texture_table = 0;
    bank.texture_records = 0;
    u32 rec = 0x900 + count * 4 + 4 + 0xc;
    put32(sys_buf, rec + 0 * 0x14 + 4, 0x100);
    put32(sys_buf, rec + 0 * 0x14 + 0x10, 0x40);
    *(u32 *)(vid_buf + 0x100 + 0x70) = cube0 ? 1 : 0;
    *(u32 *)(vid_buf + 0x200 + 0x70) = 0;
    *(u32 *)(vid_buf + 0x300 + 0x70) = 0;
    if (count > 1)
    {
        put32(sys_buf, rec + 1 * 0x14 + 4, 0x200);
        put32(sys_buf, rec + 1 * 0x14 + 0x10, 0x30);
    }
    if (count > 2)
    {
        put32(sys_buf, rec + 2 * 0x14 + 4, 0x300);
        put32(sys_buf, rec + 2 * 0x14 + 0x10, 0x20);
    }
}

static void dump_tex_entries(const char *tag, u32 *entries, int count)
{
    printf("%s entries=", tag);
    for (int i = 0; i < count; i++)
        printf("%s%d", i ? "," : "", handle_id((void *)(size_t)entries[i]));
    printf("\n");
}

static void scenario_tex_cursor()
{
    reset_all();
    setup_textures(3, 0);
    // The count belongs to bank.system, even if system_ref points elsewhere.
    bank.system = sys_buf + 0x1000;
    put32(bank.system, 8, 2);
    FUN_42e850(&bank);
    printf("tex-cursor start=%x\n", off_sys(g_957be0));

    bank.system = sys_buf;
    g_95b234 = 0x900;
    FUN_42e850(&bank);
    advance_on_create = true;
    int result = FUN_42e8c0(&bank);
    flush_trace("tex-cursor");
    printf("tex-cursor ret=%d index=%u record=%x\n", result, g_95b22c, off_sys(g_957be0));
    u32 *entries = (u32 *)(size_t)*(u32 *)bank.texture_table;
    dump_tex_entries("tex-cursor", entries, 3);
}

static void scenario_tex_basic()
{
    reset_all();
    setup_textures(3, 1);
    FUN_42e850(&bank);
    printf("tex-basic 42e850 tbl=%x first=%x b234=%u rec=%x r957=%x b22c=%u\n",
        off_sys(bank.texture_table),
        off_sys((void *)(size_t)*(u32 *)(size_t)bank.texture_table),
        g_95b234, off_sys(bank.texture_records), off_sys(g_957be0), g_95b22c);
    for (int i = 0; i < 5; i++)
    {
        int r = FUN_42e8c0(&bank);
        printf("tex-basic 42e8c0[%d] ret=%d b22c=%u r957=%x\n", i + 1, r, g_95b22c, off_sys(g_957be0));
        flush_trace("tex-basic");
        if (r)
            break;
    }
    u32 *entries = (u32 *)(size_t)*(u32 *)(size_t)bank.texture_table;
    dump_tex_entries("tex-basic", entries, 3);
    FUN_42eac0(&bank, 3);
    flush_trace("tex-basic");
    dump_tex_entries("tex-basic after-release", entries, 3);
    printf("tex-basic after-release tbl=%d\n", bank.texture_table == 0 ? 1 : 0);
}

static void scenario_tex_fail()
{
    reset_all();
    fail_tex_at = 1;
    setup_textures(1, 0);
    FUN_42e850(&bank);
    for (int i = 0; i < 3; i++)
    {
        int r = FUN_42e8c0(&bank);
        printf("tex-fail 42e8c0[%d] ret=%d b22c=%u r957=%x\n", i + 1, r, g_95b22c, off_sys(g_957be0));
        flush_trace("tex-fail");
        if (r)
            break;
    }
    u32 *entries = (u32 *)(size_t)*(u32 *)(size_t)bank.texture_table;
    dump_tex_entries("tex-fail", entries, 1);
}

static void scenario_tex_sentinel(const char *tag, bool change)
{
    reset_all();
    setup_textures(3, 1);
    FUN_42e850(&bank);
    for (int i = 0; i < 5; i++)
    {
        int r = FUN_42e8c0(&bank);
        flush_trace(tag);
        if (r)
            break;
    }
    u32 *entries = (u32 *)(size_t)*(u32 *)(size_t)bank.texture_table;
    g_8a89f4 = 0x7777;
    entries[1] = change ? 0 : g_8a89f4;
    if (change)
        sentinel_on_release = entries[2];
    FUN_42eac0(&bank, 3);
    flush_trace(tag);
    printf("%s e0=%d e1=%d e2=%d\n", tag, handle_id((void *)(size_t)entries[0]),
        entries[1] == 0x7777 ? -1 : handle_id((void *)(size_t)entries[1]),
        handle_id((void *)(size_t)entries[2]));
}

static void build_mock_file()
{
    memset(mock_file, 0, sizeof mock_file);
    u32 S = 0x100, T = 0x40;
    put32(mock_file, 0, S);
    put32(mock_file, 4, T);
    u8 *blk = mock_file + 8;
    put32(blk, 0x04, 0x20);
    put32(blk, 0x08, 2);
    put32(blk, 0x10, 1);
    put32(blk, 0x14, 0x80);
    put32(blk, 0x1c, 0x90);
    put32(blk, 0x84, 0x50);
    u8 *rec = blk + 0x2c;
    put32(rec, 0x04, 0x10);
    rec[0x0d] = 0x0c;
    put32(rec, 0x10, 0x20);
    u8 *rec1 = rec + 0x14;
    put32(rec1, 0x04, 0x20);
    rec1[0x0d] = 0;
    put32(rec1, 0x10, 0x10);
    u8 *dat = mock_file + 8 + S;
    for (u32 i = 0; i < T; i++)
        dat[i] = (u8)(i * 13 + 7);
    mock_len = 8 + S + T;
    mock_pos = 0;
}

static void setup_stream()
{
    memset(sys_buf, 0, sizeof sys_buf);
    memset(slot_data_buf, 0, sizeof slot_data_buf);
    memset(g_956d88, 0, sizeof g_956d88);
    g_956d88[2].kind = 5;
    g_95b254 = 1;
    g_95b258 = 0;
    g_772464 = g_772468 = 0;
    g_95b25c = 0;
    g_95a548 = 0;
    g_95a540.systemSize = g_95a540.dataSize = 0;
    g_955a5c = (void *)0x1234;
    strcpy((char *)name_buf, "bank2");
    build_mock_file();
}

static void stream_dump(const char *tag, int call, int ret)
{
    PmtStreamSlot *s = &g_956d88[2];
    u8 *block = s->block ? *(u8 **)s->block : 0;
    printf("%s call%d ret=%d state=%u b258=%x r464=%x r468=%x status=%u sstate=%d blk=%d hdr=%d data=%d tbl=%d",
        tag, call, ret, g_95b254, (u32)(size_t)g_95b258, g_772464, g_772468,
        s->status0, s->state, s->block ? 1 : 0, s->header ? 1 : 0,
        s->data ? 1 : 0, s->table ? 1 : 0);
    if (block && s->header)
        printf(" rel hdr=%x rec=%x tbl=%x cur=%x",
            (u32)((u8 *)s->header - block), (u32)((u8 *)s->records - block),
            (u32)((u8 *)s->table - block), (u32)((u8 *)g_95a548 - block));
    printf("\n");
}

static void stream_block_dump(const char *tag, int call)
{
    PmtStreamSlot *s = &g_956d88[2];
    u8 *block = s->block ? *(u8 **)s->block : 0;
    if (!block || !s->table)
        return;
    u32 b14 = *(u32 *)(block + 0x14);
    u32 b1c = *(u32 *)(block + 0x1c);
    u32 ent = *(u32 *)(block + 0x84);
    u32 s0 = *(u32 *)s->table;
    u32 s1 = *(u32 *)(s->table + 4);
    printf("%s call%d blk b4=%x b8=%u b10=%u b14=%x b1c=%x ent=%x slots=%d,%d\n",
        tag, call, *(u32 *)(block + 4), *(u32 *)(block + 8), *(u32 *)(block + 0x10),
        b14 - (u32)(size_t)block, b1c - (u32)(size_t)block, ent - (u32)(size_t)block,
        handle_id((void *)(size_t)s0), handle_id((void *)(size_t)s1));
}

static void run_stream(const char *tag, int failtex, int s411a50, bool advance = false)
{
    reset_all();
    setup_stream();
    advance_on_create = advance;
    fail_tex_at = failtex;
    s_411a50 = s411a50;
    for (int c = 1; c <= 6; c++)
    {
        int r = FUN_42fe20(2, (void *)name_buf);
        stream_dump(tag, c, r);
        flush_trace(tag);
        if (c >= 4)
            stream_block_dump(tag, c);
    }
}

int main()
{
    setvbuf(stdout, NULL, _IONBF, 0);
    init_device();
    scenario_obj_basic();
    scenario_obj_fail();
    scenario_obj_move();
    scenario_obj_unlock();
    scenario_tex_basic();
    scenario_tex_cursor();
    scenario_tex_fail();
    scenario_tex_sentinel("tex-sentinel", false);
    scenario_tex_sentinel("tex-change", true);
    run_stream("stream-basic", 0, 0);
    run_stream("stream-advance", 0, 0, true);
    run_stream("stream-failtex", 1, 0);
    run_stream("stream-clear", 0, 1);
    return 0;
}
