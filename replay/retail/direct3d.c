// C, so that d3d8.h declares the vtables as structs and the compiler
// checks every replacement against the method it replaces.

#include "replay/retail/direct3d.h"

#include "replay/harness/draw_dump.h"
#include "replay/retail/iat.h"

#include <emmintrin.h>
#include <stdio.h>
#include <string.h>

typedef IDirect3D8 *(WINAPI *M_CREATE_FN)(UINT sdk_version);
typedef HANDLE(WINAPI *M_CREATE_MUTEX_A_FN)(
    LPSECURITY_ATTRIBUTES, BOOL, LPCSTR);

// Holds the hooks; the hooked methods take no context. The vtables are
// Wine's, shared by every object of their interface.
static struct {
    M_CREATE_FN create;
    M_CREATE_MUTEX_A_FN create_mutex_a;
    void (*present)(IDirect3DDevice8 *device);
    bool draw;
    bool present_to_screen;
    WNDPROC real_wndproc;
    IDirect3DDevice8 *copy_device;
    IDirect3DSurface8 *copy_surface;
    UINT copy_width;
    UINT copy_height;
    D3DFORMAT copy_format;
    // Holds the transforms and vertex format the device draws with, and
    // the file and count of the draws being dumped.
    D3DMATRIX world;
    D3DMATRIX view;
    D3DMATRIX projection;
    DWORD fvf;
    FILE *dump;
    int32_t dumped;
    HRESULT(STDMETHODCALLTYPE *create_device)(
        IDirect3D8 *, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *,
        IDirect3DDevice8 **);
    HRESULT(STDMETHODCALLTYPE *real_present)(
        IDirect3DDevice8 *, const RECT *, const RECT *, HWND, const RGNDATA *);
    HRESULT(STDMETHODCALLTYPE *real_clear)(
        IDirect3DDevice8 *, DWORD, const D3DRECT *, DWORD, D3DCOLOR, float,
        DWORD);
    HRESULT(STDMETHODCALLTYPE *real_set_texture)(
        IDirect3DDevice8 *, DWORD, IDirect3DBaseTexture8 *);
    HRESULT(STDMETHODCALLTYPE *real_set_transform)(
        IDirect3DDevice8 *, D3DTRANSFORMSTATETYPE, const D3DMATRIX *);
    HRESULT(STDMETHODCALLTYPE *real_set_vertex_shader)(
        IDirect3DDevice8 *, DWORD);
    HRESULT(STDMETHODCALLTYPE *real_draw_primitive)(
        IDirect3DDevice8 *, D3DPRIMITIVETYPE, UINT, UINT);
    HRESULT(STDMETHODCALLTYPE *real_draw_indexed_primitive)(
        IDirect3DDevice8 *, D3DPRIMITIVETYPE, UINT, UINT, UINT, UINT);
    HRESULT(STDMETHODCALLTYPE *real_draw_primitive_up)(
        IDirect3DDevice8 *, D3DPRIMITIVETYPE, UINT, const void *, UINT);
    HRESULT(STDMETHODCALLTYPE *real_draw_indexed_primitive_up)(
        IDirect3DDevice8 *, D3DPRIMITIVETYPE, UINT, UINT, UINT, const void *,
        D3DFORMAT, const void *, UINT);
} m_Direct3d;

static HRESULT STDMETHODCALLTYPE M_Present(
    IDirect3DDevice8 *const device, const RECT *const src,
    const RECT *const dst, const HWND window, const RGNDATA *const dirty)
{
    m_Direct3d.present(device);
    return (m_Direct3d.draw && m_Direct3d.present_to_screen)
        ? m_Direct3d.real_present(device, src, dst, window, dirty)
        : D3D_OK;
}

static HRESULT STDMETHODCALLTYPE M_Clear(
    IDirect3DDevice8 *device, DWORD count, const D3DRECT *rects, DWORD flags,
    D3DCOLOR color, float z, DWORD stencil)
{
    return m_Direct3d.draw
        ? m_Direct3d.real_clear(device, count, rects, flags, color, z, stencil)
        : D3D_OK;
}

static HRESULT STDMETHODCALLTYPE M_SetTexture(
    IDirect3DDevice8 *const device, const DWORD stage,
    IDirect3DBaseTexture8 *const texture)
{
    return m_Direct3d.draw //
        ? m_Direct3d.real_set_texture(device, stage, texture)
        : D3D_OK;
}

