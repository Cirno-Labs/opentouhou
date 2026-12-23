// C, so that d3d9.h declares the vtables as structs and the compiler
// checks every replacement against the method it replaces.

#include "replay/retail/direct3d9.h"

#include "replay/retail/fvf_dump.h"
#include "replay/retail/iat.h"
#include "replay/retail/pixels.h"
#include "replay/retail/window.h"

#include <d3d9.h>

static_assert((int)PIXELS_A8R8G8B8 == D3DFMT_A8R8G8B8);
static_assert((int)PIXELS_X8R8G8B8 == D3DFMT_X8R8G8B8);
static_assert((int)PIXELS_R5G6B5 == D3DFMT_R5G6B5);

typedef IDirect3D9 *(WINAPI *M_CREATE_FN)(UINT sdk_version);

// Holds the hooks; the hooked methods take no context. The vtables are
// shared by every object of their interface.
static struct {
    M_CREATE_FN create;
    void (*present)(IDirect3DDevice9 *device);
    bool draw;
    bool present_to_screen;
    IDirect3DDevice9 *copy_device;
    IDirect3DSurface9 *copy_surface;
    UINT copy_width;
    UINT copy_height;
    D3DFORMAT copy_format;
    // The file and count of the draws being dumped.
    FILE *dump;
    int32_t dumped;
    HRESULT(STDMETHODCALLTYPE *create_device)(
        IDirect3D9 *, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *,
        IDirect3DDevice9 **);
    HRESULT(STDMETHODCALLTYPE *real_present)(
        IDirect3DDevice9 *, const RECT *, const RECT *, HWND, const RGNDATA *);
    HRESULT(STDMETHODCALLTYPE *real_clear)(
        IDirect3DDevice9 *, DWORD, const D3DRECT *, DWORD, D3DCOLOR, float,
        DWORD);
    HRESULT(STDMETHODCALLTYPE *real_draw_primitive)(
        IDirect3DDevice9 *, D3DPRIMITIVETYPE, UINT, UINT);
    HRESULT(STDMETHODCALLTYPE *real_draw_indexed_primitive)(
        IDirect3DDevice9 *, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);
    HRESULT(STDMETHODCALLTYPE *real_draw_primitive_up)(
        IDirect3DDevice9 *, D3DPRIMITIVETYPE, UINT, const void *, UINT);
    HRESULT(STDMETHODCALLTYPE *real_draw_indexed_primitive_up)(
        IDirect3DDevice9 *, D3DPRIMITIVETYPE, UINT, UINT, UINT, const void *,
        D3DFORMAT, const void *, UINT);
} m_Direct3d9;

static HRESULT STDMETHODCALLTYPE M_Present(
    IDirect3DDevice9 *const device, const RECT *const src,
    const RECT *const dst, const HWND window, const RGNDATA *const dirty)
{
    m_Direct3d9.present(device);
    return (m_Direct3d9.draw && m_Direct3d9.present_to_screen)
        ? m_Direct3d9.real_present(device, src, dst, window, dirty)
        : D3D_OK;
}

static HRESULT STDMETHODCALLTYPE M_Clear(
    IDirect3DDevice9 *const device, const DWORD count,
    const D3DRECT *const rects, const DWORD flags, const D3DCOLOR color,
    const float z, const DWORD stencil)
{
    return m_Direct3d9.draw
        ? m_Direct3d9.real_clear(device, count, rects, flags, color, z, stencil)
        : D3D_OK;
}

