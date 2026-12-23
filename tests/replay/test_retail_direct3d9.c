#include "replay/retail/direct3d9.h"
#include "tests/replay/fakes/iat.h"
#include "tests/test.h"
#include "tests/test_dir.h"

#include "core/base/memory.h"

#include <d3d9.h>
#include <string.h>

typedef IDirect3D9 *(WINAPI *M_CREATE_FN)(UINT sdk_version);

enum {
    M_WIDTH = 5,
    M_HEIGHT = 2,
    // Pads each row, as a driver may.
    M_PITCH = M_WIDTH * 4 + 12,
};

static IDirect3D9Vtbl m_D3dVtable;
static IDirect3DDevice9Vtbl m_DeviceVtable;
static IDirect3DSurface9Vtbl m_SurfaceVtable;
static IDirect3D9 m_D3d;
static IDirect3DDevice9 m_Device;
static IDirect3DSurface9 m_Back;
static IDirect3DSurface9 m_Copy;
static D3DFORMAT m_Format;
static uint8_t m_BackPixels[M_HEIGHT * M_PITCH];
static uint8_t m_CopyPixels[M_HEIGHT * M_PITCH];
static int32_t m_Copies;
static int32_t m_Presents;
static IDirect3DDevice9 *m_Presented;

static HRESULT STDMETHODCALLTYPE
M_GetDesc(IDirect3DSurface9 *const surface, D3DSURFACE_DESC *const desc)
{
    memset(desc, 0, sizeof(*desc));
    desc->Format = m_Format;
    desc->Width = M_WIDTH;
    desc->Height = M_HEIGHT;
    return D3D_OK;
}

static HRESULT STDMETHODCALLTYPE M_LockRect(
    IDirect3DSurface9 *const surface, D3DLOCKED_RECT *const locked,
    const RECT *const rect, const DWORD flags)
{
    if (surface != &m_Copy || (flags & D3DLOCK_READONLY) == 0) {
        return D3DERR_INVALIDCALL;
    }
    locked->Pitch = M_PITCH;
    locked->pBits = m_CopyPixels;
    return D3D_OK;
}

static HRESULT STDMETHODCALLTYPE M_UnlockRect(IDirect3DSurface9 *const surface)
{
    return D3D_OK;
}

static ULONG STDMETHODCALLTYPE M_Release(IDirect3DSurface9 *const surface)
{
    return 0;
}

static HRESULT STDMETHODCALLTYPE M_GetBackBuffer(
    IDirect3DDevice9 *const device, const UINT chain, const UINT index,
    const D3DBACKBUFFER_TYPE type, IDirect3DSurface9 **const back)
{
    *back = &m_Back;
    return D3D_OK;
}

static HRESULT STDMETHODCALLTYPE M_CreateOffscreenPlainSurface(
    IDirect3DDevice9 *const device, const UINT width, const UINT height,
    const D3DFORMAT format, const D3DPOOL pool,
    IDirect3DSurface9 **const surface, HANDLE *const shared)
{
    if (width != M_WIDTH || height != M_HEIGHT || format != m_Format
        || pool != D3DPOOL_SYSTEMMEM) {
        return D3DERR_INVALIDCALL;
    }
    m_Copies++;
    *surface = &m_Copy;
    return D3D_OK;
}

static HRESULT STDMETHODCALLTYPE M_GetRenderTargetData(
    IDirect3DDevice9 *const device, IDirect3DSurface9 *const target,
    IDirect3DSurface9 *const surface)
{
    if (target != &m_Back || surface != &m_Copy) {
        return D3DERR_INVALIDCALL;
    }
    memcpy(m_CopyPixels, m_BackPixels, sizeof(m_CopyPixels));
    return D3D_OK;
}

static HRESULT STDMETHODCALLTYPE M_RealPresent(
    IDirect3DDevice9 *const device, const RECT *const src,
    const RECT *const dst, const HWND window, const RGNDATA *const dirty)
{
    return D3D_OK;
}

static HRESULT STDMETHODCALLTYPE
M_GetFvf(IDirect3DDevice9 *const device, DWORD *const fvf)
{
    *fvf = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1;
    return D3D_OK;
}

static HRESULT STDMETHODCALLTYPE M_GetTransform(
    IDirect3DDevice9 *const device, const D3DTRANSFORMSTATETYPE state,
    D3DMATRIX *const matrix)
{
    memset(matrix, 0, sizeof(*matrix));
    return D3D_OK;
}

