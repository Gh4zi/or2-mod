// Native x86 runner for the reconstructed stream-job helpers in
// tools/matching/data/src/m4/stream_jobs.cpp:
//   0x423400 file-cache slot reservation
//   0x423F90 read request cancel
//   0x424430 pool init
//   0x4244F0 pool alloc
//   0x424580 pool free
// Build with /DSTREAM_JOBS_RUNNER; see tools/matching/unicorn/README.md.
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

typedef unsigned int u32;
typedef unsigned char u8;

struct CacheSlot
{
    u32 key;
    u32 pad4;
    u32 subkey;
    u32 users;
};

struct PoolNode
{
    void *data;
    PoolNode *next;
    PoolNode *prev;
};

struct Pool
{
    PoolNode *head;
    PoolNode *tail;
    void *sem;
    void *alloc;
};

struct JobNode
{
    u8 *job;
    JobNode *next;
};

typedef void (__cdecl *JobCancelFn)(void *);

struct JobObjectOps
{
    void *slots[5];
    JobCancelFn cancel;
};

struct JobObject
{
    u8 pad[0x2c];
    JobObjectOps *ops;
};

// Globals shared with stream_jobs.cpp.
u32 g_955aa0;
u8 *g_955a98;
u32 g_955a9c;
void *g_955aac;
void *g_955aa4;
void *g_955a90;
void *g_955a88;
void *g_955a5c;
void *(*g_753d2c)(unsigned int);

int FUN_423400(u32 key, u32 subkey, u32 *out);
void FUN_423f90(int id);
void *FUN_424430(Pool *pool, u32 count, u32 stride, int createSem);
PoolNode *FUN_4244f0(Pool *pool);
void FUN_424580(Pool *pool, PoolNode *node);

// ---- output buffer
static char g_out[131072];
static size_t g_outlen;

static void emit(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(g_out + g_outlen, sizeof(g_out) - g_outlen, fmt, ap);
    va_end(ap);
    if (n > 0)
        g_outlen += (size_t)n;
}

// ---- fake Win32 / allocator environment
static u8 g_arena[0x10000];
static u32 g_arena_cursor;
static u32 g_sem_count;
static int g_wait_fail_a;
static int g_wait_fail_b;

static void *stub_malloc(unsigned int size)
{
    u32 off = (g_arena_cursor + 15u) & ~15u;
    g_arena_cursor = off + size;
    if (off + size <= sizeof(g_arena))
        memset(g_arena + off, 0, size);
    emit("malloc size=%x -> a%x\n", size, off);
    return g_arena + off;
}

extern "C" unsigned long __stdcall WaitForSingleObject(void *h, unsigned long ms)
{
    u32 v = (u32)(size_t)h;
    unsigned long r = 0;
    if (v == 0xA1)
        r = g_wait_fail_a ? 1 : 0;
    else if (v == 0xB2)
        r = g_wait_fail_b ? 1 : 0;
    emit("wait h=%x ms=%x -> %lu\n", v, (u32)ms, r);
    return r;
}

extern "C" void *__stdcall CreateSemaphoreA(void *attr, long init, long max, const char *name)
{
    (void)attr;
    (void)name;
    u32 h = 0x50000001u + g_sem_count++;
    emit("createsem init=%ld max=%ld -> %x\n", init, max, h);
    return (void *)(size_t)h;
}

extern "C" int __stdcall ReleaseSemaphore(void *h, long cnt, long *prev)
{
    emit("release h=%x cnt=%ld -> 1\n", (u32)(size_t)h, cnt);
    if (prev)
        *prev = 0;
    return 1;
}

extern "C" unsigned long __stdcall ResumeThread(void *h)
{
    emit("resume h=%x\n", (u32)(size_t)h);
    return 0;
}

// ---- node reference formatting (pool-relative arena nodes or ext nodes)
static PoolNode g_ext[8];
static Pool g_pool;

static const char *ref_node(void *p, Pool *pool)
{
    static char bufs[8][32];
    static int bi;
    char *b = bufs[bi++ & 7];
    if (!p)
    {
        strcpy(b, "0");
        return b;
    }
    u8 *base = (u8 *)pool->alloc;
    if (base && (u8 *)p >= base && (u8 *)p < base + 0x4000)
    {
        sprintf(b, "a%x", (u32)((u8 *)p - base));
        return b;
    }
    for (int i = 0; i < 8; i++)
    {
        if ((void *)&g_ext[i] == p)
        {
            sprintf(b, "e%d", i);
            return b;
        }
    }
    sprintf(b, "?%x", (u32)(size_t)p);
    return b;
}

