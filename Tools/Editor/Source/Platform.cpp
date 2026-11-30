#include "Platform.h"

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN // evita cabeceras de Windows innecesarias
#endif
#ifndef NOMINMAX
#define NOMINMAX // evita macros min/max que rompen std::min y std::max
#endif
#include <windows.h>

#include <shellapi.h>

#include <string>

namespace AeEditor::Platform {
  std::optional<std::filesystem::path> Environment(const char *name) {
    const std::wstring wide(name, name + std::char_traits<char>::length(name)); // los nombres de variable son ASCII
    const DWORD needed = GetEnvironmentVariableW(wide.c_str(), nullptr, 0); // tamaño con el terminador; 0 si no existe
    if (needed == 0) {
      return std::nullopt;
    }
    std::wstring value(needed, L'\0');
    const DWORD written = GetEnvironmentVariableW(wide.c_str(), value.data(), needed);
    if (written >= needed) {
      return std::nullopt; // la variable cambió entre las dos llamadas: se trata como ausente
    }
    value.resize(written);
    return std::filesystem::path(value);
  }

  std::filesystem::path ExecutableDirectory() {
    std::wstring buffer(MAX_PATH, L'\0');
    while (true) {
      const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
      if (length == 0) {
        return {};
      }
      if (length < buffer.size()) {
        buffer.resize(length);
        return std::filesystem::path(buffer).parent_path();
      }
      buffer.resize(buffer.size() * 2); // ruta más larga que el búfer: se repite con el doble
    }
  }

  bool OpenFolder(const std::filesystem::path &folder) {
    // ShellExecute devuelve un valor mayor que 32 cuando lanzó la acción.
    return reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32;
  }

  bool IsMaximized(void *nativeWindow) { return nativeWindow != nullptr && IsZoomed(static_cast<HWND>(nativeWindow)) != 0; }

  bool IsMinimized(void *nativeWindow) { return nativeWindow != nullptr && IsIconic(static_cast<HWND>(nativeWindow)) != 0; }

  void Maximize(void *nativeWindow) {
    if (nativeWindow != nullptr) {
      ShowWindow(static_cast<HWND>(nativeWindow), SW_MAXIMIZE);
    }
  }
} // namespace AeEditor::Platform

#else

#include <cstdlib>
#include <system_error>

namespace AeEditor::Platform {
  std::optional<std::filesystem::path> Environment(const char *name) {
    const char *value = std::getenv(name);
    if (value == nullptr) {
      return std::nullopt;
    }
    return std::filesystem::path(value);
  }

  std::filesystem::path ExecutableDirectory() {
    std::error_code ec;
    const std::filesystem::path self = std::filesystem::read_symlink("/proc/self/exe", ec); // Linux; en macOS no existe
    return ec ? std::filesystem::path() : self.parent_path();
  }

  bool OpenFolder(const std::filesystem::path &) { return false; } // sin validar fuera de Windows (H-08)

  bool IsMaximized(void *) { return false; }

  bool IsMinimized(void *) { return false; }

  void Maximize(void *) {}
} // namespace AeEditor::Platform

#endif