// Reads the vertex format, the transforms, the texture factor and the first
// texture stage's color and alpha operations into state, its matrices into
// matrices: world, view, projection and the first stage's texture.
static void M_ReadState(
    IDirect3DDevice9 *const device, D3DMATRIX matrices[4],
    FVF_DUMP_STATE *const state)
{
    IDirect3DDevice9Vtbl *const vtbl = device->lpVtbl;
    DWORD fvf = 0;
    DWORD factor = 0;
    DWORD color[3] = {};
    DWORD alpha[3] = {};
    DWORD texture_flags = D3DTTFF_DISABLE;
    vtbl->GetFVF(device, &fvf);
    vtbl->GetTransform(device, D3DTS_WORLD, &matrices[0]);
    vtbl->GetTransform(device, D3DTS_VIEW, &matrices[1]);
    vtbl->GetTransform(device, D3DTS_PROJECTION, &matrices[2]);
    vtbl->GetTransform(device, D3DTS_TEXTURE0, &matrices[3]);
    vtbl->GetTextureStageState(
        device, 0, D3DTSS_TEXTURETRANSFORMFLAGS, &texture_flags);
    vtbl->GetRenderState(device, D3DRS_TEXTUREFACTOR, &factor);
    vtbl->GetTextureStageState(device, 0, D3DTSS_COLOROP, &color[0]);
    vtbl->GetTextureStageState(device, 0, D3DTSS_COLORARG1, &color[1]);
    vtbl->GetTextureStageState(device, 0, D3DTSS_COLORARG2, &color[2]);
    vtbl->GetTextureStageState(device, 0, D3DTSS_ALPHAOP, &alpha[0]);
    vtbl->GetTextureStageState(device, 0, D3DTSS_ALPHAARG1, &alpha[1]);
    vtbl->GetTextureStageState(device, 0, D3DTSS_ALPHAARG2, &alpha[2]);
    state->fvf = fvf;
    state->world = &matrices[0]._11;
    state->view = &matrices[1]._11;
    state->projection = &matrices[2]._11;
    state->texture =
        texture_flags == D3DTTFF_COUNT2 ? &matrices[3]._11 : nullptr;
    state->factor = factor;
    for (int32_t i = 0; i < 3; i++) {
        state->color[i] = color[i];
        state->alpha[i] = alpha[i];
    }
}

// Writes a draw with the device's state, and the vertices of data when it
// is not nullptr.
static void M_Dump(
    IDirect3DDevice9 *const device, const D3DPRIMITIVETYPE type,
    const UINT count, const void *const data, const UINT stride)
{
    FILE *const file = m_Direct3d9.dump;
    if (file == nullptr) {
        return;
    }
    D3DMATRIX matrices[4] = {};
    FVF_DUMP_STATE state = {};
    M_ReadState(device, matrices, &state);
    FvfDump_Draw(file, m_Direct3d9.dumped++, &state, type, count, data, stride);
}

// Dumps a draw from the vertex buffer of stream 0, locked to read; one
// that does not lock dumps without its vertices.
static void M_DumpStream(
    IDirect3DDevice9 *const device, const D3DPRIMITIVETYPE type,
    const UINT start, const UINT count)
{
    if (m_Direct3d9.dump == nullptr) {
        return;
    }
    IDirect3DVertexBuffer9 *buffer = nullptr;
    UINT offset = 0;
    UINT stride = 0;
    void *data = nullptr;
    if (FAILED(device->lpVtbl->GetStreamSource(
            device, 0, &buffer, &offset, &stride))
        || buffer == nullptr) {
        M_Dump(device, type, count, nullptr, 0);
        return;
    }
    const UINT first = offset + start * stride;
    const UINT bytes = FvfDump_VertexCount(type, count) * stride;
    if (FAILED(buffer->lpVtbl->Lock(
            buffer, first, bytes, &data, D3DLOCK_READONLY))) {
        data = nullptr;
    }
    M_Dump(device, type, count, data, stride);
    if (data != nullptr) {
        buffer->lpVtbl->Unlock(buffer);
    }
    buffer->lpVtbl->Release(buffer);
}

static HRESULT STDMETHODCALLTYPE M_DrawPrimitive(
    IDirect3DDevice9 *const device, const D3DPRIMITIVETYPE type,
    const UINT start, const UINT count)
{
    M_DumpStream(device, type, start, count);
    return m_Direct3d9.draw
        ? m_Direct3d9.real_draw_primitive(device, type, start, count)
        : D3D_OK;
}

