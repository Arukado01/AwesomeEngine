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
#include <shlobj.h>
#include <shobjidl.h>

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

  std::filesystem::path DocumentsFolder() {
    PWSTR path = nullptr;
    std::filesystem::path folder;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, KF_FLAG_DEFAULT, nullptr, &path)) && path != nullptr) {
      folder = std::filesystem::path(path);
    }
    CoTaskMemFree(path);
    return folder;
  }

  std::optional<std::filesystem::path> PickFolder(void *owner, const std::string &title, const std::filesystem::path &start) {
    // El diálogo moderno de Windows es un objeto COM: se inicializa en este hilo solo mientras dura.
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    std::optional<std::filesystem::path> chosen;
    IFileOpenDialog *dialog = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
      DWORD options = 0;
      dialog->GetOptions(&options);
      dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
      const int length = MultiByteToWideChar(CP_UTF8, 0, title.c_str(), -1, nullptr, 0);
      std::wstring wide(static_cast<std::size_t>(length > 0 ? length : 1), L'\0');
      MultiByteToWideChar(CP_UTF8, 0, title.c_str(), -1, wide.data(), length);
      dialog->SetTitle(wide.c_str());
      IShellItem *folder = nullptr;
      if (!start.empty() && SUCCEEDED(SHCreateItemFromParsingName(start.c_str(), nullptr, IID_PPV_ARGS(&folder)))) {
        dialog->SetFolder(folder);
        folder->Release();
      }
      if (SUCCEEDED(dialog->Show(static_cast<HWND>(owner)))) {
        IShellItem *result = nullptr;
        if (SUCCEEDED(dialog->GetResult(&result))) {
          PWSTR path = nullptr;
          if (SUCCEEDED(result->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path != nullptr) {
            chosen = std::filesystem::path(path);
          }
          CoTaskMemFree(path);
          result->Release();
        }
      }
      dialog->Release();
    }
    if (SUCCEEDED(com)) {
      CoUninitialize();
    }
    return chosen;
  }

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

  std::filesystem::path DocumentsFolder() {
    const char *home = std::getenv("HOME");
    return home != nullptr ? std::filesystem::path(home) / "Documents" : std::filesystem::path();
  }

  std::optional<std::filesystem::path> PickFolder(void *, const std::string &, const std::filesystem::path &) { return std::nullopt; } // sin diálogo: se escribe la ruta

  void Maximize(void *) {}
} // namespace AeEditor::Platform

#endif
