#include "Utils/LaunchFolder.h"

#include <system_error>

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN // evita cabeceras de Windows innecesarias
#endif
#ifndef NOMINMAX
#define NOMINMAX // evita macros min/max que rompen std::min y std::max
#endif
#include <windows.h>

#include <string>

std::filesystem::path LaunchFolder::Executable() {
  // La ruta puede pasar de MAX_PATH: se pide con un búfer que crece hasta que cabe entera.
  std::wstring buffer(MAX_PATH, L'\0');
  while (buffer.size() <= 32768) {
    const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (length == 0) {
      return {};
    }
    if (length < buffer.size()) {
      buffer.resize(length);
      return std::filesystem::path(buffer);
    }
    buffer.resize(buffer.size() * 2);
  }
  return {};
}

#else

std::filesystem::path LaunchFolder::Executable() {
  // En Linux, el enlace del propio proceso; en otro sistema no se sabe y el directorio de trabajo se queda como está.
  std::error_code error;
  const std::filesystem::path path = std::filesystem::read_symlink("/proc/self/exe", error);
  return error ? std::filesystem::path() : path;
}

#endif

bool LaunchFolder::EnterIfHolds(const std::filesystem::path &entry) {
  const std::filesystem::path executable = Executable();
  if (executable.empty() || !executable.has_parent_path() || entry.empty() || !entry.is_relative()) {
    return false;
  }
  // Sin entry al lado, el directorio de trabajo se respeta: quien lanzó el ejecutable eligió dónde está lo que lee.
  std::error_code error;
  const std::filesystem::path folder = executable.parent_path();
  if (!std::filesystem::exists(folder / entry, error) || error) {
    return false;
  }
  std::filesystem::current_path(folder, error);
  return !error;
}
