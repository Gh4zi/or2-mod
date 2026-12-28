// PC PMT device-resource loader: 0x42E490 / 0x42E4F0 (objects: vertex and index
// buffers, material shaders), 0x42E850 / 0x42E8C0 (textures), 0x42E9C0 /
// 0x42EAC0 (release) and the streamed bank load state machine 0x42FE20 /
// 0x430090 / 0x430120.  The PC code runs the step functions once per frame
// until they return 1.
#include "matching.h"
#include "pmt_header.h"
#include "d3d9_min.h"
#include <string.h>
#include <stdlib.h>

typedef unsigned int u32;
typedef unsigned char u8;

struct IDirect3DVertexBuffer9
{
    virtual HRESULT __stdcall QueryInterface(void *, void **) = 0;
    virtual DWORD __stdcall AddRef() = 0;
    virtual DWORD __stdcall Release() = 0;
    virtual HRESULT __stdcall GetDevice(void **) = 0;
    virtual HRESULT __stdcall SetPrivateData(const void *, DWORD, const void *, DWORD) = 0;
    virtual HRESULT __stdcall GetPrivateData(const void *, void *, DWORD *) = 0;
    virtual HRESULT __stdcall FreePrivateData(const void *) = 0;
    virtual DWORD __stdcall SetPriority(DWORD) = 0;
    virtual DWORD __stdcall GetPriority() = 0;
    virtual void __stdcall PreLoad() = 0;
    virtual int __stdcall GetType() = 0;
    virtual HRESULT __stdcall Lock(unsigned int, unsigned int, void **, DWORD) = 0;
    virtual HRESULT __stdcall Unlock() = 0;
};

struct IDirect3DIndexBuffer9
{
    virtual HRESULT __stdcall QueryInterface(void *, void **) = 0;
    virtual DWORD __stdcall AddRef() = 0;
    virtual DWORD __stdcall Release() = 0;
    virtual HRESULT __stdcall GetDevice(void **) = 0;
    virtual HRESULT __stdcall SetPrivateData(const void *, DWORD, const void *, DWORD) = 0;
    virtual HRESULT __stdcall GetPrivateData(const void *, void *, DWORD *) = 0;
    virtual HRESULT __stdcall FreePrivateData(const void *) = 0;
    virtual DWORD __stdcall SetPriority(DWORD) = 0;
    virtual DWORD __stdcall GetPriority() = 0;
    virtual void __stdcall PreLoad() = 0;
    virtual int __stdcall GetType() = 0;
    virtual HRESULT __stdcall Lock(unsigned int, unsigned int, void **, DWORD) = 0;
    virtual HRESULT __stdcall Unlock() = 0;
};

struct IDirect3DTexture9
{
    virtual HRESULT __stdcall QueryInterface(void *, void **) = 0;
    virtual DWORD __stdcall AddRef() = 0;
    virtual DWORD __stdcall Release() = 0;
};

extern "C" HRESULT __stdcall D3DXCreateTextureFromFileInMemory(
    IDirect3DDevice9 *, const void *, unsigned int, void **);
extern "C" HRESULT __stdcall D3DXCreateTextureFromFileInMemoryEx(
    IDirect3DDevice9 *, const void *, unsigned int, unsigned int, unsigned int,
    unsigned int, DWORD, int, int, DWORD, DWORD, DWORD, void *, void *, void **);
extern "C" HRESULT __stdcall D3DXCreateCubeTextureFromFileInMemoryEx(
    IDirect3DDevice9 *, const void *, unsigned int, unsigned int, unsigned int,
    DWORD, int, int, DWORD, DWORD, DWORD, void *, void *, void **);
#ifdef PMT_RUNNER
extern "C" DWORD __stdcall ResumeThread(void *);
#else
extern "C" __declspec(dllimport) DWORD __stdcall ResumeThread(void *);
#endif

// Bank header (PcPmtResources on the PC: +00 system base, +04 texture records,
// +08 video base, +0c object count, +20 object table, +24 texture table,
// +28 pointer to the dword holding the system base).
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

struct PmtObjectInfo
{
    u32 pad0[9];
    int groups;
    u32 pad28;
    int materials;
};

struct PmtGroup;

