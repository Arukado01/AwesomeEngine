#include "ChildProcess.h"

#include <mutex>
#include <thread>

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN // evita cabeceras de Windows innecesarias
#endif
#ifndef NOMINMAX
#define NOMINMAX // evita macros min/max que rompen std::min y std::max
#endif
#include <windows.h>

#include <cwchar>
#include <vector>

namespace AeEditor {
  struct ChildProcess::Native {
    HANDLE job = nullptr; // el árbol entero: cancelarlo o cerrar el editor lo termina
    HANDLE process = nullptr;
    HANDLE readEnd = nullptr;
    DWORD id = 0;
    std::thread reader; // lee la tubería hasta que no quede nadie escribiendo
    std::mutex mutex;
    std::string buffer;
  };

  namespace {
    // El entorno del editor con otro PATH, en el formato que pide CreateProcessW.
    std::wstring EnvironmentWithPath(const std::wstring &path) {
      std::wstring block;
      LPWCH current = GetEnvironmentStringsW();
      for (LPWCH entry = current; entry != nullptr && *entry != L'\0'; entry += std::wcslen(entry) + 1) {
        if (_wcsnicmp(entry, L"PATH=", 5) != 0) {
          block += entry;
          block.push_back(L'\0');
        }
      }
      FreeEnvironmentStringsW(current);
      block += L"PATH=" + path;
      block.push_back(L'\0');
      block.push_back(L'\0');
      return block;
    }

    // Espera a que no quede ningún proceso del árbol, hasta cinco segundos.
    void WaitForEmptyJob(HANDLE job) {
      for (int wait = 0; wait < 250; ++wait) {
        JOBOBJECT_BASIC_ACCOUNTING_INFORMATION accounting{};
        if (!QueryInformationJobObject(job, JobObjectBasicAccountingInformation, &accounting, sizeof(accounting), nullptr) ||
            accounting.ActiveProcesses == 0) {
          return;
        }
        Sleep(20);
      }
    }
  } // namespace

  ChildProcess::ChildProcess() : native_(std::make_unique<Native>()) {}

  ChildProcess::~ChildProcess() {
    Cancel();
    if (native_->process != nullptr) {
      CloseHandle(native_->process);
    }
    if (native_->job != nullptr) {
      CloseHandle(native_->job);
    }
  }

  bool ChildProcess::Start(const std::wstring &commandLine, const std::filesystem::path &workingDirectory, const std::optional<std::wstring> &path) {
    // cmd /s quita solo las comillas de fuera: así la orden puede llevar las suyas.
    return Launch(L"cmd.exe /d /s /c \"" + commandLine + L"\"", workingDirectory, path);
  }

  bool ChildProcess::StartProgram(const std::filesystem::path &program, const std::filesystem::path &workingDirectory, const std::optional<std::wstring> &path) {
    return Launch(L"\"" + program.wstring() + L"\"", workingDirectory, path);
  }

