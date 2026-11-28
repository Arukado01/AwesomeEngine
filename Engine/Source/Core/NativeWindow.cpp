#include "Core/NativeWindow.h"

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN // evita cabeceras de Windows innecesarias
#endif
#ifndef NOMINMAX
#define NOMINMAX // evita macros min/max que rompen std::min y std::max
#endif
#include <windows.h>

bool NativeWindow::CanMaximize() { return true; }

bool NativeWindow::IsMaximized(const sf::WindowBase &window) {
  return window.isOpen() && IsZoomed(window.getNativeHandle()) != FALSE;
}

void NativeWindow::SetMaximized(sf::WindowBase &window, bool maximized) {
  if (window.isOpen() && IsMaximized(window) != maximized) {
    ShowWindow(window.getNativeHandle(), maximized ? SW_MAXIMIZE : SW_RESTORE);
  }
}

#else

bool NativeWindow::CanMaximize() { return false; }

bool NativeWindow::IsMaximized(const sf::WindowBase &) { return false; }

void NativeWindow::SetMaximized(sf::WindowBase &, bool) {}

#endif
