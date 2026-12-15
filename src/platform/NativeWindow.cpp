#include "platform/NativeWindow.h"

#if defined(_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <dwmapi.h>
 #pragma comment(lib, "dwmapi.lib")
#endif

namespace pointwave::platform
{
void setDarkTitleBar (void* nativeHandle, bool dark)
{
#if defined(_WIN32)
    if (nativeHandle == nullptr)
        return;

    auto hwnd = static_cast<HWND> (nativeHandle);
    const BOOL value = dark ? TRUE : FALSE;

    // DWMWA_USE_IMMERSIVE_DARK_MODE is 20 on Windows 10 20H1 and later, 19 before that.
    if (FAILED (DwmSetWindowAttribute (hwnd, 20, &value, sizeof (value))))
        DwmSetWindowAttribute (hwnd, 19, &value, sizeof (value));

    // Make the frame redraw now rather than at the next activation change.
    SetWindowPos (hwnd, nullptr, 0, 0, 0, 0,
                  SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
#else
    (void) nativeHandle;
    (void) dark;
#endif
}
} // namespace pointwave::platform
