#include "replay/retail/window.h"

static WNDPROC m_RealWndProc;

static LRESULT CALLBACK M_KeepActiveWndProc(
    const HWND hwnd, const UINT msg, const WPARAM wparam, const LPARAM lparam)
{
    if ((msg == WM_ACTIVATEAPP && wparam == 0)
        || (msg == WM_ACTIVATE && LOWORD(wparam) == WA_INACTIVE)
        || msg == WM_KILLFOCUS) {
        return 0;
    }
    return CallWindowProcA(m_RealWndProc, hwnd, msg, wparam, lparam);
}

void Window_KeepActive(const HWND window)
{
    if (window == nullptr || m_RealWndProc != nullptr) {
        return;
    }
    WNDPROC prev = (WNDPROC)(uintptr_t)SetWindowLongPtrA(
        window, GWLP_WNDPROC, (LONG_PTR)(uintptr_t)M_KeepActiveWndProc);
    if (prev != nullptr && prev != M_KeepActiveWndProc) {
        m_RealWndProc = prev;
        CallWindowProcA(prev, window, WM_ACTIVATEAPP, TRUE, 0);
        CallWindowProcA(prev, window, WM_ACTIVATE, WA_ACTIVE, 0);
    }
}
