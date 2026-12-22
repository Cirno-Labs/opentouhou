// C, so that d3d9.h declares the vtables as structs and the compiler
// checks every replacement against the method it replaces.

#include "replay/retail/direct3d9.h"

#include "replay/retail/iat.h"
#include "replay/retail/window.h"

#include <d3d9.h>

typedef IDirect3D9 *(WINAPI *M_CREATE_FN)(UINT sdk_version);

// Holds the hooks; the hooked methods take no context. The vtables are
// shared by every object of their interface.
static struct {
    M_CREATE_FN create;
    void (*present)(void);
    bool draw;
    bool present_to_screen;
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
    m_Direct3d9.present();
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

static HRESULT STDMETHODCALLTYPE M_DrawPrimitive(
    IDirect3DDevice9 *const device, const D3DPRIMITIVETYPE type,
    const UINT start, const UINT count)
{
    return m_Direct3d9.draw
        ? m_Direct3d9.real_draw_primitive(device, type, start, count)
        : D3D_OK;
}

static HRESULT STDMETHODCALLTYPE M_DrawIndexedPrimitive(
    IDirect3DDevice9 *const device, const D3DPRIMITIVETYPE type, const INT base,
    const UINT min_index, const UINT vertices, const UINT start,
    const UINT count)
{
    return m_Direct3d9.draw
        ? m_Direct3d9.real_draw_indexed_primitive(
              device, type, base, min_index, vertices, start, count)
        : D3D_OK;
}

static HRESULT STDMETHODCALLTYPE M_DrawPrimitiveUP(
    IDirect3DDevice9 *const device, const D3DPRIMITIVETYPE type,
    const UINT count, const void *const data, const UINT stride)
{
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

void Direct3d9_SetPresenting(const bool present)
{
    m_Direct3d9.present_to_screen = present;
}

bool Direct3d9_Install(const HMODULE module, void (*const present)(void))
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
