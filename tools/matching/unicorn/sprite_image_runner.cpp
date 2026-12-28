// Native x86 runner for the reconstructed image draw 0x42A0A0
// (tools/matching/data/src/m4/sprite_image.cpp).
// Build with the matching source and no extra defines:
//   cl /nologo /O2 /EHsc /I <matching/include> sprite_image_runner.cpp sprite_image.cpp
// See tools/matching/unicorn/README.md.
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>
#include <float.h>

typedef unsigned int DWORD;
typedef long HRESULT;

struct SurfaceDesc
{
    int Format;
    int Type;
    DWORD Usage;
    int Pool;
    int MultiSampleType;
    DWORD MultiSampleQuality;
    unsigned int Width;
    unsigned int Height;
};

struct Texture_42a0a0
{
    virtual HRESULT __stdcall QueryInterface(void *, void **) = 0;
    virtual DWORD __stdcall AddRef() = 0;
    virtual DWORD __stdcall Release() = 0;
    virtual HRESULT __stdcall GetDevice(void **) = 0;
    virtual HRESULT __stdcall SetPrivateData(const void *, const void *, DWORD, DWORD) = 0;
    virtual HRESULT __stdcall GetPrivateData(const void *, void *, DWORD *) = 0;
    virtual HRESULT __stdcall FreePrivateData(const void *) = 0;
    virtual DWORD __stdcall SetPriority(DWORD) = 0;
    virtual DWORD __stdcall GetPriority() = 0;
    virtual void __stdcall PreLoad() = 0;
    virtual int __stdcall GetType() = 0;
    virtual DWORD __stdcall SetLOD(DWORD) = 0;
    virtual DWORD __stdcall GetLOD() = 0;
    virtual DWORD __stdcall GetLevelCount() = 0;
    virtual HRESULT __stdcall SetAutoGenFilterType(int) = 0;
    virtual int __stdcall GetAutoGenFilterType() = 0;
    virtual void __stdcall GenerateMipSubLevels() = 0;
    virtual HRESULT __stdcall GetLevelDesc(unsigned int, SurfaceDesc *) = 0;
};

struct Sprite_42a0a0
{
    virtual HRESULT __stdcall QueryInterface(void *, void **) = 0;
    virtual DWORD __stdcall AddRef() = 0;
    virtual DWORD __stdcall Release() = 0;
    virtual HRESULT __stdcall GetDevice(void **) = 0;
    virtual HRESULT __stdcall GetTransform(void *) = 0;
    virtual HRESULT __stdcall SetTransform(const void *) = 0;
    virtual HRESULT __stdcall SetWorldViewRH(const void *, const void *) = 0;
    virtual HRESULT __stdcall SetWorldViewLH(const void *, const void *) = 0;
    virtual HRESULT __stdcall Begin(DWORD) = 0;
    virtual HRESULT __stdcall Draw(void *, const void *, const void *, const void *, DWORD) = 0;
};

struct Bank_42a0a0
{
    int state;
    int pad4;
    Texture_42a0a0 **textures;
    char padc[0x2c - 0xc];
};

struct D3DXMATRIX
{
    float m[4][4];
};

// Globals shared with sprite_image.cpp.
Sprite_42a0a0 *g_95b218;
Bank_42a0a0 g_956d88[75];
extern const float g_619a34 = 0.0f;
extern const float g_628064 = 0.5f;
float g_740c94 = 1.0f;
float g_740c98 = 1.0f;

struct Image_42a0a0;
void FUN_42a0a0(Image_42a0a0 *img);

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

static unsigned fbits(float f)
{
    unsigned u;
    memcpy(&u, &f, 4);
    return u;
}

static float u2f(unsigned u)
{
    float f;
    memcpy(&f, &u, 4);
    return f;
}

// ---- fake textures and sprite
struct FakeTexture : Texture_42a0a0
{
    const char *name;
    unsigned W;
    unsigned H;

    FakeTexture(const char *n, unsigned w, unsigned h) : name(n), W(w), H(h) {}

