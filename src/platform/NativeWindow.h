#pragma once

namespace pointwave::platform
{
// Asks the OS to draw a window's native title bar dark or light.
// nativeHandle is ComponentPeer::getNativeHandle(). Does nothing where unsupported.
// captionArgb, if not 0, also colours the title bar itself (Windows 11; ignored before that).
void setDarkTitleBar (void* nativeHandle, bool dark, unsigned int captionArgb = 0);
} // namespace pointwave::platform