static HRESULT STDMETHODCALLTYPE M_DrawIndexedPrimitive(
    IDirect3DDevice9 *const device, const D3DPRIMITIVETYPE type, const INT base,
    const UINT min_index, const UINT vertices, const UINT start,
    const UINT count)
{
    M_Dump(device, type, count, nullptr, 0);
    return m_Direct3d9.draw
        ? m_Direct3d9.real_draw_indexed_primitive(
              device, type, base, min_index, vertices, start, count)
        : D3D_OK;
}

static HRESULT STDMETHODCALLTYPE M_DrawPrimitiveUP(
    IDirect3DDevice9 *const device, const D3DPRIMITIVETYPE type,
    const UINT count, const void *const data, const UINT stride)
{
    M_Dump(device, type, count, data, stride);
    return m_Direct3d9.draw
        ? m_Direct3d9.real_draw_primitive_up(device, type, count, data, stride)
        : D3D_OK;
}

static HRESULT STDMETHODCALLTYPE M_DrawIndexedPrimitiveUP(
    IDirect3DDevice9 *const device, const D3DPRIMITIVETYPE type,
    const UINT min_index, const UINT vertices, const UINT count,
    const void *const indices, const D3DFORMAT format, const void *const data,
    const UINT stride)
{
    M_Dump(device, type, count, nullptr, 0);
    return m_Direct3d9.draw //
        ? m_Direct3d9.real_draw_indexed_primitive_up(
              device, type, min_index, vertices, count, indices, format, data,
              stride)
        : D3D_OK;
}

static bool M_Unprotect(void *const vtbl, const SIZE_T size, DWORD *const old)
{
    return VirtualProtect(vtbl, size, PAGE_READWRITE, old);
}

static HRESULT STDMETHODCALLTYPE M_CreateDevice(
    IDirect3D9 *const d3d, const UINT adapter, const D3DDEVTYPE type,
    const HWND window, const DWORD flags, D3DPRESENT_PARAMETERS *const params,
    IDirect3DDevice9 **const device)
{
    const HRESULT result = m_Direct3d9.create_device(
        d3d, adapter, type, window, flags, params, device);
    if (FAILED(result) || *device == nullptr) {
        return result;
    }
    if (!m_Direct3d9.present_to_screen) {
        Window_KeepActive(window);
    }
    IDirect3DDevice9Vtbl *const vtbl =
        (IDirect3DDevice9Vtbl *)(*device)->lpVtbl;
    DWORD old;
    if (vtbl->Present != M_Present && M_Unprotect(vtbl, sizeof(*vtbl), &old)) {
        m_Direct3d9.real_present = vtbl->Present;
        m_Direct3d9.real_clear = vtbl->Clear;
        m_Direct3d9.real_draw_primitive = vtbl->DrawPrimitive;
        m_Direct3d9.real_draw_indexed_primitive = vtbl->DrawIndexedPrimitive;
        m_Direct3d9.real_draw_primitive_up = vtbl->DrawPrimitiveUP;
        m_Direct3d9.real_draw_indexed_primitive_up =
            vtbl->DrawIndexedPrimitiveUP;
        vtbl->Present = M_Present;
        vtbl->Clear = M_Clear;
        vtbl->DrawPrimitive = M_DrawPrimitive;
        vtbl->DrawIndexedPrimitive = M_DrawIndexedPrimitive;
        vtbl->DrawPrimitiveUP = M_DrawPrimitiveUP;
        vtbl->DrawIndexedPrimitiveUP = M_DrawIndexedPrimitiveUP;
        VirtualProtect(vtbl, sizeof(*vtbl), old, &old);
    }
    return result;
}

static IDirect3D9 *WINAPI M_Direct3DCreate9(const UINT sdk_version)
{
    IDirect3D9 *const d3d = m_Direct3d9.create(sdk_version);
    if (d3d == nullptr) {
        return nullptr;
    }
    IDirect3D9Vtbl *const vtbl = (IDirect3D9Vtbl *)d3d->lpVtbl;
    DWORD old;
    if (vtbl->CreateDevice != M_CreateDevice
        && M_Unprotect(vtbl, sizeof(*vtbl), &old)) {
        m_Direct3d9.create_device = vtbl->CreateDevice;
        vtbl->CreateDevice = M_CreateDevice;
        VirtualProtect(vtbl, sizeof(*vtbl), old, &old);
    }
    return d3d;
}