  bool ChildProcess::Launch(const std::wstring &commandLine, const std::filesystem::path &workingDirectory, const std::optional<std::wstring> &path) {
    if (Running()) {
      return false;
    }
    Cancel(); // los restos de la ejecución anterior
    if (native_->process != nullptr) {
      CloseHandle(native_->process);
      native_->process = nullptr;
    }
    if (native_->job != nullptr) {
      CloseHandle(native_->job);
      native_->job = nullptr;
    }
    native_->buffer.clear();
    native_->id = 0;

    SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    HANDLE readEnd = nullptr;
    HANDLE writeEnd = nullptr;
    if (!CreatePipe(&readEnd, &writeEnd, &inherit, 0)) {
      return false;
    }
    SetHandleInformation(readEnd, HANDLE_FLAG_INHERIT, 0); // solo el hijo hereda el extremo de escritura
    HANDLE input = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = input;
    startup.hStdOutput = writeEnd;
    startup.hStdError = writeEnd;

    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE; // si el editor muere, el árbol también
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));

    std::wstring line = commandLine;
    std::wstring environment = path ? EnvironmentWithPath(*path) : std::wstring();
    PROCESS_INFORMATION info{};
    const DWORD flags = CREATE_NO_WINDOW | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT;
    const bool started = CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, flags, environment.empty() ? nullptr : environment.data(),
                                        workingDirectory.empty() ? nullptr : workingDirectory.c_str(), &startup, &info) != 0;
    CloseHandle(writeEnd);
    if (input != INVALID_HANDLE_VALUE) {
      CloseHandle(input);
    }
    if (!started) {
      CloseHandle(readEnd);
      CloseHandle(job);
      return false;
    }
    // Dentro del trabajo antes de que corra nada: sus hijos y nietos nacen ya dentro.
    AssignProcessToJobObject(job, info.hProcess);
    ResumeThread(info.hThread);
    CloseHandle(info.hThread);
    native_->job = job;
    native_->process = info.hProcess;
    native_->id = info.dwProcessId;
    native_->readEnd = readEnd;
    native_->reader = std::thread([native = native_.get()] {
      char chunk[4096];
      DWORD read = 0;
      while (ReadFile(native->readEnd, chunk, sizeof(chunk), &read, nullptr) && read > 0) {
        const std::lock_guard<std::mutex> lock(native->mutex);
        native->buffer.append(chunk, read);
      }
    });
    return true;
  }

  std::string ChildProcess::Drain() {
    const std::lock_guard<std::mutex> lock(native_->mutex);
    std::string text;
    text.swap(native_->buffer);
    return text;
  }

  bool ChildProcess::Running() { return native_->process != nullptr && WaitForSingleObject(native_->process, 0) == WAIT_TIMEOUT; }

  std::optional<int> ChildProcess::ExitCode() {
    if (native_->process == nullptr || Running()) {
      return std::nullopt;
    }
    DWORD code = 1;
    GetExitCodeProcess(native_->process, &code);
    return static_cast<int>(code);
  }

  void ChildProcess::Cancel() {
    if (native_->job != nullptr) {
      // Primero, ningún proceso nuevo entra ya en el árbol: así la lista de abajo está completa.
      JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
      limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_ACTIVE_PROCESS;
      limits.BasicLimitInformation.ActiveProcessLimit = 1;
      SetInformationJobObject(native_->job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
      // El trabajo los da por muertos antes de que suelten sus archivos: se espera a cada uno por su asa.
      struct {
        JOBOBJECT_BASIC_PROCESS_ID_LIST header;
        ULONG_PTR more[255];
      } ids{};
      ids.header.NumberOfAssignedProcesses = 256;
      std::vector<HANDLE> processes;
      if (QueryInformationJobObject(native_->job, JobObjectBasicProcessIdList, &ids, sizeof(ids), nullptr)) {
        for (DWORD i = 0; i < ids.header.NumberOfProcessIdsInList; ++i) {
          if (HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(ids.header.ProcessIdList[i])); process != nullptr) {
            processes.push_back(process);
          }
        }
      }
      TerminateJobObject(native_->job, 1); // también lo que quedara de un proceso que ya terminó
      for (HANDLE process : processes) {
        WaitForSingleObject(process, 5000);
        CloseHandle(process);
      }
      WaitForEmptyJob(native_->job);
    }
    if (native_->reader.joinable()) {
      native_->reader.join(); // sin nadie escribiendo, la tubería se cierra y el hilo acaba
    }
    if (native_->readEnd != nullptr) {
      CloseHandle(native_->readEnd);
      native_->readEnd = nullptr;
    }
  }

  unsigned long ChildProcess::Id() const { return native_->id; }

  unsigned long ChildProcess::ActiveProcesses() const {
    JOBOBJECT_BASIC_ACCOUNTING_INFORMATION accounting{};
    if (native_->job == nullptr || !QueryInformationJobObject(native_->job, JobObjectBasicAccountingInformation, &accounting, sizeof(accounting), nullptr)) {
      return 0;
    }
    return accounting.ActiveProcesses;
  }

  struct DetachedProcess::Native {
    HANDLE process = nullptr;
    DWORD id = 0;
  };

  DetachedProcess::DetachedProcess() : native_(std::make_unique<Native>()) {}

  DetachedProcess::~DetachedProcess() {
    if (native_->process != nullptr) {
      CloseHandle(native_->process);
    }
  }

  bool DetachedProcess::Start(const std::filesystem::path &program, const std::wstring &arguments, const std::filesystem::path &workingDirectory) {
    std::wstring line = L"\"" + program.wstring() + L"\"" + (arguments.empty() ? std::wstring() : L" " + arguments);
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION info{};
    // Sin consola propia y fuera del objeto de trabajo que pudiera tener quien lanzó al gestor: no muere con él.
    BOOL started = CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_BREAKAWAY_FROM_JOB, nullptr,
                                  workingDirectory.c_str(), &startup, &info);
    if (!started && GetLastError() == ERROR_ACCESS_DENIED) {
      started = CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, workingDirectory.c_str(), &startup,
                               &info); // un objeto de trabajo que no deja salir: el editor vivirá lo que viva ese trabajo
    }
    if (!started) {
      return false;
    }
    CloseHandle(info.hThread);
    if (native_->process != nullptr) {
      CloseHandle(native_->process);
    }
    native_->process = info.hProcess;
    native_->id = info.dwProcessId;
    return true;
  }

  bool DetachedProcess::Running() { return native_->process != nullptr && WaitForSingleObject(native_->process, 0) == WAIT_TIMEOUT; }

  std::optional<int> DetachedProcess::ExitCode() {
    DWORD code = 0;
    if (native_->process == nullptr || Running() || !GetExitCodeProcess(native_->process, &code)) {
      return std::nullopt;
    }
    return static_cast<int>(code);
  }

  unsigned long DetachedProcess::Id() const { return native_->id; }

  bool DetachedProcess::BringToFront() {
    struct Search {
      DWORD id = 0;
      HWND window = nullptr;
    } search{native_->id, nullptr};
    // Su ventana principal: visible, de primer nivel y sin dueña (los paneles sueltos sí la tienen).
    EnumWindows(
        [](HWND window, LPARAM data) -> BOOL {
          auto *found = reinterpret_cast<Search *>(data);
          DWORD owner = 0;
          GetWindowThreadProcessId(window, &owner);
          if (owner == found->id && IsWindowVisible(window) && GetWindow(window, GW_OWNER) == nullptr) {
            found->window = window;
            return FALSE;
          }
          return TRUE;
        },
        reinterpret_cast<LPARAM>(&search));
    if (search.window == nullptr) {
      return false;
    }
    if (IsIconic(search.window)) {
      ShowWindow(search.window, SW_RESTORE);
    }
    return SetForegroundWindow(search.window) != FALSE;
  }
} // namespace AeEditor