static HRESULT STDMETHODCALLTYPE M_SetTransform(
    IDirect3DDevice8 *const device, const D3DTRANSFORMSTATETYPE state,
    const D3DMATRIX *const matrix)
{
    if (matrix != nullptr) {
        if (state == D3DTS_WORLD) {
            m_Direct3d.world = *matrix;
        } else if (state == D3DTS_VIEW) {
            m_Direct3d.view = *matrix;
        } else if (state == D3DTS_PROJECTION) {
            m_Direct3d.projection = *matrix;
        }
    }
    return m_Direct3d.real_set_transform(device, state, matrix);
}

static HRESULT STDMETHODCALLTYPE
M_SetVertexShader(IDirect3DDevice8 *const device, const DWORD handle)
{
    m_Direct3d.fvf = handle;
    return m_Direct3d.real_set_vertex_shader(device, handle);
}

// Returns how many vertices count primitives of type take.
static UINT M_VertexCount(const D3DPRIMITIVETYPE type, const UINT count)
{
    switch (type) {
    case D3DPT_POINTLIST:
        return count;
    case D3DPT_LINELIST:
        return count * 2;
    case D3DPT_LINESTRIP:
        return count + 1;
    case D3DPT_TRIANGLELIST:
        return count * 3;
    case D3DPT_TRIANGLESTRIP:
    case D3DPT_TRIANGLEFAN:
        return count + 2;
    default:
        return 0;
    }
}

// Writes the texture factor and the first texture stage's color and
// alpha operations, which show the color of a draw whose vertices have
// none.
static void M_DumpStage(FILE *const file, IDirect3DDevice8 *const device)
{
    IDirect3DDevice8Vtbl *const vtbl = device->lpVtbl;
    DWORD factor = 0;
    DWORD color[3] = {};
    DWORD alpha[3] = {};
    vtbl->GetRenderState(device, D3DRS_TEXTUREFACTOR, &factor);
    vtbl->GetTextureStageState(device, 0, D3DTSS_COLOROP, &color[0]);
    vtbl->GetTextureStageState(device, 0, D3DTSS_COLORARG1, &color[1]);
    vtbl->GetTextureStageState(device, 0, D3DTSS_COLORARG2, &color[2]);
    vtbl->GetTextureStageState(device, 0, D3DTSS_ALPHAOP, &alpha[0]);
    vtbl->GetTextureStageState(device, 0, D3DTSS_ALPHAARG1, &alpha[1]);
    vtbl->GetTextureStageState(device, 0, D3DTSS_ALPHAARG2, &alpha[2]);
    DrawDump_Stage(
        file, factor, color[0], color[1], color[2], alpha[0], alpha[1],
        alpha[2]);
}

// Writes a draw with its transforms and texture stage, and the vertices
// of data when it is not nullptr: positions and the first texture
// coordinates of the vertex format.
static void M_Dump(
    IDirect3DDevice8 *const device, const D3DPRIMITIVETYPE type,
    const UINT count, const void *const data, const UINT stride)
{
    FILE *const file = m_Direct3d.dump;
    if (file == nullptr) {
        return;
    }
    const DWORD position = m_Direct3d.fvf & D3DFVF_POSITION_MASK;
    DrawDump_Draw(
        file, m_Direct3d.dumped++, position == D3DFVF_XYZRHW,
        &m_Direct3d.world._11, &m_Direct3d.view._11,
        &m_Direct3d.projection._11);
    M_DumpStage(file, device);
    if (data == nullptr) {
        return;
    }
    size_t uv_offset = position == D3DFVF_XYZRHW ? 16 : 12;
    const bool diffuse = (m_Direct3d.fvf & D3DFVF_DIFFUSE) != 0;
    const size_t color_offset = uv_offset;
    if (diffuse) {
        uv_offset += 4;
    }
    if ((m_Direct3d.fvf & D3DFVF_SPECULAR) != 0) {
        uv_offset += 4;
    }
    const bool textured = (m_Direct3d.fvf & D3DFVF_TEXCOUNT_MASK) != 0;
    const UINT vertices = M_VertexCount(type, count);
    for (UINT i = 0; i < vertices; i++) {
        const uint8_t *const vertex =
            (const uint8_t *)data + (size_t)i * stride;
        float xyz[3] = {};
        float uv[2] = {};
        uint32_t color = 0xffffffffu;
        memcpy(xyz, vertex, sizeof(xyz));
        if (diffuse) {
            memcpy(&color, vertex + color_offset, sizeof(color));
        }
        if (textured) {
            memcpy(uv, vertex + uv_offset, sizeof(uv));
        }
        DrawDump_Vertex(file, xyz[0], xyz[1], xyz[2], uv[0], uv[1], color);
    }
}

