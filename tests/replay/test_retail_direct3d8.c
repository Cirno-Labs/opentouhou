#include "replay/retail/direct3d8.h"
#include "tests/replay/fakes/iat.h"
#include "tests/test.h"

typedef IDirect3D8 *(WINAPI *M_CREATE_FN)(UINT sdk_version);

static IDirect3D8Vtbl m_D3dVtable;
static IDirect3DDevice8Vtbl m_DeviceVtable;
static IDirect3D8 m_D3d;
static IDirect3DDevice8 m_Device;
static int32_t m_Binds;
static DWORD m_Stage;
static IDirect3DBaseTexture8 *m_Texture;

static HRESULT STDMETHODCALLTYPE M_SetTexture(
    IDirect3DDevice8 *const device, const DWORD stage,
    IDirect3DBaseTexture8 *const texture)
{
    m_Binds++;
    m_Stage = stage;
    m_Texture = texture;
    return D3DERR_INVALIDCALL;
}

static HRESULT STDMETHODCALLTYPE M_CreateDevice(
    IDirect3D8 *const d3d, const UINT adapter, const D3DDEVTYPE type,
    const HWND window, const DWORD flags, D3DPRESENT_PARAMETERS *const params,
    IDirect3DDevice8 **const device)
{
    *device = &m_Device;
    return D3D_OK;
}

static IDirect3D8 *WINAPI M_Create(const UINT sdk_version)
{
    return &m_D3d;
}

static void M_Present(IDirect3DDevice8 *const device)
{
}

static IDirect3DDevice8 *M_Open(void)
{
    memset(&m_D3dVtable, 0, sizeof(m_D3dVtable));
    memset(&m_DeviceVtable, 0, sizeof(m_DeviceVtable));
    m_D3dVtable.CreateDevice = M_CreateDevice;
    m_DeviceVtable.SetTexture = M_SetTexture;
    m_D3d.lpVtbl = &m_D3dVtable;
    m_Device.lpVtbl = &m_DeviceVtable;
    m_Binds = 0;
    m_Stage = 0;
    m_Texture = nullptr;
    g_IatOriginalCreate8 = (uintptr_t)M_Create;
    g_IatHookCreate8 = 0;
    if (!Direct3d8_Install(nullptr, M_Present)) {
        return nullptr;
    }
    const M_CREATE_FN create = (M_CREATE_FN)g_IatHookCreate8;
    IDirect3D8 *const d3d = create(D3D_SDK_VERSION);
    IDirect3DDevice8 *device = nullptr;
    d3d->lpVtbl->CreateDevice(
        d3d, 0, D3DDEVTYPE_HAL, nullptr, 0, nullptr, &device);
    return device;
}

TEST(texture_bindings_forward_arguments_and_errors_while_drawing)
{
    IDirect3DDevice8 *const device = M_Open();
    CHECK(device != nullptr);
    if (device == nullptr) {
        return;
    }
    IDirect3DBaseTexture8 *const texture =
        (IDirect3DBaseTexture8 *)(uintptr_t)0x1234;
    CHECK_EQ_INT(
        device->lpVtbl->SetTexture(device, 3, texture), D3DERR_INVALIDCALL);
    CHECK_EQ_INT(m_Binds, 1);
    CHECK_EQ_INT(m_Stage, 3);
    CHECK(m_Texture == texture);
}

TEST(skipped_texture_bindings_do_not_reach_the_device_and_resume)
{
    IDirect3DDevice8 *const device = M_Open();
    CHECK(device != nullptr);
    if (device == nullptr) {
        return;
    }
    Direct3d8_SetDrawing(false);
    CHECK_EQ_INT(
        device->lpVtbl->SetTexture(
            device, 0, (IDirect3DBaseTexture8 *)(uintptr_t)0x9c7a9c8a),
        D3D_OK);
    CHECK_EQ_INT(m_Binds, 0);
    Direct3d8_SetDrawing(true);
    CHECK_EQ_INT(
        device->lpVtbl->SetTexture(device, 1, nullptr), D3DERR_INVALIDCALL);
    CHECK_EQ_INT(m_Binds, 1);
    CHECK_EQ_INT(m_Stage, 1);
    CHECK(m_Texture == nullptr);
}
