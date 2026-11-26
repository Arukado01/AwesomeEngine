#include "ProjectGenerator/Files.h"

#include "ProjectGenerator/Diagnostics.h"
#include "ProjectGenerator/Text.h"
#include "Utils/FileLock.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <system_error>
#include <thread>
#include <utility>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN // evita cabeceras de Windows innecesarias
#endif
#ifndef NOMINMAX
#define NOMINMAX // evita macros min/max que rompen std::min y std::max
#endif
#include <windows.h>
#else
#include <cerrno>
#include <cstdio>
#include <unistd.h>
#endif

namespace AeProject::Files {
  namespace {
    using namespace std::chrono_literals;

    [[noreturn]] void ThrowIo(const std::filesystem::path &path, std::string cause) {
      throw Failure(FailureKind::Io, {{Text::PathToUtf8(path), "", std::move(cause)}});
    }

    void CreateParent(const std::filesystem::path &path) {
      if (!path.has_parent_path()) {
        return;
      }
      std::error_code ec;
      std::filesystem::create_directories(path.parent_path(), ec);
      if (ec) {
        ThrowIo(path.parent_path(), "cannot create the folder (" + ec.message() + ")");
      }
    }

#ifdef _WIN32
    // Un indexador o antivirus puede tener el destino abierto un instante: se reintenta un poco.
    bool IsTransient(DWORD code) { return code == ERROR_SHARING_VIOLATION || code == ERROR_ACCESS_DENIED; }

    constexpr int REMOVE_ATTEMPTS = 40; // cerca de un segundo de reintentos al borrar: lo que tarda un antivirus en soltar lo que analiza
    constexpr int FOLDER_ATTEMPTS = 80; // cerca de dos segundos al mover una carpeta: tiene más archivos recién escritos que analizar

    // La ruta con el prefijo \\?\: así el sistema la acepta aunque pase de 260 caracteres.
    std::wstring ExtendedPath(const std::filesystem::path &path) {
      std::error_code ec;
      std::wstring full = std::filesystem::absolute(path, ec).wstring();
      if (ec) {
        full = path.wstring();
      }
      std::replace(full.begin(), full.end(), L'/', L'\\');
      if (full.starts_with(L"\\\\?\\")) {
        return full;
      }
      if (full.starts_with(L"\\\\")) {
        return L"\\\\?\\UNC\\" + full.substr(2); // \\servidor\recurso
      }
      return L"\\\\?\\" + full;
    }

    // Borra sin seguir enlaces ni uniones (se quitan ellos solos, nunca lo que hay detrás). true si ya no existe.
    bool RemoveExtended(const std::wstring &path) {
      const DWORD attributes = GetFileAttributesW(path.c_str());
      if (attributes == INVALID_FILE_ATTRIBUTES) {
        const DWORD code = GetLastError();
        return code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND;
      }
      if ((attributes & FILE_ATTRIBUTE_READONLY) != 0) {
        SetFileAttributesW(path.c_str(), attributes & ~static_cast<DWORD>(FILE_ATTRIBUTE_READONLY)); // git deja así sus objetos
      }
      const bool folder = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
      if (folder && (attributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0) {
        WIN32_FIND_DATAW entry;
        const HANDLE find = FindFirstFileExW((path + L"\\*").c_str(), FindExInfoBasic, &entry, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
        if (find != INVALID_HANDLE_VALUE) {
          do {
            const std::wstring name = entry.cFileName;
            if (name != L"." && name != L"..") {
              (void)RemoveExtended(path + L"\\" + name);
            }
          } while (FindNextFileW(find, &entry));
          FindClose(find);
        }
      }
      return folder ? RemoveDirectoryW(path.c_str()) != 0 : DeleteFileW(path.c_str()) != 0;
    }
#endif
  } // namespace

  std::optional<std::string> Read(const std::filesystem::path &path) {
    std::error_code ec;
    const bool exists = std::filesystem::exists(path, ec);
    if (ec) {
      ThrowIo(path, "cannot be inspected (" + ec.message() + ")");
    }
    if (!exists) {
      return std::nullopt;
    }
    if (std::filesystem::is_directory(path, ec)) {
      ThrowIo(path, "is a folder, expected a file");
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
      ThrowIo(path, "cannot be opened for reading");
    }
    std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (in.bad()) {
      ThrowIo(path, "could not be read completely");
    }
    return bytes;
  }

  void Write(const std::filesystem::path &path, std::string_view bytes) {
    CreateParent(path);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
      ThrowIo(path, "cannot be opened for writing");
    }
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    out.flush();
    if (!out) {
      ThrowIo(path, "could not be written completely");
    }
  }