static HRESULT STDMETHODCALLTYPE M_GetRenderState(
    IDirect3DDevice9 *const device, const D3DRENDERSTATETYPE state,
    DWORD *const value)
{
    *value = state == D3DRS_TEXTUREFACTOR ? 0xe0ffffffu : 0;
    return D3D_OK;
}

// Returns each state's own value, so that the dump shows which it read.
static HRESULT STDMETHODCALLTYPE M_GetTextureStageState(
    IDirect3DDevice9 *const device, const DWORD stage,
    const D3DTEXTURESTAGESTATETYPE type, DWORD *const value)
{
    *value = (DWORD)type;
    return D3D_OK;
}

static HRESULT STDMETHODCALLTYPE M_RealDrawPrimitiveUp(
    IDirect3DDevice9 *const device, const D3DPRIMITIVETYPE type,
    const UINT count, const void *const data, const UINT stride)
{
    return D3D_OK;
}

static HRESULT STDMETHODCALLTYPE M_CreateDevice(
    IDirect3D9 *const d3d, const UINT adapter, const D3DDEVTYPE type,
    const HWND window, const DWORD flags, D3DPRESENT_PARAMETERS *const params,
    IDirect3DDevice9 **const device)
{
    *device = &m_Device;
    return D3D_OK;
}

static IDirect3D9 *WINAPI M_Create(const UINT sdk_version)
{
    return &m_D3d;
}

static void M_Present(IDirect3DDevice9 *const device)
{
    m_Presents++;
    m_Presented = device;
}

// Fills the back buffer with pixel x of row y as 0xXXRRGGBB with RR =
// 16 * y + x, GG = 0x80 + x, BB = 0x40 + y and XX = 0x11, which a reader
// must drop for full alpha.
static void M_FillBack(void)
{
    memset(m_BackPixels, 0xee, sizeof(m_BackPixels));
    for (int32_t y = 0; y < M_HEIGHT; y++) {
        for (int32_t x = 0; x < M_WIDTH; x++) {
            uint8_t *const pixel = &m_BackPixels[y * M_PITCH + x * 4];
            pixel[0] = (uint8_t)(0x40 + y);
            pixel[1] = (uint8_t)(0x80 + x);
            pixel[2] = (uint8_t)(16 * y + x);
            pixel[3] = 0x11;
        }
    }
}

static IDirect3DDevice9 *M_Open(void)
{
    memset(&m_D3dVtable, 0, sizeof(m_D3dVtable));
    memset(&m_DeviceVtable, 0, sizeof(m_DeviceVtable));
    memset(&m_SurfaceVtable, 0, sizeof(m_SurfaceVtable));
    m_D3dVtable.CreateDevice = M_CreateDevice;
    m_DeviceVtable.Present = M_RealPresent;
    m_DeviceVtable.GetBackBuffer = M_GetBackBuffer;
    m_DeviceVtable.CreateOffscreenPlainSurface = M_CreateOffscreenPlainSurface;
    m_DeviceVtable.GetRenderTargetData = M_GetRenderTargetData;
    m_DeviceVtable.GetFVF = M_GetFvf;
    m_DeviceVtable.GetTransform = M_GetTransform;
    m_DeviceVtable.GetRenderState = M_GetRenderState;
    m_DeviceVtable.GetTextureStageState = M_GetTextureStageState;
    m_DeviceVtable.DrawPrimitiveUP = M_RealDrawPrimitiveUp;
    m_SurfaceVtable.GetDesc = M_GetDesc;
    m_SurfaceVtable.LockRect = M_LockRect;
    m_SurfaceVtable.UnlockRect = M_UnlockRect;
    m_SurfaceVtable.Release = M_Release;
    m_D3d.lpVtbl = &m_D3dVtable;
    m_Device.lpVtbl = &m_DeviceVtable;
    m_Back.lpVtbl = &m_SurfaceVtable;
    m_Copy.lpVtbl = &m_SurfaceVtable;
    m_Format = D3DFMT_X8R8G8B8;
    m_Copies = 0;
    m_Presents = 0;
    m_Presented = nullptr;
    M_FillBack();
    g_IatOriginalCreate9 = (uintptr_t)M_Create;
    g_IatHookCreate9 = 0;
    if (!Direct3d9_Install(nullptr, M_Present)) {
        return nullptr;
    }
    const M_CREATE_FN create = (M_CREATE_FN)g_IatHookCreate9;
    IDirect3D9 *const d3d = create(D3D_SDK_VERSION);
    IDirect3DDevice9 *device = nullptr;
    d3d->lpVtbl->CreateDevice(
        d3d, 0, D3DDEVTYPE_HAL, nullptr, 0, nullptr, &device);
    return device;
}

