// PC stream-thread job helpers: file-cache slot reservation 0x423400, read
// request cancel 0x423F90, free-node pool init 0x424430, pool alloc 0x4244F0
// and pool free 0x424580.  The pool owns `count` nodes of 12 bytes (data
// pointer, next, prev) allocated after `count * stride` bytes of element data;
// the two job queues (0x955aa4 / 0x955a88) are guarded by semaphores
// 0x955aac / 0x955a90 and the worker thread handle lives in 0x955a5c.
#include "matching.h"

typedef unsigned int u32;
typedef unsigned char u8;

#ifdef STREAM_JOBS_RUNNER
extern "C" unsigned long __stdcall WaitForSingleObject(void *, unsigned long);
extern "C" void *__stdcall CreateSemaphoreA(void *, long, long, const char *);
extern "C" int __stdcall ReleaseSemaphore(void *, long, long *);
extern "C" unsigned long __stdcall ResumeThread(void *);
#else
extern "C" __declspec(dllimport) unsigned long __stdcall WaitForSingleObject(void *, unsigned long);
extern "C" __declspec(dllimport) void *__stdcall CreateSemaphoreA(void *, long, long, const char *);
extern "C" __declspec(dllimport) int __stdcall ReleaseSemaphore(void *, long, long *);
extern "C" __declspec(dllimport) unsigned long __stdcall ResumeThread(void *);
#endif

extern void *(*g_753d2c)(unsigned int);

extern u32 g_955aa0;
extern u8 *g_955a98;
extern u32 g_955a9c;
extern void *g_955aac;
extern void *g_955aa4;
extern void *g_955a90;
extern void *g_955a88;
extern void *g_955a5c;

struct CacheSlot
{
    u32 key;    // +0x00
    u32 pad4;   // +0x04
    u32 subkey; // +0x08
    u32 users;  // +0x0c
};

struct PoolNode
{
    void *data;       // +0x00
    PoolNode *next;   // +0x04
    PoolNode *prev;   // +0x08
};

struct Pool
{
    PoolNode *head; // +0x00
    PoolNode *tail; // +0x04
    void *sem;      // +0x08
    void *alloc;    // +0x0c
};

struct JobNode
{
    u8 *job;    // +0x00 (job + 0x0c id, +0x10 active, +0x14 object)
    JobNode *next; // +0x04
};

typedef void (__cdecl *JobCancelFn)(void *);

struct JobObjectOps
{
    void *slots[5];
    JobCancelFn cancel; // +0x14
};

struct JobObject
{
    u8 pad[0x2c];
    JobObjectOps *ops;  // +0x2c
};

// 0x423400: reserve the file-cache slot for (key, subkey).  An existing slot
// gets one more user and returns 1; otherwise the next free slot from the
// round-robin cursor (wrapping at count) takes the keys, gets one user, the
// cursor advances, and 0 is returned.  The slot index is stored in *out.
int FUN_423400(u32 key, u32 subkey, u32 *out)
{
    u32 count = g_955aa0;
    CacheSlot *table = (CacheSlot *)g_955a98;
    for (u32 i = 0; i < count; ++i)
    {
        if (table[i].key == key && table[i].subkey == subkey)
        {
            *out = i;
            ++table[i].users;
            return 1;
        }
    }

    u32 i = g_955a9c;
    while (table[i].users != 0)
    {
        if (++i >= count)
            i = 0;
    }

    *out = i;
    table[i].key = key;
    table[i].subkey = subkey;
    ++table[i].users;
    g_955a9c = i + 1;
    if (g_955a9c >= count)
        g_955a9c = 0;
    return 0;
}