  bool PublishNew(const std::filesystem::path &from, const std::filesystem::path &to) {
    CreateParent(to);
#ifdef _WIN32
    for (int attempt = 0;; ++attempt) {
      // Sin MOVEFILE_REPLACE_EXISTING el sistema se niega a pisar un destino que ya existe.
      if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH)) {
        return true;
      }
      const DWORD code = GetLastError();
      if (code == ERROR_ALREADY_EXISTS || code == ERROR_FILE_EXISTS) {
        return false;
      }
      if (!IsTransient(code) || attempt == 20) {
        ThrowIo(to, "cannot be published (Windows error " + std::to_string(code) + ")");
      }
      std::this_thread::sleep_for(25ms);
    }
#else
    // link falla con EEXIST si el destino existe: publicación sin sobrescribir.
    if (::link(from.c_str(), to.c_str()) != 0) {
      if (errno == EEXIST) {
        return false;
      }
      ThrowIo(to, "cannot be published (" + std::error_code(errno, std::generic_category()).message() + ")");
    }
    ::unlink(from.c_str());
    return true;
#endif
  }

  void Replace(const std::filesystem::path &from, const std::filesystem::path &to) {
    CreateParent(to);
#ifdef _WIN32
    for (int attempt = 0;; ++attempt) {
      if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        return;
      }
      const DWORD code = GetLastError();
      if (!IsTransient(code) || attempt == 20) {
        ThrowIo(to, "cannot be replaced (Windows error " + std::to_string(code) + ")");
      }
      std::this_thread::sleep_for(25ms);
    }
#else
    if (std::rename(from.c_str(), to.c_str()) != 0) {
      ThrowIo(to, "cannot be replaced (" + std::error_code(errno, std::generic_category()).message() + ")");
    }
#endif
  }

  void MoveFolder(const std::filesystem::path &from, const std::filesystem::path &to) {
    CreateParent(to);
#ifdef _WIN32
    for (int attempt = 0;; ++attempt) {
      // Sin MOVEFILE_REPLACE_EXISTING: un destino que ya existe no se pisa.
      if (MoveFileExW(from.c_str(), to.c_str(), 0)) {
        return;
      }
      const DWORD code = GetLastError();
      // Una carpeta no se deja renombrar mientras otro proceso tenga abierto cualquier archivo suyo, como el antivirus que analiza los recién escritos (H-58).
      if (!IsTransient(code) || attempt == FOLDER_ATTEMPTS) {
        ThrowIo(to, "cannot receive the folder " + Text::PathToUtf8(from) + " (Windows error " + std::to_string(code) + ")");
      }
      std::this_thread::sleep_for(25ms);
    }
#else
    std::error_code ec;
    std::filesystem::rename(from, to, ec);
    if (ec) {
      ThrowIo(to, "cannot receive the folder " + Text::PathToUtf8(from) + " (" + ec.message() + ")");
    }
#endif
  }

  bool ExistsExactCase(const std::filesystem::path &root, std::string_view relative) {
    std::filesystem::path current = root;
    while (!relative.empty()) {
      const std::size_t slash = relative.find('/');
      const std::string_view name = relative.substr(0, slash);
      relative = slash == std::string_view::npos ? std::string_view() : relative.substr(slash + 1);

      // Windows encuentra "rules.h" al pedir "Rules.h": se compara el nombre real del directorio.
      bool found = false;
      std::error_code ec;
      for (std::filesystem::directory_iterator it(current, ec), end; !ec && it != end; it.increment(ec)) {
        if (Text::PathToUtf8(it->path().filename()) == name) {
          current = it->path();
          found = true;
          break;
        }
      }
      if (!found) {
        return false;
      }
    }
    return true;
  }

  bool RemoveTree(const std::filesystem::path &path) {
#ifdef _WIN32
    // Sin std::filesystem::remove_all: en Windows no llega a más de 260 caracteres y, si algo no se deja borrar, no vuelve.
    const std::wstring extended = ExtendedPath(path);
    for (int attempt = 0;; ++attempt) {
      if (RemoveExtended(extended)) {
        return true;
      }
      // Un archivo que otro proceso tiene abierto un instante, como el antivirus, deja la carpeta a medias: se reintenta (H-58).
      if (attempt == REMOVE_ATTEMPTS) {
        return false;
      }
      std::this_thread::sleep_for(25ms);
    }
#else
    std::error_code ec;
    std::filesystem::remove_all(path, ec); // no sigue enlaces simbólicos
    return !std::filesystem::exists(std::filesystem::symlink_status(path, ec));
#endif
  }

  bool IsLink(const std::filesystem::path &path) {
#ifdef _WIN32
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0; // enlaces y uniones
#else
    std::error_code ec;
    return std::filesystem::is_symlink(path, ec);
#endif
  }

  ExclusiveLock::ExclusiveLock(const std::filesystem::path &path, std::string_view label,
                               std::chrono::milliseconds wait) {
    CreateParent(path);
    const auto deadline = std::chrono::steady_clock::now() + wait;
    while (true) {
      auto attempt = std::make_unique<FileLock>(path);
      if (attempt->Held()) {
        lock_ = std::move(attempt);
        return;
      }
      bool retry = attempt->Busy();
#ifdef _WIN32
      // El dueño anterior acaba de cerrar y el archivo sigue pendiente de borrado: es cuestión de milisegundos.
      retry = retry || attempt->Error().value() == ERROR_ACCESS_DENIED;
#endif
      if (!retry) {
        ThrowIo(path, "cannot take the " + std::string(label) + " lock (" + attempt->Error().message() + ")");
      }
      if (std::chrono::steady_clock::now() >= deadline) {
        throw Failure(FailureKind::Conflict,
                      {{Text::PathToUtf8(path), "",
                        "another writer holds the " + std::string(label) + " lock; retry when it finishes"}});
      }
      std::this_thread::sleep_for(20ms);
    }
  }

  ExclusiveLock::~ExclusiveLock() = default;
} // namespace AeProject::Files
