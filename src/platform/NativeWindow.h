#pragma once

namespace pointwave::platform
{
// Asks the OS to draw a window's native title bar dark or light.
// nativeHandle is ComponentPeer::getNativeHandle(). Does nothing where unsupported.
void setDarkTitleBar (void* nativeHandle, bool dark);
} // namespace pointwave::platform
