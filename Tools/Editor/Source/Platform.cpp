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

#include <cstdio>
#include <string>
#include <string_view>
#include <thread>

namespace AeEditor::Platform {
  std::optional<std::filesystem::path> Environment(const char *name) {
    const std::wstring wide(name, name + std::char_traits<char>::length(name)); // los nombres de variable son ASCII
    const DWORD needed = GetEnvironmentVariableW(wide.c_str(), nullptr, 0); // tamaño con terminador, 0 si no existe
    if (needed == 0) {
      return std::nullopt;
    }
    std::wstring value(needed, L'\0');
    const DWORD written = GetEnvironmentVariableW(wide.c_str(), value.data(), needed);
    if (written >= needed) {
      return std::nullopt; // cambió entre llamadas, se trata como ausente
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
      buffer.resize(buffer.size() * 2); // ruta más larga, se repite con el doble
    }
  }

  bool OpenFolder(const std::filesystem::path &folder) {
    // ShellExecute da más de 32 si lanzó la acción.
    return reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32;
  }

  bool IsMaximized(void *nativeWindow) { return nativeWindow != nullptr && IsZoomed(static_cast<HWND>(nativeWindow)) != 0; }

  bool IsMinimized(void *nativeWindow) { return nativeWindow != nullptr && IsIconic(static_cast<HWND>(nativeWindow)) != 0; }

  void HoldMouse(void *nativeWindow) {
    if (nativeWindow != nullptr && GetCapture() == nullptr) {
      SetCapture(static_cast<HWND>(nativeWindow)); // SFML la suelta en el primer movimiento sin botones
    }
  }

  ScreenRect ClientArea(void *nativeWindow) {
    RECT client{};
    POINT origin{0, 0};
    const HWND window = static_cast<HWND>(nativeWindow);
    if (window == nullptr || !GetClientRect(window, &client) || !ClientToScreen(window, &origin)) {
      return {};
    }
    return {origin.x, origin.y, client.right - client.left, client.bottom - client.top};
  }

  void ConfineCursor(const std::optional<ScreenRect> &area) {
    if (!area) {
      ClipCursor(nullptr);
      return;
    }
    const RECT clip{area->x, area->y, area->x + area->width, area->y + area->height};
    ClipCursor(&clip);
  }