#else

namespace AeEditor {
  struct ChildProcess::Native {};

  ChildProcess::ChildProcess() : native_(std::make_unique<Native>()) {}
  ChildProcess::~ChildProcess() = default;
  bool ChildProcess::Start(const std::wstring &, const std::filesystem::path &, const std::optional<std::wstring> &) { return false; } // sin validar fuera de Windows
  bool ChildProcess::StartProgram(const std::filesystem::path &, const std::filesystem::path &, const std::optional<std::wstring> &) { return false; }
  bool ChildProcess::Launch(const std::wstring &, const std::filesystem::path &, const std::optional<std::wstring> &) { return false; }
  std::string ChildProcess::Drain() { return {}; }
  bool ChildProcess::Running() { return false; }
  std::optional<int> ChildProcess::ExitCode() { return std::nullopt; }
  void ChildProcess::Cancel() {}
  unsigned long ChildProcess::Id() const { return 0; }
  unsigned long ChildProcess::ActiveProcesses() const { return 0; }

  struct DetachedProcess::Native {};

  DetachedProcess::DetachedProcess() : native_(std::make_unique<Native>()) {}
  DetachedProcess::~DetachedProcess() = default;
  bool DetachedProcess::Start(const std::filesystem::path &, const std::wstring &, const std::filesystem::path &) { return false; } // fuera de Windows todavía no se lanza nada
  bool DetachedProcess::Running() { return false; }
  std::optional<int> DetachedProcess::ExitCode() { return std::nullopt; }
  unsigned long DetachedProcess::Id() const { return 0; }
  bool DetachedProcess::BringToFront() { return false; }
} // namespace AeEditor

#endif
