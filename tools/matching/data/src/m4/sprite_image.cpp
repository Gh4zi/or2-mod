// flags: /O2 /Ob1 /GL /Gy /arch:SSE
// 0x42A0A0: draw one 2D image record through the global ID3DXSprite
// (g_95B218).  The record carries either a direct texture (+0x38) or a
// texture token (+0x00, bank = token >> 16, index = token & 0xffff) resolved
// through the streamed bank tables g_956D88 (state 2 = loaded).  The source
// rectangle defaults to the full texture, is expressed bottom-up in texture
// coordinates, and loses one texel on the right edge when wider than two
// pixels.  Flags bit 0/1 mirror X/Y (the transform uses the mirrored scale and
// shifts the translation by the rect extent), bit 2/3 choose zero or half-size
// rotation centre, and the resulting scale/translation are multiplied by the
// screen scale globals 0x740C94/0x740C98 before D3DXMatrixTransformation2D.
// The matrix is applied with ID3DXSprite::SetTransform and the image drawn
// with ID3DXSprite::Draw.
#include "matching.h"
#include "d3d9_min.h"

struct SurfaceDesc_42a0a0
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
    virtual HRESULT __stdcall GetLevelDesc(unsigned int, SurfaceDesc_42a0a0 *) = 0;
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

struct Image_42a0a0
{
    DWORD token;              // +0x00 bank << 16 | texture index
    int left;                 // +0x04
    int top;                  // +0x08
    int right;                // +0x0c
    int bottom;               // +0x10
    float scaleX;             // +0x14
    float scaleY;             // +0x18
    float centerX;            // +0x1c
    float centerY;            // +0x20
    float x;                  // +0x24
    float y;                  // +0x28
    DWORD color;              // +0x2c
    float angle;              // +0x30
    DWORD flags;              // +0x34
    Texture_42a0a0 *texture;  // +0x38
};

struct Bank_42a0a0
{
    int state;                  // +0x00
    int pad4;                   // +0x04
    Texture_42a0a0 **textures;  // +0x08
    char padc[0x2c - 0xc];
};

struct D3DXMATRIX_42a0a0
{
    float m[4][4];
};

extern Sprite_42a0a0 *g_95b218;
extern Bank_42a0a0 g_956d88[75];
extern const float g_619a34;
extern const float g_628064;
extern float g_740c94;
extern float g_740c98;

extern "C" D3DXMATRIX_42a0a0 *__stdcall D3DXMatrixTransformation2D(
    D3DXMATRIX_42a0a0 *, const void *, float, const void *, const void *, float, const void *);

void FUN_42a0a0(Image_42a0a0 *img)
{
    if (!g_95b218)
        return;
    Texture_42a0a0 *tex = img->texture;
    if (!tex)
    {
        int token = (int)img->token;
        int bank = (token >> 16) & 0xffff;
        if (bank < 0 || bank >= 0x4b)
            return;
        if (g_956d88[bank].state != 2)
            return;
        tex = g_956d88[bank].textures[token & 0xffff];
        if (!tex)
            return;
    }
    DWORD flags = img->flags;
    SurfaceDesc_42a0a0 desc;
    tex->GetLevelDesc(0, &desc);
    int left = img->left;
    int top = img->top;
    int right = img->right;
    int bottom = img->bottom;
    int e = flags ^ 2;
    if (left == 0 && right == 0)
        right = desc.Width;
    if (top == 0 && bottom == 0)
        bottom = desc.Height;
    int rectTop = desc.Height - bottom;
    int rectBottom = desc.Height - top;
    // The x86 SUB wraps before the signed crop test. Keep DEC and the
    // extents in the same 32-bit arithmetic, including across INT_MIN.
    if ((int)((unsigned)right - (unsigned)left) > 2)
        right = (int)((unsigned)right - 1u);
    int rect[4] = { left, rectTop, right, rectBottom };
    int rw = (int)((unsigned)right - (unsigned)left);
    int rh = (int)((unsigned)rectBottom - (unsigned)rectTop);
    float sx = img->scaleX;
    float sy = img->scaleY;
    if (e & 2)
        sy = -sy;
    if (e & 1)
        sx = -sx;
    float cx;
    float cy;
    if (flags & 4)
    {
        cx = g_619a34;
        cy = g_619a34;
    }
    else if (flags & 8)
    {
        cx = (float)rw * g_628064;
        cy = (float)rh * g_628064;
    }
    else
    {
        cx = img->centerX;
        cy = img->centerY;
    }
    float tx = img->x - cx * img->scaleX;
    float ty = img->y - cy * img->scaleY;
    if (e & 2)
        ty += (float)rh * img->scaleY;
    if (e & 1)
        tx = (float)rw * img->scaleX + tx;
    float scale[2] = { g_740c94 * sx, g_740c98 * sy };
    float trans[2] = { g_740c94 * tx, g_740c98 * ty };
    D3DXMATRIX_42a0a0 m;
    D3DXMatrixTransformation2D(&m, 0, 0.0f, scale, 0, img->angle, trans);
    g_95b218->SetTransform(&m);
    g_95b218->Draw(tex, rect, 0, 0, img->color);
}