struct PmtObject
{
    u32 tag;
    u32 *index_slots;
    u32 *vertex_slots;
    u8 *records;
    u32 pad10;
    u32 pad14;
    PmtObjectInfo *info;
    u32 pad1c[5];
    PmtGroup *groups;
    u8 *materials;
    u32 pad38;
};

struct PmtGroup
{
    int frames;
    u32 pad04[5];
    u32 index_len;
    u32 vertex_len;
    u32 pad20;
    u32 pad24;
    u32 pad28;
};

typedef char PmtObjectSizeCheck[sizeof(PmtObject) == 0x3c ? 1 : -1];
typedef char PmtGroupSizeCheck[sizeof(PmtGroup) == 0x2c ? 1 : -1];

// Streamed bank slot (global array g_956d88, 0x2c bytes each).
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

extern IDirect3DDevice9 *g_89bd60_device;
extern u32 g_95b230;
extern u32 g_95b234;
extern u32 g_95b22c;
extern u8 *g_957be0;
extern PmtFileHeader g_95a540;
extern u8 *g_95a548;
extern u32 g_95b254;
extern u8 *g_95b258;
extern u32 g_772464;
extern u32 g_772468;
extern u32 g_95b25c;
extern void *g_955a5c;
extern u32 g_8a89f4;
extern PmtStreamSlot g_956d88[75];
extern const char g_6255d5[];
extern const char g_6268e0[];
extern const char g_6270ec[];

void FUN_40fd70(void *rec, void *material, void *group);
int FUN_440d50(int);
void FUN_440d90(void *);
void FUN_440d70();
void FUN_440d10(int);
void FUN_440d30();
void *FUN_4239c0(void *name, const char *mode);
u32 FUN_423cf0(void *dst, u32 size, u32, void *handle, void *);
int FUN_423e30(void *handle, u32 request);
void FUN_423bd0(void *handle);
void FUN_411940(u32 a, void *out, const char *b, u32 c, const char *d);
int FUN_411a50(void *p);
void FUN_49a650(void *p);
void FUN_430090(PmtStreamSlot *slot);
int FUN_430120(PmtStreamSlot *slot);
const char *__stdcall FUN_536d82(long hr);
void FUN_4021b0(const char *format, ...);

static u8 *reloc_ptr(void *p, u8 *base)
{
    return (u8 *)p + (size_t)base;
}

// 0x42E490: start an object load: point the bank at the system section, write the
// object-table pointer (system+0x18) into system+0x14, record the object count and
// reset the object cursor (object 0, offset 0x18, no texture table).
void FUN_42e490(PmtBank *bank)
{
    u8 *base = *bank->system_ref;
    bank->system = base;
    u32 *table = (u32 *)(base + 0x14);
    bank->object_table = table;
    *table = (u32)(size_t)(base + 0x18);
    bank->object_count = *(u32 *)(base + 4);
    g_95b230 = 0;
    g_95b234 = 0x18;
    bank->texture_table = 0;
}