static HRESULT STDMETHODCALLTYPE M_DrawPrimitive(
    IDirect3DDevice8 *device, D3DPRIMITIVETYPE type, UINT start, UINT count)
{
    M_Dump(device, type, count, nullptr, 0);
    return m_Direct3d.draw
        ? m_Direct3d.real_draw_primitive(device, type, start, count)
        : D3D_OK;
}

static HRESULT STDMETHODCALLTYPE M_DrawIndexedPrimitive(
    IDirect3DDevice8 *device, D3DPRIMITIVETYPE type, UINT min_index,
    UINT vertices, UINT start, UINT count)
{
    M_Dump(device, type, count, nullptr, 0);
    return m_Direct3d.draw
        ? m_Direct3d.real_draw_indexed_primitive(
              device, type, min_index, vertices, start, count)
        : D3D_OK;
}

static HRESULT STDMETHODCALLTYPE M_DrawPrimitiveUP(
    IDirect3DDevice8 *device, D3DPRIMITIVETYPE type, UINT count,
    const void *data, UINT stride)
{
    M_Dump(device, type, count, data, stride);
    return m_Direct3d.draw
        ? m_Direct3d.real_draw_primitive_up(device, type, count, data, stride)
        : D3D_OK;
}

static HRESULT STDMETHODCALLTYPE M_DrawIndexedPrimitiveUP(
    IDirect3DDevice8 *device, D3DPRIMITIVETYPE type, UINT min_index,
    UINT vertices, UINT count, const void *indices, D3DFORMAT format,
    const void *data, UINT stride)
{
    M_Dump(device, type, count, nullptr, 0);
    return m_Direct3d.draw //
        ? m_Direct3d.real_draw_indexed_primitive_up(
              device, type, min_index, vertices, count, indices, format, data,
              stride)
        : D3D_OK;
}

static bool M_Unprotect(void *const vtbl, const SIZE_T size, DWORD *const old)
{
    return VirtualProtect(vtbl, size, PAGE_READWRITE, old);
}

static LRESULT CALLBACK M_KeepActiveWndProc(
    const HWND hwnd, const UINT msg, const WPARAM wparam, const LPARAM lparam)
{
    if ((msg == WM_ACTIVATEAPP && wparam == 0)
        || (msg == WM_ACTIVATE && LOWORD(wparam) == WA_INACTIVE)
        || msg == WM_KILLFOCUS) {
        return 0;
    }
    return CallWindowProcA(m_Direct3d.real_wndproc, hwnd, msg, wparam, lparam);
}

static void M_KeepWindowActive(const HWND window)
{
    if (window == nullptr || m_Direct3d.real_wndproc != nullptr) {
        return;
    }
    WNDPROC prev = (WNDPROC)(uintptr_t)SetWindowLongPtrA(
        window, GWLP_WNDPROC, (LONG_PTR)(uintptr_t)M_KeepActiveWndProc);
    if (prev != nullptr && prev != M_KeepActiveWndProc) {
        m_Direct3d.real_wndproc = prev;
        CallWindowProcA(prev, window, WM_ACTIVATEAPP, TRUE, 0);
        CallWindowProcA(prev, window, WM_ACTIVATE, WA_ACTIVE, 0);
    }
}

static HRESULT STDMETHODCALLTYPE M_CreateDevice(
    IDirect3D8 *const d3d, const UINT adapter, const D3DDEVTYPE type,
    const HWND window, const DWORD flags, D3DPRESENT_PARAMETERS *const params,
    IDirect3DDevice8 **const device)
{
    const HRESULT result = m_Direct3d.create_device(
        d3d, adapter, type, window, flags, params, device);
    if (FAILED(result) || *device == nullptr) {
        return result;
    }
    if (!m_Direct3d.present_to_screen) {
        M_KeepWindowActive(window);
    }
    const D3DMATRIX identity = {
        ._11 = 1.0f,
        ._22 = 1.0f,
        ._33 = 1.0f,
        ._44 = 1.0f,
    };
    m_Direct3d.world = identity;
    m_Direct3d.view = identity;
    m_Direct3d.projection = identity;
    IDirect3DDevice8Vtbl *const vtbl =
        (IDirect3DDevice8Vtbl *)(*device)->lpVtbl;
    DWORD old;
    if (vtbl->Present != M_Present && M_Unprotect(vtbl, sizeof(*vtbl), &old)) {
        m_Direct3d.real_present = vtbl->Present;
        m_Direct3d.real_clear = vtbl->Clear;
        m_Direct3d.real_set_texture = vtbl->SetTexture;
        m_Direct3d.real_set_transform = vtbl->SetTransform;
        m_Direct3d.real_set_vertex_shader = vtbl->SetVertexShader;
        m_Direct3d.real_draw_primitive = vtbl->DrawPrimitive;
        m_Direct3d.real_draw_indexed_primitive = vtbl->DrawIndexedPrimitive;
        m_Direct3d.real_draw_primitive_up = vtbl->DrawPrimitiveUP;
        m_Direct3d.real_draw_indexed_primitive_up =
            vtbl->DrawIndexedPrimitiveUP;
        vtbl->Present = M_Present;
        vtbl->Clear = M_Clear;
        vtbl->SetTexture = M_SetTexture;
        vtbl->SetTransform = M_SetTransform;
        vtbl->SetVertexShader = M_SetVertexShader;
        vtbl->DrawPrimitive = M_DrawPrimitive;
        vtbl->DrawIndexedPrimitive = M_DrawIndexedPrimitive;
        vtbl->DrawPrimitiveUP = M_DrawPrimitiveUP;
        vtbl->DrawIndexedPrimitiveUP = M_DrawIndexedPrimitiveUP;
        VirtualProtect(vtbl, sizeof(*vtbl), old, &old);
    }
    return result;
}

