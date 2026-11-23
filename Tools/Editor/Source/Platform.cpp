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
      work(); // sin evento no se puede esperar atendiendo mensajes: se ejecuta aquí, como antes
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
    // Mientras tanto este hilo contesta lo que el diálogo manda a su dueña (deshabilitarla, activarla): sin eso se esperan los dos.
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
    // El diálogo moderno de Windows es un objeto COM: vive en un hilo STA propio mientras dura (H-53).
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
    // Una sola enumeración trae el tipo, el tamaño y la fecha de cada entrada: sin una consulta más por archivo.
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
    // {file} y {line} se sustituyen en la orden configurada, por ejemplo: code -g "{file}:{line}".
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
    // A través de cmd: así «code» encuentra code.cmd como en una terminal. /s quita solo las comillas de fuera.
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

  // El compositor del escritorio presenta al ritmo de la pantalla: esperarlo bloquea el hilo sin gastar procesador.
  bool WaitForPresent() {
    // Se busca una vez en dwmapi.dll: así ni el editor ni las pruebas que compilan este archivo tienen que enlazarla.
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
    // Vigila cada borrado de la operación: si Windows fuera a destruir algo en lugar de llevarlo a la papelera (no cabe, o
    // la papelera está desactivada), se cancela antes de tocarlo. Vive en la pila mientras dura la operación.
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
          return E_ABORT; // iría fuera de la papelera: no se borra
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
    const std::filesystem::path self = std::filesystem::read_symlink("/proc/self/exe", ec); // Linux; en macOS no existe
    return ec ? std::filesystem::path() : self.parent_path();
  }

  bool OpenFolder(const std::filesystem::path &) { return false; } // sin validar fuera de Windows (H-08)

  bool IsMaximized(void *) { return false; }

  bool IsMinimized(void *) { return false; }

  ScreenRect ClientArea(void *) { return {}; }

  void ConfineCursor(const std::optional<ScreenRect> &) {}

  std::filesystem::path DocumentsFolder() {
    const char *home = std::getenv("HOME");
    return home != nullptr ? std::filesystem::path(home) / "Documents" : std::filesystem::path();
  }

  std::optional<std::filesystem::path> PickFolder(void *, const std::string &, const std::filesystem::path &) { return std::nullopt; } // sin diálogo: se escribe la ruta

  bool IsLink(const std::filesystem::path &path) {
    std::error_code error;
    return std::filesystem::is_symlink(path, error);
  }

  std::vector<FolderEntry> ListFolder(const std::filesystem::path &folder) {
    // Sin una enumeración que traiga todo, una consulta por entrada; sin validar fuera de Windows (H-08).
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

  bool OpenInEditor(const std::string &, const std::filesystem::path &, int) { return false; } // sin validar fuera de Windows (H-08)

  void RunInStaThread(const std::function<void()> &work) { work(); } // sin COM: se ejecuta aquí

  std::optional<std::filesystem::path> PickFile(void *, const std::string &) { return std::nullopt; }

  void Maximize(void *) {}

  bool WaitForPresent() { return false; } // sin compositor conocido: espera la sincronización vertical del controlador

  unsigned long CurrentProcessId() { return 0; } // sin validar fuera de Windows (H-08)

  bool ProcessRunning(unsigned long) { return false; }

  std::filesystem::path UserFolder() {
    const char *home = std::getenv("HOME");
    return home != nullptr ? std::filesystem::path(home) : std::filesystem::path();
  }

  bool HasRecycleBin(const std::filesystem::path &) { return false; } // «Eliminar del disco» solo en Windows (Docs 12 §9)

  std::string SendToRecycleBin(const std::filesystem::path &) { return "the recycle bin is only used on Windows"; }

  std::optional<std::string> RunAndRead(const std::wstring &, const std::filesystem::path &, unsigned) { return std::nullopt; }
} // namespace AeEditor::Platform

#endif