static void dump_pool(const char *tag, Pool *pool, int n_ext, int n_arena, int stride)
{
    emit("%s head=%s tail=%s sem=%x\n", tag, ref_node(pool->head, pool),
         ref_node(pool->tail, pool), (u32)(size_t)pool->sem);
    for (int i = 0; i < n_ext; i++)
        emit("%s e%d next=%s prev=%s\n", tag, i, ref_node(g_ext[i].next, pool),
             ref_node(g_ext[i].prev, pool));
    if (n_arena > 0 && pool->alloc)
    {
        u8 *base = (u8 *)pool->alloc;
        for (int i = 0; i < n_arena; i++)
        {
            PoolNode *n = (PoolNode *)(base + n_arena * stride + i * 0xc);
            emit("%s a%x next=%s prev=%s\n", tag, n_arena * stride + i * 0xc,
                 ref_node(n->next, pool), ref_node(n->prev, pool));
        }
    }
}

static void ext_reset(void)
{
    memset(g_ext, 0, sizeof(g_ext));
    for (int i = 0; i < 8; i++)
        g_ext[i].data = (void *)(size_t)(0x1000 + i * 0x10);
}

static void manual_pool(Pool *p, int count, u32 sem)
{
    for (int i = 0; i < count; i++)
    {
        g_ext[i].next = (i + 1 < count) ? &g_ext[i + 1] : 0;
        g_ext[i].prev = (i > 0) ? &g_ext[i - 1] : 0;
    }
    p->head = count ? &g_ext[0] : 0;
    p->tail = count ? &g_ext[count - 1] : 0;
    p->sem = (void *)(size_t)sem;
    p->alloc = 0;
}

// ---- 0x423400 scenarios
static CacheSlot g_table[8];

static void scn_423400(const char *tag, u32 count, u32 cursor,
                       const CacheSlot *init, u32 key, u32 subkey)
{
    memset(g_table, 0, sizeof(g_table));
    for (u32 i = 0; i < count; i++)
        g_table[i] = init[i];
    g_955aa0 = count;
    g_955a9c = cursor;
    g_955a98 = (u8 *)g_table;
    u32 out = 0xdeadbeef;
    int r = FUN_423400(key, subkey, &out);
    emit("423400 %s key=%x sub=%x ret=%d out=%x cursor=%u tbl=[", tag, key, subkey,
         r, out, g_955a9c);
    for (u32 i = 0; i < count; i++)
        emit("%s%x/%x/%u", i ? "," : "", g_table[i].key, g_table[i].subkey,
             g_table[i].users);
    emit("]\n");
}

static void run_423400(void)
{
    CacheSlot t1[4] = {{1, 0, 0, 1}, {2, 0, 0, 0}, {3, 0, 0, 2}, {4, 0, 0, 0}};
    CacheSlot t3[4] = {{1, 0, 0, 1}, {2, 0, 0, 1}, {3, 0, 0, 0}, {4, 0, 0, 1}};
    CacheSlot t4[3] = {{1, 0, 0, 0}, {2, 0, 0, 1}, {3, 0, 0, 1}};
    CacheSlot t5[1] = {{0, 0, 0, 0}};
    CacheSlot t6[2] = {{7, 0, 8, 1}, {7, 0, 9, 2}};
    CacheSlot t8[2] = {{5, 0, 6, 0}, {1, 0, 2, 1}};
    scn_423400("c1", 4, 0, t1, 3, 0);
    scn_423400("c2", 4, 0, t1, 5, 6);
    scn_423400("c3", 4, 3, t3, 9, 9);
    scn_423400("c4", 3, 2, t4, 9, 9);
    scn_423400("c5", 1, 0, t5, 7, 8);
    scn_423400("c6", 2, 0, t6, 7, 9);
    scn_423400("c7", 2, 0, t6, 7, 8);
    scn_423400("c8", 2, 0, t8, 5, 6);
    CacheSlot duplicate[2] = {{7, 0, 8, 0xffffffffu}, {7, 0, 8, 2}};
    scn_423400("first-hit", 2, 1, duplicate, 7, 8);
    scn_423400("last-free", 4, 3, t1, 9, 1);
    scn_423400("skip-busy", 4, 0, t1, 9, 1);
}