// 0x42E4F0: one object per call.  Relocates the object's pointers by the system
// base, creates the vertex and index buffers of every group (copying the source
// bytes through Lock/Unlock) and runs the material shader setup (40FD70) for each
// material of the group.  Returns 1 once every object has been processed.
int FUN_42e4f0(PmtBank *bank)
{
    if (g_95b230 >= bank->object_count)
        return 1;
    u8 *base = *bank->system_ref;
    PmtObject *objects = (PmtObject *)(base + g_95b234);
    PmtObject *obj = &objects[g_95b230];
    obj->index_slots = (u32 *)reloc_ptr(obj->index_slots, base);
    obj->vertex_slots = (u32 *)reloc_ptr(obj->vertex_slots, base);
    obj->records = reloc_ptr(obj->records, base);
    obj->pad10 = (u32)(size_t)reloc_ptr((void *)obj->pad10, base);
    obj->pad14 = (u32)(size_t)reloc_ptr((void *)obj->pad14, base);
    obj->info = (PmtObjectInfo *)reloc_ptr(obj->info, base);
    obj->pad1c[0] = (u32)(size_t)reloc_ptr((void *)obj->pad1c[0], base);
    obj->pad1c[1] = (u32)(size_t)reloc_ptr((void *)obj->pad1c[1], base);
    obj->pad1c[2] = (u32)(size_t)reloc_ptr((void *)obj->pad1c[2], base);
    obj->pad1c[3] = (u32)(size_t)reloc_ptr((void *)obj->pad1c[3], base);
    obj->pad1c[4] = (u32)(size_t)reloc_ptr((void *)obj->pad1c[4], base);
    obj->groups = (PmtGroup *)reloc_ptr(obj->groups, base);
    obj->materials = reloc_ptr(obj->materials, base);
    obj->pad38 = (u32)(size_t)reloc_ptr((void *)obj->pad38, base);

    int groups = obj->info->groups;
    if (groups > 0)
    {
        for (int g = 0; g < groups; ++g)
        {
            // Keep the array base, but reload the active object across device calls.
            for (int f = 0; f < objects[g_95b230].groups[g].frames; ++f)
            {
                const u32 index = (u32)g * 4 + f;
                u32 source = *(u32 *)(base + objects[g_95b230].vertex_slots[index] + 4);
                IDirect3DVertexBuffer9 *vb = 0;
                if (g_89bd60_device->CreateVertexBuffer(objects[g_95b230].groups[g].vertex_len, 0, 0, 1,
                        (void **)&vb, 0) == 0)
                {
                    void *data = 0;
                    vb->Lock(0, objects[g_95b230].groups[g].vertex_len, &data, 0);
                    memcpy(data, bank->video + source, objects[g_95b230].groups[g].vertex_len);
                    vb->Unlock();
                    objects[g_95b230].vertex_slots[index] = (u32)(size_t)vb;
                }
                else
                    objects[g_95b230].vertex_slots[index] = 0;
            }
            {
                u32 source = *(u32 *)(base + objects[g_95b230].index_slots[g] + 4);
                IDirect3DIndexBuffer9 *ib = 0;
                if (g_89bd60_device->CreateIndexBuffer(objects[g_95b230].groups[g].index_len, 0, 0x65, 1,
                        (void **)&ib, 0) == 0)
                {
                    void *data = 0;
                    ib->Lock(0, objects[g_95b230].groups[g].index_len, &data, 0);
                    memcpy(data, base + source, objects[g_95b230].groups[g].index_len);
                    ib->Unlock();
                    objects[g_95b230].index_slots[g] = (u32)(size_t)ib;
                }
                else
                    objects[g_95b230].index_slots[g] = 0;
            }
            int count = objects[g_95b230].info->materials;
            if (count > 0)
            {
                u32 rec_off = (u32)count * (u32)g * 0x18;
                u32 mat_off = 0;
                for (int k = 0; k < count; k++)
                {
                    FUN_40fd70(objects[g_95b230].records + rec_off,
                        objects[g_95b230].materials + mat_off,
                        &objects[g_95b230].groups[g]);
                    rec_off += 0x18;
                    mat_off += 0x58;
                }
            }
        }
    }
    u32 next = g_95b230 + 1;
    g_95b230 = next;
    if (next >= bank->object_count)
    {
        g_95b234 += bank->object_count * 0x3c;
        return 1;
    }
    return 0;
}

// 0x42E850: start the texture load: set the texture handle table at cursor offset,
// point its first word at the handle array, advance the cursor past the handles and
// point the texture-record cursor at the records (0x0c bytes after the array).
void FUN_42e850(PmtBank *bank)
{
    u8 *base = *bank->system_ref;
    u32 *table = (u32 *)(base + g_95b234);
    bank->texture_table = (u8 *)table;
    *table = (u32)(size_t)((u8 *)table + 4);
    u32 count = *(u32 *)(bank->system + 8);
    u32 offset = g_95b234 + count * 4 + 4;
    g_95b234 = offset;
    u8 *records = base + offset + 0xc;
    bank->texture_records = records;
    g_957be0 = records;
    g_95b22c = 0;
}