  std::filesystem::path DocumentsFolder() {
    PWSTR path = nullptr;
    std::filesystem::path folder;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, KF_FLAG_DEFAULT, nullptr, &path)) && path != nullptr) {
      folder = std::filesystem::path(path);
    }
    CoTaskMemFree(path);
    return folder;
  }

  void RunInStaThread(const std::function<void()> &work) {
    const HANDLE finished = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (finished == nullptr) {
      work(); // sin evento no se atienden mensajes, se ejecuta aquí
      return;
    }
    std::thread worker([&work, finished] {
      const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
      work();
      if (SUCCEEDED(com)) {
        CoUninitialize();
      }
      SetEvent(finished);
    });
    // Este hilo atiende a la dueña para que no se bloqueen.
    std::optional<WPARAM> quit; // un WM_QUIT recogido aquí vuelve a la cola al terminar
    while (MsgWaitForMultipleObjectsEx(1, &finished, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE) == WAIT_OBJECT_0 + 1) {
      MSG message;
      while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        if (message.message == WM_QUIT) {
          quit = message.wParam;
        } else {
          TranslateMessage(&message);
          DispatchMessageW(&message);
        }
      }
    }
    worker.join();
    CloseHandle(finished);
    if (quit) {
      PostQuitMessage(static_cast<int>(*quit));
    }
  }

  std::optional<std::filesystem::path> PickFolder(void *owner, const std::string &title, const std::filesystem::path &start) {
    // El diálogo COM vive en su propio hilo STA.
    std::optional<std::filesystem::path> chosen;
    RunInStaThread([&] {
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
    });
    return chosen;
  }

  bool IsLink(const std::filesystem::path &path) {
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0; // enlaces y uniones
  }

  std::vector<FolderEntry> ListFolder(const std::filesystem::path &folder) {
    // Una enumeración trae tipo, tamaño y fecha de cada entrada.
    std::vector<FolderEntry> entries;
    WIN32_FIND_DATAW data{};
    const HANDLE find = FindFirstFileExW((folder / L"*").c_str(), FindExInfoBasic, &data, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (find == INVALID_HANDLE_VALUE) {
      return entries;
    }
    do {
      const std::wstring_view name(data.cFileName);
      if (name == L"." || name == L"..") {
        continue;
      }
      FolderEntry entry;
      entry.name = std::filesystem::path(name);
      entry.link = (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0; // enlaces y uniones, como IsLink
      entry.directory = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
      entry.size = (static_cast<std::uintmax_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
      entry.written = static_cast<long long>((static_cast<unsigned long long>(data.ftLastWriteTime.dwHighDateTime) << 32) | data.ftLastWriteTime.dwLowDateTime);
      entries.push_back(std::move(entry));
    } while (FindNextFileW(find, &data));
    FindClose(find);
    return entries;
  }

  bool OpenInEditor(const std::string &command, const std::filesystem::path &file, int line) {
    if (command.empty()) {
      return reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", file.c_str(), nullptr, file.parent_path().c_str(), SW_SHOWNORMAL)) > 32;
    }
    // Sustituye {file} y {line} en la orden configurada.
    const int length = MultiByteToWideChar(CP_UTF8, 0, command.c_str(), -1, nullptr, 0);
    std::wstring line16(static_cast<std::size_t>(length > 0 ? length : 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, command.c_str(), -1, line16.data(), length);
    line16.resize(static_cast<std::size_t>(length > 0 ? length - 1 : 0));
    const auto replace = [&line16](const std::wstring &marker, const std::wstring &value) {
      for (std::size_t at = line16.find(marker); at != std::wstring::npos; at = line16.find(marker, at + value.size())) {
        line16.replace(at, marker.size(), value);
      }
    };
    if (line16.find(L"{file}") == std::wstring::npos) {
      line16 += L" \"{file}\"";
    }
    replace(L"{file}", file.wstring());
    replace(L"{line}", std::to_wstring(line > 0 ? line : 1));
    // Por cmd para que «code» halle code.cmd como en terminal.
    std::wstring launch = L"cmd.exe /d /s /c \"" + line16 + L"\"";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, launch.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process)) {
      return false;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
  }

  std::optional<std::filesystem::path> PickFile(void *owner, const std::string &title) {
    std::optional<std::filesystem::path> chosen;
    RunInStaThread([&] {
      IFileOpenDialog *dialog = nullptr;
      if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        DWORD options = 0;
        dialog->GetOptions(&options);
        dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST);
        const int length = MultiByteToWideChar(CP_UTF8, 0, title.c_str(), -1, nullptr, 0);
        std::wstring wide(static_cast<std::size_t>(length > 0 ? length : 1), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, title.c_str(), -1, wide.data(), length);
        dialog->SetTitle(wide.c_str());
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
    });
    return chosen;
  }

  void Maximize(void *nativeWindow) {
    if (nativeWindow != nullptr) {
      ShowWindow(static_cast<HWND>(nativeWindow), SW_MAXIMIZE);
    }
  }

  namespace {
    // DwmSetWindowAttribute se busca una vez en dwmapi.dll, sin enlazarla.
    HRESULT SetWindowAttribute(HWND window, DWORD attribute, const void *value, DWORD size) {
      using Set = HRESULT(WINAPI *)(HWND, DWORD, LPCVOID, DWORD);
      static const Set set = [] {
        const HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
        return dwm != nullptr ? reinterpret_cast<Set>(reinterpret_cast<void *>(GetProcAddress(dwm, "DwmSetWindowAttribute"))) : nullptr;
      }();
      return set != nullptr ? set(window, attribute, value, size) : E_NOTIMPL;
    }

    COLORREF ToColorref(std::uint32_t rgb) { return RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF); }

    constexpr DWORD DARK_MODE = 20; // DWMWA_USE_IMMERSIVE_DARK_MODE, desde Windows 10 2004
    constexpr DWORD DARK_MODE_BEFORE_2004 = 19; // el mismo atributo en las versiones anteriores que lo tenían
    constexpr DWORD BORDER_COLOR = 34; // DWMWA_BORDER_COLOR, desde Windows 11
    constexpr DWORD CAPTION_COLOR = 35; // DWMWA_CAPTION_COLOR, desde Windows 11
    constexpr DWORD CAPTION_TEXT_COLOR = 36; // DWMWA_TEXT_COLOR, desde Windows 11
    constexpr const wchar_t *TITLE_PROC = L"AwesomeEditor.TitleBarProc"; // propiedad con el procedimiento anterior de la ventana
    constexpr const wchar_t *TITLE_CURSOR = L"AwesomeEditor.TitleBarCursor"; // propiedad con el cursor de la barra de título

    // Cursor propio sobre la barra de título y sus botones.
    LRESULT CALLBACK TitleBarProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
      const auto previous = reinterpret_cast<WNDPROC>(GetPropW(window, TITLE_PROC));
      if (message == WM_SETCURSOR && reinterpret_cast<HWND>(wParam) == window) {
        switch (LOWORD(lParam)) {
        case HTCAPTION:
        case HTSYSMENU:
        case HTMINBUTTON:
        case HTMAXBUTTON:
        case HTCLOSE:
        case HTHELP:
          if (const auto cursor = static_cast<HCURSOR>(GetPropW(window, TITLE_CURSOR))) {
            SetCursor(cursor);
            return TRUE;
          }
          break;
        default:
          break;
        }
      } else if (message == WM_NCDESTROY) {
        // Al irse, recupera su procedimiento y suelta el cursor.
        SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(previous));
        RemovePropW(window, TITLE_PROC);
        if (const auto cursor = static_cast<HCURSOR>(RemovePropW(window, TITLE_CURSOR))) {
          DestroyIcon(cursor);
        }
      }
      return previous != nullptr ? CallWindowProcW(previous, window, message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
    }

    // Cursor del sistema con esos píxeles RGBA, como SFML.
    HCURSOR CursorFromPixels(const std::uint8_t *rgba, unsigned width, unsigned height, unsigned hotspotX, unsigned hotspotY) {
      BITMAPV5HEADER header{};
      header.bV5Size = sizeof(header);
      header.bV5Width = static_cast<LONG>(width);
      header.bV5Height = -static_cast<LONG>(height); // negativo, de arriba abajo como los píxeles
      header.bV5Planes = 1;
      header.bV5BitCount = 32;
      header.bV5Compression = BI_BITFIELDS;
      header.bV5RedMask = 0x00FF0000;
      header.bV5GreenMask = 0x0000FF00;
      header.bV5BlueMask = 0x000000FF;
      header.bV5AlphaMask = 0xFF000000;
      void *bits = nullptr;
      const HDC screen = GetDC(nullptr);
      const HBITMAP color = CreateDIBSection(screen, reinterpret_cast<const BITMAPINFO *>(&header), DIB_RGB_COLORS, &bits, nullptr, 0);
      ReleaseDC(nullptr, screen);
      if (color == nullptr || bits == nullptr) {
        if (color != nullptr) {
          DeleteObject(color);
        }
        return nullptr;
      }
      auto *bgra = static_cast<std::uint8_t *>(bits);
      for (std::size_t i = 0; i < static_cast<std::size_t>(width) * height; ++i) {
        bgra[i * 4 + 0] = rgba[i * 4 + 2];
        bgra[i * 4 + 1] = rgba[i * 4 + 1];
        bgra[i * 4 + 2] = rgba[i * 4 + 0];
        bgra[i * 4 + 3] = rgba[i * 4 + 3];
      }
      const std::vector<std::uint8_t> empty(static_cast<std::size_t>((width + 15) / 16 * 2) * height, 0); // filas de 16 bits, todo opaco
      const HBITMAP mask = CreateBitmap(static_cast<int>(width), static_cast<int>(height), 1, 1, empty.data());
      ICONINFO info{};
      info.fIcon = FALSE;
      info.xHotspot = hotspotX;
      info.yHotspot = hotspotY;
      info.hbmMask = mask;
      info.hbmColor = color;
      const HCURSOR cursor = mask != nullptr ? CreateIconIndirect(&info) : nullptr;
      DeleteObject(color);
      if (mask != nullptr) {
        DeleteObject(mask);
      }
      return cursor;
    }
  } // namespace

  bool PaintTitleBar(void *nativeWindow, std::uint32_t background, std::uint32_t text) {
    const auto window = static_cast<HWND>(nativeWindow);
    if (window == nullptr) {
      return false;
    }
    const BOOL dark = TRUE;
    if (FAILED(SetWindowAttribute(window, DARK_MODE, &dark, sizeof(dark)))) {
      (void)SetWindowAttribute(window, DARK_MODE_BEFORE_2004, &dark, sizeof(dark));
    }
    const COLORREF caption = ToColorref(background);
    const COLORREF words = ToColorref(text);
    if (FAILED(SetWindowAttribute(window, CAPTION_COLOR, &caption, sizeof(caption)))) {
      return false; // antes de Windows 11 queda la barra oscura
    }
    (void)SetWindowAttribute(window, CAPTION_TEXT_COLOR, &words, sizeof(words));
    (void)SetWindowAttribute(window, BORDER_COLOR, &caption, sizeof(caption)); // sin el color de acento de Windows alrededor
    return true;
  }

  bool SetTitleBarCursor(void *nativeWindow, const std::uint8_t *rgba, unsigned width, unsigned height, unsigned hotspotX, unsigned hotspotY) {
    const auto window = static_cast<HWND>(nativeWindow);
    if (window == nullptr) {
      return false;
    }
    const bool hooked = GetPropW(window, TITLE_PROC) != nullptr;
    if (rgba == nullptr || width == 0 || height == 0) {
      // Solo se quita si nadie se puso encima después.
      if (hooked && GetWindowLongPtrW(window, GWLP_WNDPROC) == reinterpret_cast<LONG_PTR>(&TitleBarProc)) {
        SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(GetPropW(window, TITLE_PROC)));
        RemovePropW(window, TITLE_PROC);
      }
      if (const auto old = static_cast<HCURSOR>(RemovePropW(window, TITLE_CURSOR))) {
        DestroyIcon(old);
      }
      return true;
    }
    const HCURSOR cursor = CursorFromPixels(rgba, width, height, hotspotX, hotspotY);
    if (cursor == nullptr) {
      return false;
    }
    const auto old = static_cast<HCURSOR>(GetPropW(window, TITLE_CURSOR));
    SetPropW(window, TITLE_CURSOR, cursor);
    if (old != nullptr) {
      DestroyIcon(old);
    }
    if (!hooked) {
      // Primero la propiedad, para que ningún mensaje se pierda.
      SetPropW(window, TITLE_PROC, reinterpret_cast<HANDLE>(GetWindowLongPtrW(window, GWLP_WNDPROC)));
      SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&TitleBarProc));
    }
    return true;
  }

  // Esperar al compositor bloquea sin gastar procesador.
  bool WaitForPresent() {
    // Se busca una vez en dwmapi.dll para no enlazarla.
    using Flush = HRESULT(WINAPI *)();
    static const Flush flush = [] {
      const HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
      return dwm != nullptr ? reinterpret_cast<Flush>(reinterpret_cast<void *>(GetProcAddress(dwm, "DwmFlush"))) : nullptr;
    }();
    return flush != nullptr && SUCCEEDED(flush());
  }

  unsigned long CurrentProcessId() { return GetCurrentProcessId(); }

  bool ProcessRunning(unsigned long id) {
    const HANDLE process = id != 0 ? OpenProcess(SYNCHRONIZE, FALSE, id) : nullptr;
    if (process == nullptr) {
      return false;
    }
    const bool running = WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
    CloseHandle(process);
    return running;
  }

  std::filesystem::path UserFolder() {
    PWSTR path = nullptr;
    std::filesystem::path folder;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Profile, 0, nullptr, &path)) && path != nullptr) {
      folder = std::filesystem::path(path);
    }
    CoTaskMemFree(path);
    return folder;
  }

  bool HasRecycleBin(const std::filesystem::path &path) {
    SHQUERYRBINFO info{};
    info.cbSize = sizeof(info);
    return SUCCEEDED(SHQueryRecycleBinW(path.root_path().c_str(), &info)); // una unidad de red o sin papelera lo rechaza
  }

  namespace {
    // Cancela todo borrado que no vaya a la papelera.
    class RecycleOnly final : public IFileOperationProgressSink {
    private:
      LONG references_ = 1;

    public:
      bool refused = false;

      IFACEMETHODIMP QueryInterface(REFIID riid, void **object) override {
        if (riid == IID_IUnknown || riid == IID_IFileOperationProgressSink) {
          *object = static_cast<IFileOperationProgressSink *>(this);
          AddRef();
          return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
      }
      IFACEMETHODIMP_(ULONG) AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&references_)); }
      IFACEMETHODIMP_(ULONG) Release() override { return static_cast<ULONG>(InterlockedDecrement(&references_)); }
      IFACEMETHODIMP StartOperations() override { return S_OK; }
      IFACEMETHODIMP FinishOperations(HRESULT) override { return S_OK; }
      IFACEMETHODIMP PreRenameItem(DWORD, IShellItem *, LPCWSTR) override { return S_OK; }
      IFACEMETHODIMP PostRenameItem(DWORD, IShellItem *, LPCWSTR, HRESULT, IShellItem *) override { return S_OK; }
      IFACEMETHODIMP PreMoveItem(DWORD, IShellItem *, IShellItem *, LPCWSTR) override { return S_OK; }
      IFACEMETHODIMP PostMoveItem(DWORD, IShellItem *, IShellItem *, LPCWSTR, HRESULT, IShellItem *) override { return S_OK; }
      IFACEMETHODIMP PreCopyItem(DWORD, IShellItem *, IShellItem *, LPCWSTR) override { return S_OK; }
      IFACEMETHODIMP PostCopyItem(DWORD, IShellItem *, IShellItem *, LPCWSTR, HRESULT, IShellItem *) override { return S_OK; }
      IFACEMETHODIMP PreDeleteItem(DWORD flags, IShellItem *) override {
        if ((flags & TSF_DELETE_RECYCLE_IF_POSSIBLE) == 0) {
          refused = true;
          return E_ABORT; // iría fuera de la papelera, no se borra
        }
        return S_OK;
      }
      IFACEMETHODIMP PostDeleteItem(DWORD, IShellItem *, HRESULT, IShellItem *) override { return S_OK; }
      IFACEMETHODIMP PreNewItem(DWORD, IShellItem *, LPCWSTR) override { return S_OK; }
      IFACEMETHODIMP PostNewItem(DWORD, IShellItem *, LPCWSTR, LPCWSTR, DWORD, HRESULT, IShellItem *) override { return S_OK; }
      IFACEMETHODIMP UpdateProgress(UINT, UINT) override { return S_OK; }
      IFACEMETHODIMP ResetTimer() override { return S_OK; }
      IFACEMETHODIMP PauseTimer() override { return S_OK; }
      IFACEMETHODIMP ResumeTimer() override { return S_OK; }
    };
  } // namespace

  std::string SendToRecycleBin(const std::filesystem::path &folder) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    std::string error;
    IFileOperation *operation = nullptr;
    IShellItem *item = nullptr;
    RecycleOnly sink;
    DWORD cookie = 0;
    if (FAILED(CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&operation)))) {
      error = "the Windows file operation is not available";
    } else if (FAILED(operation->SetOperationFlags(FOF_NO_UI | FOF_ALLOWUNDO | FOFX_RECYCLEONDELETE | FOFX_EARLYFAILURE))) {
      error = "the recycle bin options were not accepted";
    } else if (FAILED(SHCreateItemFromParsingName(folder.c_str(), nullptr, IID_PPV_ARGS(&item)))) {
      error = "it cannot be found";
    } else if (FAILED(operation->Advise(&sink, &cookie))) {
      error = "the operation cannot be watched";
    } else {
      HRESULT done = operation->DeleteItem(item, nullptr);
      if (SUCCEEDED(done)) {
        done = operation->PerformOperations();
      }
      BOOL aborted = FALSE;
      (void)operation->GetAnyOperationsAborted(&aborted);
      (void)operation->Unadvise(cookie);
      char code[16];
      std::snprintf(code, sizeof(code), "0x%08lX", static_cast<unsigned long>(done));
      if (sink.refused) {
        error = "the recycle bin would not take it (too large, or the bin is turned off for that drive); nothing was deleted";
      } else if (FAILED(done) || aborted) {
        error = std::string("Windows stopped before finishing (") + code + "); what it moved is in the recycle bin";
      }
    }
    if (item != nullptr) {
      item->Release();
    }
    if (operation != nullptr) {
      operation->Release();
    }
    if (SUCCEEDED(com)) {
      CoUninitialize();
    }
    std::error_code exists;
    if (error.empty() && std::filesystem::exists(folder, exists)) {
      error = "it is still there after the operation";
    }
    return error;
  }

  std::optional<std::string> RunAndRead(const std::wstring &commandLine, const std::filesystem::path &workingDirectory, unsigned timeoutMs) {
    SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    HANDLE readEnd = nullptr;
    HANDLE writeEnd = nullptr;
    if (!CreatePipe(&readEnd, &writeEnd, &inherit, 0)) {
      return std::nullopt;
    }
    SetHandleInformation(readEnd, HANDLE_FLAG_INHERIT, 0); // solo el hijo hereda el extremo de escritura
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdOutput = writeEnd;
    startup.hStdError = writeEnd;
    startup.hStdInput = nullptr;
    PROCESS_INFORMATION process{};
    std::wstring line = commandLine; // CreateProcessW puede escribir en la línea
    const bool started = CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                                        workingDirectory.empty() ? nullptr : workingDirectory.c_str(), &startup, &process) != 0;
    CloseHandle(writeEnd);
    if (!started) {
      CloseHandle(readEnd);
      return std::nullopt;
    }
    std::string output;
    const ULONGLONG deadline = GetTickCount64() + timeoutMs;
    bool finished = false;
    while (true) {
      DWORD available = 0;
      if (PeekNamedPipe(readEnd, nullptr, 0, nullptr, &available, nullptr) && available > 0) {
        char buffer[4096];
        DWORD read = 0;
        if (ReadFile(readEnd, buffer, sizeof(buffer), &read, nullptr) && read > 0) {
          output.append(buffer, read);
          continue;
        }
      }
      if (WaitForSingleObject(process.hProcess, 10) == WAIT_OBJECT_0) {
        // Lo que quedara en la tubería tras salir.
        char buffer[4096];
        DWORD read = 0;
        while (PeekNamedPipe(readEnd, nullptr, 0, nullptr, &available, nullptr) && available > 0 && ReadFile(readEnd, buffer, sizeof(buffer), &read, nullptr) && read > 0) {
          output.append(buffer, read);
        }
        finished = true;
        break;
      }
      if (GetTickCount64() >= deadline) {
        TerminateProcess(process.hProcess, 1);
        break;
      }
    }
    DWORD code = 1;
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    CloseHandle(readEnd);
    if (!finished || code != 0) {
      return std::nullopt;
    }
    return output;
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
    const std::filesystem::path self = std::filesystem::read_symlink("/proc/self/exe", ec); // Linux, en macOS no existe
    return ec ? std::filesystem::path() : self.parent_path();
  }

  bool OpenFolder(const std::filesystem::path &) { return false; } // sin validar fuera de Windows

  bool IsMaximized(void *) { return false; }

  bool IsMinimized(void *) { return false; }

  void HoldMouse(void *) {}

  ScreenRect ClientArea(void *) { return {}; }

  void ConfineCursor(const std::optional<ScreenRect> &) {}

  std::filesystem::path DocumentsFolder() {
    const char *home = std::getenv("HOME");
    return home != nullptr ? std::filesystem::path(home) / "Documents" : std::filesystem::path();
  }

  std::optional<std::filesystem::path> PickFolder(void *, const std::string &, const std::filesystem::path &) { return std::nullopt; } // sin diálogo, se escribe la ruta

  bool IsLink(const std::filesystem::path &path) {
    std::error_code error;
    return std::filesystem::is_symlink(path, error);
  }

  std::vector<FolderEntry> ListFolder(const std::filesystem::path &folder) {
    // Fuera de Windows, una consulta por entrada.
    std::vector<FolderEntry> entries;
    std::error_code error;
    for (std::filesystem::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
      std::error_code status;
      FolderEntry entry;
      entry.name = it->path().filename();
      entry.link = it->is_symlink(status);
      entry.directory = !entry.link && it->is_directory(status);
      if (!entry.link && !entry.directory) {
        entry.size = it->file_size(status);
        entry.written = static_cast<long long>(it->last_write_time(status).time_since_epoch().count());
      }
      entries.push_back(std::move(entry));
    }
    return entries;
  }

  bool OpenInEditor(const std::string &, const std::filesystem::path &, int) { return false; } // sin validar fuera de Windows

  void RunInStaThread(const std::function<void()> &work) { work(); } // sin COM, se ejecuta aquí

  std::optional<std::filesystem::path> PickFile(void *, const std::string &) { return std::nullopt; }

  void Maximize(void *) {}

  bool PaintTitleBar(void *, std::uint32_t, std::uint32_t) { return false; } // la barra la dibuja el gestor de ventanas del sistema

  bool SetTitleBarCursor(void *, const std::uint8_t *, unsigned, unsigned, unsigned, unsigned) { return false; }

  bool WaitForPresent() { return false; } // sin compositor, espera la sincronía del controlador

  unsigned long CurrentProcessId() { return 0; } // sin validar fuera de Windows

  bool ProcessRunning(unsigned long) { return false; }

  std::filesystem::path UserFolder() {
    const char *home = std::getenv("HOME");
    return home != nullptr ? std::filesystem::path(home) : std::filesystem::path();
  }

  bool HasRecycleBin(const std::filesystem::path &) { return false; } // «Eliminar del disco» solo en Windows

  std::string SendToRecycleBin(const std::filesystem::path &) { return "the recycle bin is only used on Windows"; }

  std::optional<std::string> RunAndRead(const std::wstring &, const std::filesystem::path &, unsigned) { return std::nullopt; }
} // namespace AeEditor::Platform

#endif