static IDirect3D8 *WINAPI M_Direct3DCreate8(const UINT sdk_version)
{
    IDirect3D8 *const d3d = m_Direct3d.create(sdk_version);
    if (d3d == nullptr) {
        return nullptr;
    }
    IDirect3D8Vtbl *const vtbl = (IDirect3D8Vtbl *)d3d->lpVtbl;
    DWORD old;
    if (vtbl->CreateDevice != M_CreateDevice
        && M_Unprotect(vtbl, sizeof(*vtbl), &old)) {
        m_Direct3d.create_device = vtbl->CreateDevice;
        vtbl->CreateDevice = M_CreateDevice;
        VirtualProtect(vtbl, sizeof(*vtbl), old, &old);
    }
    return d3d;
}

void Direct3d_SetDrawing(const bool draw)
{
    m_Direct3d.draw = draw;
}

void Direct3d_DumpDraws(FILE *const file)
{
    m_Direct3d.dump = file;
    m_Direct3d.dumped = 0;
}

void Direct3d_SetPresenting(const bool present)
{
    m_Direct3d.present_to_screen = present;
}

static HANDLE WINAPI M_CreateMutexA(
    LPSECURITY_ATTRIBUTES const attrs, const BOOL initial_owner,
    LPCSTR const name)
{
    if (name != nullptr && name[0] != '\0') {
        char unique[256];
        snprintf(
            unique, sizeof(unique), "%s_%lu", name,
            (unsigned long)GetCurrentProcessId());
        return m_Direct3d.create_mutex_a(attrs, initial_owner, unique);
    }
    return m_Direct3d.create_mutex_a(attrs, initial_owner, name);
}

bool Direct3d_Install(
    const HMODULE module, void (*const present)(IDirect3DDevice8 *device))
{
    m_Direct3d.present = present;
    m_Direct3d.draw = true;
    m_Direct3d.present_to_screen = true;
    uintptr_t original;
    if (Iat_Patch(
            module, "kernel32.dll", "CreateMutexA", (uintptr_t)M_CreateMutexA,
            &original)) {
        m_Direct3d.create_mutex_a = (M_CREATE_MUTEX_A_FN)original;
    }
    if (!Iat_Patch(
            module, "d3d8.dll", "Direct3DCreate8", (uintptr_t)M_Direct3DCreate8,
            &original)) {
        return false;
    }
    m_Direct3d.create = (M_CREATE_FN)original;
    return true;
}

static void M_ToRgba(
    const D3DFORMAT format, const uint8_t *const row, uint8_t *const out,
    const int32_t width)
{
    if (format == D3DFMT_R5G6B5) {
        for (int32_t x = 0; x < width; x++) {
            uint8_t *const pixel = &out[x * 4];
            uint16_t value;
            memcpy(&value, &row[x * 2], sizeof(value));
            const uint8_t r = (value >> 11) & 0x1f;
            const uint8_t g = (value >> 5) & 0x3f;
            const uint8_t b = value & 0x1f;
            pixel[0] = (uint8_t)(r << 3 | r >> 2);
            pixel[1] = (uint8_t)(g << 2 | g >> 4);
            pixel[2] = (uint8_t)(b << 3 | b >> 2);
            pixel[3] = 255;
        }
        return;
    }
    // Swaps blue and red and sets alpha in 4 pixels at a time, with the
    // same masks and shifts as the loop below on each 32-bit lane.
    const __m128i green = _mm_set1_epi32(0x0000ff00);
    const __m128i low = _mm_set1_epi32(0x000000ff);
    const __m128i alpha = _mm_set1_epi32((int32_t)0xff000000u);
    int32_t x = 0;
    for (; x + 4 <= width; x += 4) {
        const __m128i bgra = _mm_loadu_si128((const __m128i *)&row[x * 4]);
        const __m128i red = _mm_and_si128(_mm_srli_epi32(bgra, 16), low);
        const __m128i blue = _mm_slli_epi32(_mm_and_si128(bgra, low), 16);
        const __m128i rgba = _mm_or_si128(
            _mm_or_si128(_mm_and_si128(bgra, green), red),
            _mm_or_si128(blue, alpha));
        _mm_storeu_si128((__m128i *)&out[x * 4], rgba);
    }
    for (; x < width; x++) {
        uint32_t bgra = 0;
        memcpy(&bgra, &row[x * 4], sizeof(bgra));
        const uint32_t rgba = (bgra & 0x0000ff00u)
            | ((bgra & 0x00ff0000u) >> 16) | ((bgra & 0x000000ffu) << 16)
            | 0xff000000u;
        memcpy(&out[x * 4], &rgba, sizeof(rgba));
    }
}