// 0x42E8C0: one texture per call.  Reads the 0x14-byte texture record at
// g_957be0, creates the cube texture when the source data has a dword at +0x70 or
// an ordinary texture otherwise (D3DX from memory, mip levels 4, point/linear
// filter), stores the handle in the bank's handle table and advances the record
// and index cursors.  Returns 1 when every texture has been made.
int FUN_42e8c0(PmtBank *bank)
{
    if (g_95b22c >= *(u32 *)(bank->system + 8))
        return 1;
    u32 *entries = (u32 *)(size_t)*(u32 *)bank->texture_table;
    u32 *slot = entries + g_95b22c;
    u8 *record = g_957be0;
    u32 source = *(u32 *)(record + 4);
    u8 *data = bank->video + source;
    u32 size = *(u32 *)(record + 0x10) + 0x80;
    *slot = 0;
    if (*(u32 *)(data + 0x70) != 0)
    {
        if (D3DXCreateCubeTextureFromFileInMemoryEx(g_89bd60_device, data, size,
                (u32)-1, (u32)-1, 0, 0, 1, 1, 1, 0, 0, 0, (void **)slot) != 0)
            entries[g_95b22c] = 0;
    }
    else
    {
        void *texture = 0;
        HRESULT hr = D3DXCreateTextureFromFileInMemoryEx(g_89bd60_device, data, size,
            (u32)-1, (u32)-1, 4, 0, 0, 1, 1, 3, 0, 0, 0, &texture);
        entries[g_95b22c] = hr == 0 ? (u32)(size_t)texture : 0;
    }
    // Texture creation can advance both cursors before returning.
    g_957be0 += 0x14;
    u32 next = g_95b22c + 1;
    g_95b22c = next;
    if (next >= *(u32 *)(bank->system + 8))
        return 1;
    return 0;
}

// 0x42E9C0: release the vertex and index buffers of `count` objects (starting at
// the object table) and clear the bank's object table pointer.
void FUN_42e9c0(PmtBank *bank, int count)
{
    u32 *table = bank->object_table;
    if (!table)
        goto done;
    {
        PmtObject *obj = (PmtObject *)(size_t)*table;
        u32 remaining = (u32)count;
        if (!remaining)
            goto done;
        do
        {
            // Release can replace the slot arrays and change the remaining work.
            for (int g = 0; g < obj->info->groups; ++g)
            {
                for (int f = 0; f < obj->groups[g].frames; ++f)
                {
                    const u32 index = (u32)g * 4 + f;
                    u32 handle = obj->vertex_slots[index];
                    if (handle)
                    {
                        ((IDirect3DVertexBuffer9 *)(size_t)handle)->Release();
                        obj->vertex_slots[index] = 0;
                    }
                }
                u32 handle = obj->index_slots[g];
                if (handle)
                {
                    ((IDirect3DIndexBuffer9 *)(size_t)handle)->Release();
                    obj->index_slots[g] = 0;
                }
            }
            obj = (PmtObject *)((u8 *)obj + 0x3c);
        } while (--remaining);
    }
done:
    bank->object_table = 0;
}

// 0x42EAC0: release `count` texture handles from the bank's texture table (skipping
// null and the 0x8A89F4 sentinel) and clear the table pointer.
void FUN_42eac0(PmtBank *bank, int count)
{
    // Release may change the global. Keep the original exclusion for this pass.
    const u32 sentinel = g_8a89f4;
    u32 *header = (u32 *)bank->texture_table;
    if (header)
    {
        u32 *entries = (u32 *)*header;
        if (count > 0)
        {
            for (int i = 0; i < count; i++)
            {
                u32 handle = entries[i];
                if (handle && handle != sentinel)
                {
                    ((IDirect3DTexture9 *)(size_t)handle)->Release();
                    entries[i] = 0;
                }
            }
        }
    }
    bank->texture_table = 0;
}