    HRESULT __stdcall QueryInterface(void *, void **) override { return 0; }
    DWORD __stdcall AddRef() override { return 1; }
    DWORD __stdcall Release() override { return 0; }
    HRESULT __stdcall GetDevice(void **) override { return 0; }
    HRESULT __stdcall SetPrivateData(const void *, const void *, DWORD, DWORD) override { return 0; }
    HRESULT __stdcall GetPrivateData(const void *, void *, DWORD *) override { return 0; }
    HRESULT __stdcall FreePrivateData(const void *) override { return 0; }
    DWORD __stdcall SetPriority(DWORD) override { return 0; }
    DWORD __stdcall GetPriority() override { return 0; }
    void __stdcall PreLoad() override {}
    int __stdcall GetType() override { return 3; }
    DWORD __stdcall SetLOD(DWORD) override { return 0; }
    DWORD __stdcall GetLOD() override { return 0; }
    DWORD __stdcall GetLevelCount() override { return 1; }
    HRESULT __stdcall SetAutoGenFilterType(int) override { return 0; }
    int __stdcall GetAutoGenFilterType() override { return 0; }
    void __stdcall GenerateMipSubLevels() override {}

    HRESULT __stdcall GetLevelDesc(unsigned int level, SurfaceDesc *desc) override
    {
        emit("getdesc %s level=%u\n", name, level);
        memset(desc, 0, sizeof(*desc));
        desc->Width = W;
        desc->Height = H;
        return 0;
    }
};

struct FakeSprite : Sprite_42a0a0
{
    HRESULT __stdcall QueryInterface(void *, void **) override { return 0; }
    DWORD __stdcall AddRef() override { return 1; }
    DWORD __stdcall Release() override { return 0; }
    HRESULT __stdcall GetDevice(void **) override { return 0; }
    HRESULT __stdcall GetTransform(void *) override { return 0; }

    HRESULT __stdcall SetTransform(const void *m) override
    {
        const unsigned *u = (const unsigned *)m;
        emit("settransform m=");
        for (int i = 0; i < 16; i++)
            emit("%08x%s", u[i], i == 15 ? "\n" : ",");
        return 0;
    }

    HRESULT __stdcall SetWorldViewRH(const void *, const void *) override { return 0; }
    HRESULT __stdcall SetWorldViewLH(const void *, const void *) override { return 0; }
    HRESULT __stdcall Begin(DWORD) override { return 0; }

    HRESULT __stdcall Draw(void *tex, const void *rect, const void *, const void *, DWORD color) override
    {
        const int *r = (const int *)rect;
        const FakeTexture *t = (const FakeTexture *)tex;
        emit("draw tex=%s rect=%d,%d,%d,%d color=%08x\n", t->name, r[0], r[1], r[2], r[3], color);
        return 0;
    }
};

// ---- D3DXMatrixTransformation2D stub (same formula as the oracle hook)
extern "C" D3DXMATRIX *__stdcall D3DXMatrixTransformation2D(
    D3DXMATRIX *out, const void *scalingCenter, float scalingRotation,
    const void *scaling, const void *rotationCenter, float rotation, const void *translation)
{
    const float *sc = (const float *)scaling;
    const float *tr = (const float *)translation;
    emit("d3dx sc=%d sr=%08x scaling=%08x,%08x rc=%d rot=%08x trans=%08x,%08x\n",
         scalingCenter ? 1 : 0, fbits(scalingRotation), fbits(sc[0]), fbits(sc[1]),
         rotationCenter ? 1 : 0, fbits(rotation), fbits(tr[0]), fbits(tr[1]));
    float m[16];
    memset(m, 0, sizeof(m));
    m[0] = sc[0];
    m[5] = sc[1];
    m[10] = 1.0f;
    m[15] = 1.0f;
    if (!(rotation == 0.0f))
    {
        float sn = (float)sin((double)rotation);
        float cs = (float)cos((double)rotation);
        m[0] = sc[0] * cs;
        m[1] = sc[0] * sn;
        m[4] = -sc[1] * sn;
        m[5] = sc[1] * cs;
    }
    m[12] = tr[0] + m[12];
    m[13] = tr[1] + m[13];
    memcpy(out->m, m, sizeof(m));
    return out;
}

// ---- scenario environment
struct Image_42a0a0
{
    DWORD token;
    int left;
    int top;
    int right;
    int bottom;
    float scaleX;
    float scaleY;
    float centerX;
    float centerY;
    float x;
    float y;
    DWORD color;
    float angle;
    DWORD flags;
    Texture_42a0a0 *texture;
};

static FakeSprite g_sprite;
static FakeTexture g_tex0("t0", 64, 32);
static FakeTexture g_tex1("t1", 128, 64);
static FakeTexture g_tex2("t2", 16, 16);
static FakeTexture g_tex3("t3", 256, 128);
static FakeTexture *g_tex[4] = { &g_tex0, &g_tex1, &g_tex2, &g_tex3 };
static Texture_42a0a0 *g_bank_tex[8];
static Image_42a0a0 g_rec;