// ---- 0x424430 scenarios
static const char *ref_alloc(void *p, u8 *base)
{
    static char bufs[8][32];
    static int bi;
    char *b = bufs[bi++ & 7];
    if (!p)
    {
        strcpy(b, "0");
        return b;
    }
    sprintf(b, "a%x", (u32)((u8 *)p - base));
    return b;
}

static void scn_424430(const char *tag, int count, int stride, int createSem)
{
    g_arena_cursor = 0;
    Pool p;
    memset(&p, 0, sizeof(p));
    void *ret = FUN_424430(&p, count, stride, createSem);
    u8 *base = (u8 *)p.alloc;
    emit("424430 %s count=%d stride=%x sem=%d ret=%s head=%s tail=%s semh=%x\n",
         tag, count, stride, createSem, base ? ref_alloc(ret, base) : "0",
         base ? ref_alloc(p.head, base) : "0", base ? ref_alloc(p.tail, base) : "0",
         (u32)(size_t)p.sem);
    for (int i = 0; i < count; i++)
    {
        PoolNode *n = (PoolNode *)(base + count * stride + i * 0xc);
        emit("424430 %s n%d data=%x next=%s prev=%s\n", tag, i,
             (u32)((u8 *)n->data - base), ref_alloc(n->next, base),
             ref_alloc(n->prev, base));
    }
}

static void run_424430(void)
{
    scn_424430("p1", 0, 8, 0);
    scn_424430("p2", 0, 8, 1);
    scn_424430("p3", 3, 0x10, 0);
    scn_424430("p4", 1, 0x20, 1);
    scn_424430("p5", 2, 0x18, 0);
}

// ---- 0x4244F0 scenarios
static void scn_4244f0(const char *tag, int count, u32 sem, int fail, int calls)
{
    ext_reset();
    manual_pool(&g_pool, count, sem);
    g_wait_fail_a = fail;
    for (int c = 1; c <= calls; c++)
    {
        PoolNode *r = FUN_4244f0(&g_pool);
        emit("4244f0 %s call%d sem=%x ret=%s\n", tag, c, (u32)(size_t)g_pool.sem,
             ref_node(r, &g_pool));
        char t[64];
        snprintf(t, sizeof(t), "4244f0 %s call%d", tag, c);
        dump_pool(t, &g_pool, count, 0, 0);
    }
}

static void run_4244f0(void)
{
    scn_4244f0("a1", 0, 0, 0, 1);
    scn_4244f0("a2", 3, 0, 0, 4);
    scn_4244f0("a3", 2, 0xA1, 1, 1);
    scn_4244f0("a4", 2, 0xA1, 0, 1);
    scn_4244f0("a5", 0, 0xA1, 0, 1);
}

// ---- 0x424580 scenarios
static void scn_424580(const char *tag, int count, u32 sem, int fail)
{
    ext_reset();
    manual_pool(&g_pool, count, sem);
    PoolNode *node = &g_ext[5];
    node->next = 0;
    node->prev = 0;
    node->data = (void *)(size_t)0x5555;
    g_wait_fail_a = fail;
    FUN_424580(&g_pool, node);
    emit("424580 %s sem=%x node=%s\n", tag, (u32)(size_t)g_pool.sem,
         ref_node(node, &g_pool));
    dump_pool(tag, &g_pool, 6, 0, 0);
}

static void run_424580(void)
{
    scn_424580("f1", 0, 0, 0);
    scn_424580("f2", 2, 0, 0);
    scn_424580("f3", 1, 0, 0);
    scn_424580("f4", 2, 0xA1, 1);
    scn_424580("f5", 2, 0xA1, 0);
}

// ---- pool integration (init -> alloc -> alloc -> free)
static void run_pool_integration(void)
{
    g_arena_cursor = 0;
    Pool p;
    memset(&p, 0, sizeof(p));
    void *ret = FUN_424430(&p, 2, 0x10, 1);
    u8 *base = (u8 *)p.alloc;
    emit("integ 424430 ret=%s head=%s tail=%s semh=%x\n",
         base ? ref_alloc(ret, base) : "0", base ? ref_alloc(p.head, base) : "0",
         base ? ref_alloc(p.tail, base) : "0", (u32)(size_t)p.sem);
    dump_pool("integ init", &p, 0, 2, 0x10);
    g_wait_fail_a = 0;
    PoolNode *a = FUN_4244f0(&p);
    emit("integ alloc1 ret=%s\n", ref_node(a, &p));
    dump_pool("integ after1", &p, 0, 2, 0x10);
    PoolNode *b = FUN_4244f0(&p);
    emit("integ alloc2 ret=%s\n", ref_node(b, &p));
    dump_pool("integ after2", &p, 0, 2, 0x10);
    FUN_424580(&p, a);
    emit("integ free1 node=%s\n", ref_node(a, &p));
    dump_pool("integ afterfree", &p, 0, 2, 0x10);
}