// 0x42FE20: one step of the streamed PMT bank load for bank `index` (file/name
// pointer arg2).  Locks out the stream thread, runs the 1..5 state machine
// (open -> read the 8-byte header -> read the system block and the second buffer ->
// wait for both -> relocate the block and close the file -> create the textures)
// and restores the thread.  Returns 1 when the step completed, 0 while waiting.
int FUN_42fe20(int index, void *arg2)
{
    PmtStreamSlot *slot = &g_956d88[index];
    int result = 1;
    int kind = slot->kind;
    FUN_440d50(kind == 7 || kind == 5 || kind == 4 || kind == 9);
    ResumeThread(g_955a5c);
    switch (g_95b254)
    {
    case 1:
        g_95b258 = (u8 *)FUN_4239c0(arg2, g_6268e0);
        if (g_95b258)
        {
            g_772464 = FUN_423cf0(&g_95a540, sizeof(g_95a540), 0, g_95b258, 0);
            g_95b254 = 2;
        }
        break;
    case 2:
        if (FUN_423e30(g_95b258, g_772464))
        {
            FUN_440d90(arg2);
            FUN_440d10(0);
            FUN_440d50(0);
            u8 *block = (u8 *)malloc(g_95a540.systemSize + 8);
            u8 *trailer = block + g_95a540.systemSize;
            *(u8 **)trailer = block;
            *(u32 *)(trailer + 4) = 0;
            slot->block = trailer;
            FUN_440d30();
            FUN_440d70();
            FUN_49a650(slot->block);
            FUN_49a650(slot->block);
            FUN_411940(g_95a540.dataSize, &slot->data, g_6255d5, 0, g_6255d5);
            g_772464 = FUN_423cf0(*(u8 **)slot->block, g_95a540.systemSize, 0, g_95b258, 0);
            g_772468 = FUN_423cf0(slot->data, g_95a540.dataSize, 0, g_95b258, 0);
            g_95b254 = 3;
        }
        break;
    case 3:
        if (FUN_423e30(g_95b258, g_772464))
            g_95b254 = 4;
        break;
    case 4:
        if (FUN_423e30(g_95b258, g_772468))
        {
            FUN_430090(slot);
            FUN_423bd0(g_95b258);
            g_95b254 = 5;
            result = 0;
        }
        break;
    case 5:
        if (FUN_430120(slot))
        {
            u8 *data = slot->data;
            slot->status0 = 2;
            slot->state = 3;
            if (FUN_411a50(data))
                slot->data = 0;
            g_95b254 = 0;
        }
        break;
    }
    FUN_440d70();
    FUN_440d90(0);
    return result;
}

// 0x430090: relocate the loaded system block: the block header (+04 record offset,
// +08 handle count, +0c, +10 entry count, +14 entry table, +1c) gets the block base
// added, every 8-byte entry's +04 pointer gets the block base added, the slot table
// is placed count*4 bytes below the end of the block and the record cursor is set.
void FUN_430090(PmtStreamSlot *slot)
{
    u8 *block = *(u8 **)slot->block;
    slot->header = block;
    u32 off = *(u32 *)(block + 4);
    u8 *records = block + off + 0xc;
    slot->records = records;
    g_95a548 = records;
    u32 count = *(u32 *)(block + 8);
    slot->table = (u8 *)(g_95a540.systemSize - count * 4 + (u32)(size_t)block);
    *(u32 *)(block + 0x14) += (u32)(size_t)block;
    for (u32 i = 0; i < *(u32 *)(slot->header + 0x10); ++i)
    {
        u32 *p = (u32 *)(*(u32 *)(slot->header + 0x14) + i * 8 + 4);
        *p += (u32)(size_t)slot->header;
    }
    u8 *header = slot->header;
    *(u32 *)(header + 0x1c) += (u32)(size_t)header;
    g_95b25c = 0;
}

// 0x430120: one texture of the loaded system block per call.  The record at
// g_95a548 is 0x14 bytes: +0d format, +04 source offset, +10 data size.  Records
// with format 0 or size 0 are skipped; the others are created with
// D3DXCreateTextureFromFileInMemory from the second buffer (slot->data + source)
// into the slot table; a failed create logs 536D82(hr) through 4021B0.  Returns 1
// when every handle (header+8) has been visited.
int FUN_430120(PmtStreamSlot *slot)
{
    u32 count = *(u32 *)(slot->header + 8);
    if (count == 0)
        return 1;
    u8 *record = g_95a548;
    if (record[0xd] != 0)
    {
        u32 size = *(u32 *)(record + 0x10);
        if (size != 0)
        {
            u32 source = *(u32 *)(record + 4);
            u32 index = g_95b25c;
            u8 *data = slot->data + source;
            u32 *dst = (u32 *)(slot->table + index * 4);
            HRESULT hr = D3DXCreateTextureFromFileInMemory(g_89bd60_device, data,
                size, (void **)dst);
            if (hr < 0)
                FUN_4021b0(g_6270ec, FUN_536d82(hr));
            g_95a548 += 0x14;
            u32 next = g_95b25c + 1;
            g_95b25c = next;
            if (next >= *(u32 *)(slot->header + 8))
                return 1;
            return 0;
        }
    }
    g_95a548 = record + 0x14;
    u32 next = g_95b25c + 1;
    g_95b25c = next;
    return next >= count;
}