void Direct3d9_SetDrawing(const bool draw)
{
    m_Direct3d9.draw = draw;
}

void Direct3d9_DumpDraws(FILE *const file)
{
    m_Direct3d9.dump = file;
    m_Direct3d9.dumped = 0;
}

void Direct3d9_SetPresenting(const bool present)
{
    m_Direct3d9.present_to_screen = present;
}

bool Direct3d9_Install(
    const HMODULE module, void (*const present)(IDirect3DDevice9 *device))
{
    m_Direct3d9.present = present;
    m_Direct3d9.draw = true;
    m_Direct3d9.present_to_screen = true;
    uintptr_t original;
    if (!Iat_Patch(
            module, "d3d9.dll", "Direct3DCreate9", (uintptr_t)M_Direct3DCreate9,
            &original)) {
        return false;
    }
    m_Direct3d9.create = (M_CREATE_FN)original;
    return true;
}

static RESULT M_EnsureCopySurface(
    IDirect3DDevice9 *const device, const D3DSURFACE_DESC *const desc)
{
    if (m_Direct3d9.copy_surface != nullptr && m_Direct3d9.copy_device == device
        && m_Direct3d9.copy_width == desc->Width
        && m_Direct3d9.copy_height == desc->Height
        && m_Direct3d9.copy_format == desc->Format) {
        return OK;
    }
    if (m_Direct3d9.copy_surface != nullptr) {
        m_Direct3d9.copy_surface->lpVtbl->Release(m_Direct3d9.copy_surface);
        m_Direct3d9.copy_surface = nullptr;
    }
    IDirect3DSurface9 *copy = nullptr;
    FAIL_IF(
        FAILED(device->lpVtbl->CreateOffscreenPlainSurface(
            device, desc->Width, desc->Height, desc->Format, D3DPOOL_SYSTEMMEM,
            &copy, nullptr)),
        "cannot create a surface for the back buffer");
    m_Direct3d9.copy_device = device;
    m_Direct3d9.copy_surface = copy;
    m_Direct3d9.copy_width = desc->Width;
    m_Direct3d9.copy_height = desc->Height;
    m_Direct3d9.copy_format = desc->Format;
    return OK;
}

static RESULT M_ReadSurface(
    IDirect3DDevice9 *const device, IDirect3DSurface9 *const back,
    IMAGE *const out)
{
    D3DSURFACE_DESC desc;
    FAIL_IF(
        FAILED(back->lpVtbl->GetDesc(back, &desc)),
        "cannot describe the back buffer");
    const int32_t width = (int32_t)desc.Width;
    const int32_t height = (int32_t)desc.Height;
    MUST(Pixels_Check(desc.Format, width, height, out));
    MUST(M_EnsureCopySurface(device, &desc));
    IDirect3DSurface9 *const copy = m_Direct3d9.copy_surface;
    RESULT result = OK;
    D3DLOCKED_RECT locked;
    if (FAILED(device->lpVtbl->GetRenderTargetData(device, back, copy))) {
        result = FAIL("cannot copy the back buffer");
    } else if (
        FAILED(
            copy->lpVtbl->LockRect(copy, &locked, nullptr, D3DLOCK_READONLY))) {
        result = FAIL("cannot lock the back buffer's copy");
    } else {
        Pixels_ToImage(
            locked.pBits, locked.Pitch, (PIXELS_FORMAT)desc.Format, width,
            height, out);
        copy->lpVtbl->UnlockRect(copy);
    }
    return result;
}

RESULT Direct3d9_ReadBackBuffer(
    IDirect3DDevice9 *const device, IMAGE *const out)
{
    IDirect3DSurface9 *back;
    FAIL_IF(
        FAILED(device->lpVtbl->GetBackBuffer(
            device, 0, 0, D3DBACKBUFFER_TYPE_MONO, &back)),
        "cannot get the back buffer");
    const RESULT result = M_ReadSurface(device, back, out);
    back->lpVtbl->Release(back);
    return result;
}