struct Scn
{
    const char *name;
    int sprite;
    int token_mode;
    int tex_sel;
    unsigned token;
    int bank_state;
    int bank_tex;
    unsigned texW, texH;
    int left, top, right, bottom;
    unsigned sx, sy, cx, cy, x, y;
    unsigned color, angle, flags;
    unsigned k94, k98;
};

static const Scn g_scn[] = {
    { "null-sprite", 0, 0, 0, 0, 0, 0, 64, 32, 0, 0, 0, 0,
      0x3f800000, 0x3f800000, 0, 0, 0, 0, 0, 0, 0, 0x3f800000, 0x3f800000 },
    { "direct-default", 1, 0, 0, 0, 0, 0, 64, 32, 0, 0, 0, 0,
      0x3f800000, 0x3f800000, 0, 0, 0x41200000, 0x41a00000, 0xffffffff, 0, 0,
      0x3f800000, 0x3f800000 },
    { "direct-flags1", 1, 0, 0, 0, 0, 0, 64, 32, 0, 0, 0, 0,
      0x40000000, 0x3f000000, 0, 0, 0x40a00000, 0x40e00000, 0x11223344, 0x3f000000, 1,
      0x3f800000, 0x3f800000 },
    { "flags2", 1, 0, 0, 0, 0, 0, 64, 32, 4, 2, 20, 12,
      0x3f400000, 0x3fc00000, 0x3fc00000, 0x40200000, 0x40400000, 0x40800000, 0x55667788,
      0xbfa00000, 2, 0x3f800000, 0x3f800000 },
    { "flags3", 1, 0, 0, 0, 0, 0, 64, 32, 1, 3, 17, 9,
      0x3fa00000, 0x40000000, 0x3f000000, 0xbf800000, 0x41200000, 0xc0800000, 0x01020304,
      0, 3, 0x3f800000, 0x3f800000 },
    { "flags4-zero-center", 1, 0, 0, 0, 0, 0, 64, 32, 0, 0, 0, 0,
      0x3fc00000, 0x3f400000, 0x3f800000, 0x3f800000, 0x40e00000, 0x41000000, 0x00ff00ff,
      0x3f800000, 4, 0x3f800000, 0x3f800000 },
    { "flags8-half-center", 1, 0, 0, 0, 0, 0, 64, 32, 2, 4, 14, 10,
      0x40000000, 0x3f800000, 0, 0, 0x3e800000, 0x3f000000, 0x0f0f0f0f, 0,
      8, 0x3f800000, 0x3f800000 },
    { "flags12-zero-wins", 1, 0, 0, 0, 0, 0, 64, 32, 0, 0, 2, 2,
      0x3f800000, 0x3f800000, 0x40000000, 0x40000000, 0x3f800000, 0x40000000, 0x80000001,
      0, 12, 0x3f800000, 0x3f800000 },
    { "width1", 1, 0, 0, 0, 0, 0, 64, 32, 5, 1, 6, 31,
      0x3f000000, 0x3e800000, 0, 0, 0x40000000, 0x40400000, 0x7fffffff, 0, 0,
      0x3f800000, 0x3f800000 },
    { "top-only", 1, 0, 0, 0, 0, 0, 64, 32, 0, 3, 0, 0,
      0x3f800000, 0x3f800000, 0, 0, 0, 0, 0xdeadbeef, 0, 2,
      0x3f800000, 0x3f800000 },
    { "bottom-only", 1, 0, 0, 0, 0, 0, 64, 32, 0, 0, 0, 5,
      0x3fc00000, 0x3f000000, 0x3f800000, 0x40000000, 0x40800000, 0x40c00000, 0x12345678,
      0, 0, 0x3f800000, 0x3f800000 },
    { "token-ok", 1, 1, 1, (5u << 16) | 2u, 2, 1, 128, 64, 0, 0, 0, 0,
      0x3f800000, 0x3f800000, 0, 0, 0, 0, 0xaabbccdd, 0, 0,
      0x3f800000, 0x3f800000 },
    { "token-state-not2", 1, 1, 1, (5u << 16) | 2u, 1, 1, 128, 64, 0, 0, 0, 0,
      0x3f800000, 0x3f800000, 0, 0, 0, 0, 0, 0, 0, 0x3f800000, 0x3f800000 },
    { "token-bank-high", 1, 1, 1, (75u << 16) | 2u, 2, 1, 128, 64, 0, 0, 0, 0,
      0x3f800000, 0x3f800000, 0, 0, 0, 0, 0, 0, 0, 0x3f800000, 0x3f800000 },
    { "token-null-tex", 1, 1, 1, (7u << 16) | 1u, 2, 0, 128, 64, 0, 0, 0, 0,
      0x3f800000, 0x3f800000, 0, 0, 0, 0, 0, 0, 0, 0x3f800000, 0x3f800000 },
    { "token-max-bank", 1, 1, 2, (74u << 16) | 0u, 2, 1, 16, 16, 0, 0, 0, 0,
      0x3f800000, 0x3f800000, 0, 0, 0x41000000, 0x41000000, 0xcafebabe, 0, 8,
      0x3f800000, 0x3f800000 },
    { "screen-scale", 1, 0, 0, 0, 0, 0, 64, 32, 3, 5, 20, 15,
      0x40000000, 0x40400000, 0x3f800000, 0x40000000, 0x41200000, 0x41a00000, 0x0badf00d,
      0x3e800000, 3, 0x3fc00000, 0x3f400000 },
    { "zero-scale", 1, 0, 0, 0, 0, 0, 64, 32, 0, 0, 0, 0,
      0, 0, 0, 0, 0x3f800000, 0x40000000, 0x11111111, 0, 0,
      0x3f800000, 0x3f800000 },
    { "wrap-crop", 1, 0, 0, 0, 0, 0, 64, 32, 2147483645, 2147483647, (-2147483647 - 1), -2147483647,
      0x3f800000, 0x3f800000, 0, 0, 0, 0, 0x12345678, 0, 8,
      0x3f800000, 0x3f800000 },
    { "wrap-width", 1, 0, 0, 0, 0, 0, 64, 32, (-2147483647 - 1), 0, 1, (-2147483647 - 1),
      0x3f800000, 0x3f800000, 0, 0, 0, 0, 0x12345678, 0, 8,
      0x3f800000, 0x3f800000 },
    { "big-rect", 1, 0, 0, 0, 0, 0, 64, 32, -5, -3, 70, 40,
      0x3f800000, 0x3f800000, 0, 0, 0, 0, 0x22222222, 0, 8,
      0x3f800000, 0x3f800000 },
};

