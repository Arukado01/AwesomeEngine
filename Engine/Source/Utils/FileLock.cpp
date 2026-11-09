#include "Utils/FileLock.h"

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN // evita cabeceras de Windows innecesarias
#endif
#ifndef NOMINMAX
#define NOMINMAX // evita macros min/max que rompen std::min y std::max
#endif
#include <windows.h>

FileLock::FileLock(const std::filesystem::path &path) {
  // Compartición 0: nadie más abre el .lock; DELETE_ON_CLOSE lo borra al cerrar, aunque el proceso muera.
  const HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                                    FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
  if (handle != INVALID_HANDLE_VALUE) {
    native_ = reinterpret_cast<std::intptr_t>(handle); // bloqueo conseguido
    return;
  }

  const DWORD code = GetLastError();
  busy_ = code == ERROR_SHARING_VIOLATION; // "ocupado" es un resultado esperable, no un error fatal
  error_ = std::error_code(static_cast<int>(code), std::system_category());
}

FileLock::~FileLock() {
  if (Held()) {
    CloseHandle(reinterpret_cast<HANDLE>(native_)); // cerrar suelta el bloqueo y borra el archivo
  }
}

#else

#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

FileLock::FileLock(const std::filesystem::path &path) {
  // Crea o abre el .lock; O_CLOEXEC evita heredarlo a procesos hijos.
  const int descriptor = ::open(path.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0644);
  if (descriptor < 0) {
    error_ = std::error_code(errno, std::generic_category()); // no se pudo abrir el archivo
    return;
  }
  // flock solo excluye a quienes también piden el bloqueo, que es justo lo que necesitamos.
  if (::flock(descriptor, LOCK_EX | LOCK_NB) != 0) {
    busy_ = errno == EWOULDBLOCK; // otro proceso lo tiene
    error_ = std::error_code(errno, std::generic_category());
    ::close(descriptor); // no se retiene un descriptor sin bloqueo
    return;
  }
  native_ = descriptor; // bloqueo conseguido
}

FileLock::~FileLock() {
  if (Held()) {
    ::close(static_cast<int>(native_)); // cerrar libera el bloqueo
  }
}

#endif