// ---- 0x423F90 scenarios
static u8 g_jobs[6][0x20];
static JobObject g_job_objs[6];
static JobObjectOps g_ops;
static JobNode g_qnodes[8];
static JobObject *g_obj_index[6];

static void __cdecl stub_cancel(void *p)
{
    int idx = -1;
    for (int i = 0; i < 6; i++)
        if ((void *)g_obj_index[i] == p)
            idx = i;
    emit("cancel obj=%d\n", idx);
}

static void setup_jobs(void)
{
    static const int ids[6] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66};
    memset(g_jobs, 0, sizeof(g_jobs));
    memset(g_job_objs, 0, sizeof(g_job_objs));
    memset(&g_ops, 0, sizeof(g_ops));
    g_ops.cancel = stub_cancel;
    for (int i = 0; i < 6; i++)
    {
        *(int *)(g_jobs[i] + 0x0c) = ids[i];
        *(int *)(g_jobs[i] + 0x10) = 0;
        *(JobObject **)(g_jobs[i] + 0x14) = &g_job_objs[i];
        g_job_objs[i].ops = &g_ops;
        g_obj_index[i] = &g_job_objs[i];
    }
}

static void scn_cancel(const char *tag, int id, int fail_a, int fail_b,
                       const int *a, int na, const int *b, int nb)
{
    setup_jobs();
    JobNode *nodesA = &g_qnodes[0];
    JobNode *nodesB = &g_qnodes[4];
    for (int i = 0; i < na; i++)
    {
        nodesA[i].job = g_jobs[a[i]];
        nodesA[i].next = (i + 1 < na) ? &nodesA[i + 1] : 0;
    }
    for (int i = 0; i < nb; i++)
    {
        nodesB[i].job = g_jobs[b[i]];
        nodesB[i].next = (i + 1 < nb) ? &nodesB[i + 1] : 0;
    }
    g_955aac = (void *)(size_t)0xA1;
    g_955aa4 = na ? (void *)nodesA : 0;
    g_955a90 = (void *)(size_t)0xB2;
    g_955a88 = nb ? (void *)nodesB : 0;
    g_955a5c = (void *)(size_t)0x77;
    g_wait_fail_a = fail_a;
    g_wait_fail_b = fail_b;
    FUN_423f90(id);
    emit("423F90 %s id=%x active=", tag, id);
    for (int i = 0; i < 6; i++)
        emit("%d", *(int *)(g_jobs[i] + 0x10));
    emit("\n");
}

static void run_423f90(void)
{
    static const int e0[1] = {0};
    static const int e1[2] = {0, 1};
    static const int e2[1] = {2};
    static const int e3[2] = {3, 4};
    static const int e6[6] = {0, 1, 2, 3, 4, 5};
    static const int e11[2] = {3, 0};
    scn_cancel("k1", (int)0x80000000u, 0, 0, 0, 0, 0, 0);
    scn_cancel("k2", 0x22, 0, 0, e1, 2, e2, 1);
    scn_cancel("k3", 0x11, 0, 0, e1, 2, e11, 2);
    scn_cancel("k4", 0x99, 0, 0, e1, 2, e3, 2);
    scn_cancel("k5", 0x11, 0, 0, 0, 0, 0, 0);
    scn_cancel("k6", 0x33, 1, 0, e2, 1, e2, 1);
    scn_cancel("k7", 0x11, 0, 1, e0, 1, e0, 1);
    scn_cancel("k8", 0x11, 1, 1, e0, 1, e0, 1);
    scn_cancel("k9", 0x66, 0, 0, e6, 6, 0, 0);
    scn_cancel("k10", 0x66, 0, 0, e1, 2, e6, 6);
}

char g_95b008[] = "ABCD";
void FUN_424080();

int main(void)
{
    g_753d2c = stub_malloc;
    g_sem_count = 0;
    run_423400();
    run_424430();
    run_4244f0();
    run_424580();
    run_pool_integration();
    run_423f90();
    FUN_424080();
    u32 path;
    memcpy(&path, g_95b008, sizeof(path));
    emit("424080 path=%08x\n", path);
    fwrite(g_out, 1, g_outlen, stdout);
    fflush(stdout);
    return 0;
}