static void M_CheckPixels(const IMAGE *const image)
{
    CHECK_EQ_INT(image->width, M_WIDTH);
    CHECK_EQ_INT(image->height, M_HEIGHT);
    for (int32_t y = 0; y < M_HEIGHT; y++) {
        for (int32_t x = 0; x < M_WIDTH; x++) {
            const uint8_t *const pixel =
                &image->pixels[(size_t)(y * M_WIDTH + x) * 4];
            CHECK_EQ_INT(pixel[0], 16 * y + x);
            CHECK_EQ_INT(pixel[1], 0x80 + x);
            CHECK_EQ_INT(pixel[2], 0x40 + y);
            CHECK_EQ_INT(pixel[3], 255);
        }
    }
}

TEST(present_passes_the_device_to_the_callback)
{
    IDirect3DDevice9 *const device = M_Open();
    CHECK(device != nullptr);
    if (device == nullptr) {
        return;
    }
    CHECK_EQ_INT(
        device->lpVtbl->Present(device, nullptr, nullptr, nullptr, nullptr),
        D3D_OK);
    CHECK_EQ_INT(m_Presents, 1);
    CHECK(m_Presented == device);
}

TEST(back_buffer_reads_as_rgba_with_full_alpha)
{
    IDirect3DDevice9 *const device = M_Open();
    CHECK(device != nullptr);
    if (device == nullptr) {
        return;
    }
    IMAGE image = {};
    CHECK(Result_Ignore(Direct3d9_ReadBackBuffer(device, &image)));
    M_CheckPixels(&image);
    Image_Free(&image);
}

TEST(back_buffer_reads_into_given_pixels_with_one_copy_surface)
{
    IDirect3DDevice9 *const device = M_Open();
    CHECK(device != nullptr);
    if (device == nullptr) {
        return;
    }
    m_Format = D3DFMT_A8R8G8B8;
    IMAGE image = Image_Create(M_WIDTH, M_HEIGHT, &g_HeapAllocator);
    uint8_t *const pixels = image.pixels;
    CHECK(Result_Ignore(Direct3d9_ReadBackBuffer(device, &image)));
    CHECK(Result_Ignore(Direct3d9_ReadBackBuffer(device, &image)));
    CHECK(image.pixels == pixels);
    CHECK_EQ_INT(m_Copies, 1);
    M_CheckPixels(&image);
    Image_Free(&image);
}

TEST(a_draw_primitive_up_dumps_its_state_and_vertices)
{
    IDirect3DDevice9 *const device = M_Open();
    CHECK(device != nullptr);
    if (device == nullptr) {
        return;
    }
    char *const dir = TestDir_Prepare("draw_primitive_up");
    char *const path = TestDir_Join(dir, "draws.txt");
    FILE *const file = fopen(path, "wb");
    CHECK(file != nullptr);
    const float xyzw[4] = { 1.0f, -2.0f, 0.5f, 1.0f };
    const uint32_t color = 0x80ff0000u;
    const float uv[2] = { 0.25f, 0.0f };
    uint8_t vertex[sizeof(xyzw) + sizeof(color) + sizeof(uv)] = {};
    memcpy(vertex, xyzw, sizeof(xyzw));
    memcpy(vertex + sizeof(xyzw), &color, sizeof(color));
    memcpy(vertex + sizeof(xyzw) + sizeof(color), uv, sizeof(uv));
    Direct3d9_DumpDraws(file);
    CHECK_EQ_INT(
        device->lpVtbl->DrawPrimitiveUP(
            device, D3DPT_POINTLIST, 1, vertex, sizeof(vertex)),
        D3D_OK);
    Direct3d9_DumpDraws(nullptr);
    fclose(file);
    char *const text = TestDir_Read(path);
    CHECK(text != nullptr);
    if (text != nullptr) {
        const char *const head = "draw 0 pretransformed 1\nworld ";
        CHECK(strncmp(text, head, strlen(head)) == 0);
        CHECK(
            strstr(text, "stage factor e0ffffff color 1 2 3 alpha 4 5 6\n")
            != nullptr);
        const char *const last = strstr(text, "\nvertex ");
        CHECK(last != nullptr);
        CHECK(
            last != nullptr
            && strcmp(
                   last + 1,
                   "vertex 3f800000 c0000000 3f000000 3e800000 00000000 "
                   "80ff0000\n")
                == 0);
    }
    Mem_Free(text);
    Mem_Free(path);
    Mem_Free(dir);
}