static void run_scn(const Scn *s)
{
    memset(&g_rec, 0, sizeof(g_rec));
    memset(g_956d88, 0, sizeof(g_956d88));
    memset(g_bank_tex, 0, sizeof(g_bank_tex));
    g_95b218 = s->sprite ? &g_sprite : 0;
    g_740c94 = u2f(s->k94);
    g_740c98 = u2f(s->k98);
    for (int i = 0; i < 4; i++)
    {
        g_tex[i]->W = s->texW;
        g_tex[i]->H = s->texH;
    }
    g_rec.left = s->left;
    g_rec.top = s->top;
    g_rec.right = s->right;
    g_rec.bottom = s->bottom;
    g_rec.scaleX = u2f(s->sx);
    g_rec.scaleY = u2f(s->sy);
    g_rec.centerX = u2f(s->cx);
    g_rec.centerY = u2f(s->cy);
    g_rec.x = u2f(s->x);
    g_rec.y = u2f(s->y);
    g_rec.color = s->color;
    g_rec.angle = u2f(s->angle);
    g_rec.flags = s->flags;
    if (s->token_mode)
    {
        g_rec.token = s->token;
        unsigned bank = (s->token >> 16) & 0xffffu;
        if (bank < 75)
        {
            g_956d88[bank].state = s->bank_state;
            if (s->bank_tex)
                g_bank_tex[s->token & 0xffffu] = g_tex[s->tex_sel];
            g_956d88[bank].textures = g_bank_tex;
        }
        g_rec.texture = 0;
    }
    else
    {
        g_rec.texture = g_tex[s->tex_sel];
    }
    emit("case %s\n", s->name);
    FUN_42a0a0(&g_rec);
}

int main(void)
{
    unsigned int oldcw;
    _controlfp_s(&oldcw, _PC_24, _MCW_PC);
    for (size_t i = 0; i < sizeof(g_scn) / sizeof(g_scn[0]); i++)
        run_scn(&g_scn[i]);
    fwrite(g_out, 1, g_outlen, stdout);
    return 0;
}