// 0x423F90: cancel the read request `id` (the id is passed in ESI).  Unless the
// id is 0x80000000, each of the two job queues is locked in turn; a node whose
// job id matches has the job marked active (+0x10 = 1) and its object's cancel
// callback (object+0x2c -> ops, ops+0x14) called with the object.  The
// semaphore is released after each queue and the worker thread is resumed.
void FUN_423f90(int id)
{
    if (id == (int)0x80000000)
        return;
    if (WaitForSingleObject(g_955aac, 0xffffffff) == 0)
    {
        JobNode *n = (JobNode *)g_955aa4;
        if (n)
        {
            u8 *job = n->job;
            while (*(int *)(job + 0x0c) != id)
            {
                n = n->next;
                if (!n)
                    break;
                job = n->job;
            }
            if (*(int *)(job + 0x0c) == id)
            {
                *(int *)(job + 0x10) = 1;
                JobObject *obj = *(JobObject **)(job + 0x14);
                obj->ops->cancel(obj);
            }
        }
        ReleaseSemaphore(g_955aac, 1, 0);
    }
    if (WaitForSingleObject(g_955a90, 0xffffffff) == 0)
    {
        JobNode *n = (JobNode *)g_955a88;
        if (n)
        {
            u8 *job = n->job;
            while (*(int *)(job + 0x0c) != id)
            {
                n = n->next;
                if (!n)
                    break;
                job = n->job;
            }
            if (*(int *)(job + 0x0c) == id)
            {
                *(int *)(job + 0x10) = 1;
                JobObject *obj = *(JobObject **)(job + 0x14);
                obj->ops->cancel(obj);
            }
        }
        ReleaseSemaphore(g_955a90, 1, 0);
    }
    ResumeThread(g_955a5c);
}

// 0x424080: FUN_43fa20 tail-calls this to clear the cached disc path.
extern char g_95b008[];

void FUN_424080()
{
    g_95b008[0] = 0;
}

// 0x424430: initialise a pool of `count` nodes of `stride` bytes (pool in EBX,
// count in EAX, stride in EDI, createSem on the stack).  The allocation is
// `count * (stride + 0xc)` bytes: the element data first, then the 12-byte
// nodes linked both ways with the first/last ends null.  The optional
// semaphore is created at count 1.  Returns the allocation base.
void *FUN_424430(Pool *pool, int count, int stride, int createSem)
{
    if (count == 0)
    {
        pool->head = 0;
        pool->tail = 0;
        pool->alloc = 0;
    }
    else
    {
        u8 *base = (u8 *)g_753d2c(count * (stride + 0xc));
        PoolNode *nodes = (PoolNode *)(base + count * stride);
        pool->alloc = base;
        if (count > 0)
        {
            for (int i = 0; i < count; i++)
            {
                PoolNode *n = (PoolNode *)((u8 *)nodes + i * 0xc);
                n->data = base + i * stride;
                n->next = (PoolNode *)((u8 *)n + 0xc);
                n->prev = (PoolNode *)((u8 *)n - 0xc);
            }
            nodes->prev = 0;
            ((PoolNode *)((u8 *)nodes + (count - 1) * 0xc))->next = 0;
            pool->head = nodes;
            pool->tail = (PoolNode *)((u8 *)nodes + (count - 1) * 0xc);
        }
    }
    if (createSem)
        pool->sem = CreateSemaphoreA(0, 1, 1, 0);
    else
        pool->sem = 0;
    return pool->alloc;
}

// 0x4244F0: take the head node from the pool (pool in EAX).  With a semaphore
// the call waits forever and returns 0 when the wait fails; the last node
// clears head and tail, otherwise the new head's prev is cleared; the taken
// node's next is cleared and the semaphore released.  Returns the node.
PoolNode *FUN_4244f0(Pool *pool)
{
    if (pool->sem && WaitForSingleObject(pool->sem, 0xffffffff) != 0)
        return 0;
    PoolNode *node = pool->head;
    if (node)
    {
        if (node == pool->tail)
        {
            pool->head = 0;
            pool->tail = 0;
        }
        else
        {
            PoolNode *next = node->next;
            pool->head = next;
            if (next)
                next->prev = 0;
        }
        node->next = 0;
    }
    if (pool->sem)
        ReleaseSemaphore(pool->sem, 1, 0);
    return node;
}

// 0x424580: return `node` (in ESI) to the tail of the pool (pool in EAX).  With
// a semaphore the call waits forever and returns without linking when the wait
// fails; an empty pool sets head and tail, otherwise the old tail's next and
// the node's prev are linked.  The node's next is cleared and the semaphore
// released.
void FUN_424580(Pool *pool, PoolNode *node)
{
    if (pool->sem && WaitForSingleObject(pool->sem, 0xffffffff) != 0)
        return;
    if (pool->tail)
    {
        pool->tail->next = node;
        node->prev = pool->tail;
        node->next = 0;
        pool->tail = node;
    }
    else
    {
        pool->head = node;
        pool->tail = node;
        node->next = 0;
        node->prev = 0;
    }
    if (pool->sem)
        ReleaseSemaphore(pool->sem, 1, 0);
}