static RESULT M_EnsureCopySurface(
    IDirect3DDevice8 *const device, const D3DSURFACE_DESC *const desc)
{
    if (m_Direct3d.copy_surface != nullptr && m_Direct3d.copy_device == device
        && m_Direct3d.copy_width == desc->Width
        && m_Direct3d.copy_height == desc->Height
        && m_Direct3d.copy_format == desc->Format) {
        return OK;
    }
    if (m_Direct3d.copy_surface != nullptr) {
        m_Direct3d.copy_surface->lpVtbl->Release(m_Direct3d.copy_surface);
        m_Direct3d.copy_surface = nullptr;
    }
    IDirect3DSurface8 *copy = nullptr;
    FAIL_IF(
        FAILED(device->lpVtbl->CreateImageSurface(
            device, desc->Width, desc->Height, desc->Format, &copy)),
        "cannot create a surface for the back buffer");
    m_Direct3d.copy_device = device;
    m_Direct3d.copy_surface = copy;
    m_Direct3d.copy_width = desc->Width;
    m_Direct3d.copy_height = desc->Height;
    m_Direct3d.copy_format = desc->Format;
    return OK;
}

static RESULT M_ReadSurface(
    IDirect3DDevice8 *const device, IDirect3DSurface8 *const back,
    IMAGE *const out)
{
    D3DSURFACE_DESC desc;
    FAIL_IF(
        FAILED(back->lpVtbl->GetDesc(back, &desc)),
        "cannot describe the back buffer");
    FAIL_IF(
        desc.Format != D3DFMT_X8R8G8B8 && desc.Format != D3DFMT_A8R8G8B8
            && desc.Format != D3DFMT_R5G6B5,
        "the back buffer has format %d", (int)desc.Format);
    const int32_t width = (int32_t)desc.Width;
    const int32_t height = (int32_t)desc.Height;
    FAIL_IF(
        out->pixels != nullptr
            && (out->width != width || out->height != height),
        "the back buffer is %dx%d, not %dx%d", width, height, out->width,
        out->height);
    MUST(M_EnsureCopySurface(device, &desc));
    IDirect3DSurface8 *const copy = m_Direct3d.copy_surface;
    RESULT result = OK;
    D3DLOCKED_RECT locked;
    if (FAILED(device->lpVtbl->CopyRects(
            device, back, nullptr, 0, copy, nullptr))) {
        result = FAIL("cannot copy the back buffer");
    } else if (
        FAILED(
            copy->lpVtbl->LockRect(copy, &locked, nullptr, D3DLOCK_READONLY))) {
        result = FAIL("cannot lock the back buffer's copy");
    } else {
        if (out->pixels == nullptr) {
            *out = Image_Create(width, height, &g_HeapAllocator);
        }
        for (int32_t y = 0; y < out->height; y++) {
            M_ToRgba(
                desc.Format, (const uint8_t *)locked.pBits + y * locked.Pitch,
                &out->pixels[(size_t)y * (size_t)out->width * 4], out->width);
        }
        copy->lpVtbl->UnlockRect(copy);
    }
    return result;
}

RESULT Direct3d_ReadBackBuffer(IDirect3DDevice8 *const device, IMAGE *const out)
{
    IDirect3DSurface8 *back;
    FAIL_IF(
        FAILED(device->lpVtbl->GetBackBuffer(
            device, 0, D3DBACKBUFFER_TYPE_MONO, &back)),
        "cannot get the back buffer");
    const RESULT result = M_ReadSurface(device, back, out);
    back->lpVtbl->Release(back);
    return result;
}
