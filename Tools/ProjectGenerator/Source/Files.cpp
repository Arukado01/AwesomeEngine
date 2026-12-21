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

#ifdef _WIN32
    constexpr std::size_t FILE_PATH_LIMIT = 259; // límite de Windows para la ruta de un archivo
    constexpr std::size_t FOLDER_PATH_LIMIT = 247; // límite de una carpeta, con sitio para un nombre corto

    // Ruta completa desde la unidad.
    std::filesystem::path FullPath(const std::filesystem::path &path) {
      std::error_code ec;
      std::filesystem::path full = std::filesystem::absolute(path, ec);
      return ec ? path : full;
    }
#endif

    // Por qué una ruta no cabe y qué hacer.
    std::string LengthNote(const std::filesystem::path &path, bool folder) {
#ifdef _WIN32
      const std::size_t length = FullPath(path).native().size();
      const std::size_t limit = folder ? FOLDER_PATH_LIMIT : FILE_PATH_LIMIT;
      if (length > limit) {
        return "its path has " + std::to_string(length) + " characters and Windows allows " + std::to_string(limit) + (folder ? " for a folder" : "") +
               "; the project needs a shorter folder";
      }
#else
      (void)path;
      (void)folder;
#endif
      return {};
    }

    // Añade longitud y límite cuando la ruta no cabe.
    [[noreturn]] void ThrowIo(const std::filesystem::path &path, std::string cause, bool folder = false) {
      if (const std::string note = LengthNote(path, folder); !note.empty()) {
        cause += ": " + note;
      }
      throw Failure(FailureKind::Io, {{Text::PathToUtf8(path), "", std::move(cause)}});
    }

    void CreateParent(const std::filesystem::path &path) {
      if (!path.has_parent_path()) {
        return;
      }
      std::error_code ec;
      std::filesystem::create_directories(path.parent_path(), ec);
      if (ec) {
        ThrowIo(path.parent_path(), "cannot create the folder (" + ec.message() + ")", true);
      }
    }

#ifdef _WIN32
    // Reintenta si un antivirus retiene el destino un instante.
    bool IsTransient(DWORD code) { return code == ERROR_SHARING_VIOLATION || code == ERROR_ACCESS_DENIED; }

    constexpr int REMOVE_ATTEMPTS = 40; // un segundo de reintentos al borrar, por el antivirus
    constexpr int FOLDER_ATTEMPTS = 80; // unos dos segundos de reintentos al mover una carpeta

    // Ruta con prefijo extendido para pasar de 260 caracteres.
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

    // Borra sin seguir enlaces, true si ya no existe.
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
      // Sin MOVEFILE_REPLACE_EXISTING no pisa un destino existente.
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
    // Con link, un destino existente da EEXIST y no se pisa.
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
      // Sin MOVEFILE_REPLACE_EXISTING no pisa un destino existente.
      if (MoveFileExW(from.c_str(), to.c_str(), 0)) {
        return;
      }
      const DWORD code = GetLastError();
      // Reintenta mientras otro proceso retenga un archivo de la carpeta.
      if (!IsTransient(code) || attempt == FOLDER_ATTEMPTS) {
        ThrowIo(to, "cannot receive the folder " + Text::PathToUtf8(from) + " (Windows error " + std::to_string(code) + ")", true);
      }
      std::this_thread::sleep_for(25ms);
    }
#else
    std::error_code ec;
    std::filesystem::rename(from, to, ec);
    if (ec) {
      ThrowIo(to, "cannot receive the folder " + Text::PathToUtf8(from) + " (" + ec.message() + ")", true);
    }
#endif
  }

  void CopyTree(const std::filesystem::path &from, const std::filesystem::path &to) {
    namespace fs = std::filesystem;
    std::error_code ec;
#ifdef _WIN32
    // Mide antes de escribir para no copiar a medias.
    const fs::path target = FullPath(to);
    fs::path worst;
    bool worstIsFolder = false;
    std::size_t excess = 0;
    const auto measure = [&](const fs::path &path, bool folder) {
      const std::size_t length = path.native().size();
      const std::size_t limit = folder ? FOLDER_PATH_LIMIT : FILE_PATH_LIMIT;
      if (length > limit && length - limit > excess) {
        excess = length - limit;
        worst = path;
        worstIsFolder = folder;
      }
    };
    measure(target, true);
    for (fs::recursive_directory_iterator it(from, ec), end; !ec && it != end; it.increment(ec)) {
      std::error_code kind;
      measure(target / it->path().lexically_relative(from), it->is_directory(kind));
    }
    if (ec) {
      ThrowIo(from, "cannot be listed (" + ec.message() + ")", true);
    }
    if (excess > 0) {
      ThrowIo(worst, "cannot be created", worstIsFolder); // el que más se pasa dice cuánto acortar
    }
#endif
    fs::create_directories(to, ec);
    if (ec) {
      ThrowIo(to, "cannot create the folder (" + ec.message() + ")", true);
    }
    // No copia enlaces para que nada apunte al origen.
    fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::skip_symlinks, ec);
    if (ec) {
      ThrowIo(to, "cannot receive a copy of " + Text::PathToUtf8(from) + " (" + ec.message() + ")", true);
    }
  }

  void CopyNew(const std::filesystem::path &from, const std::filesystem::path &to) {
    CreateParent(to);
    std::error_code ec;
    if (!std::filesystem::copy_file(from, to, ec)) {
      ThrowIo(to, "cannot receive a copy of " + Text::PathToUtf8(from) + " (" + ec.message() + ")");
    }
  }

  bool ExistsExactCase(const std::filesystem::path &root, std::string_view relative) {
    std::filesystem::path current = root;
    while (!relative.empty()) {
      const std::size_t slash = relative.find('/');
      const std::string_view name = relative.substr(0, slash);
      relative = slash == std::string_view::npos ? std::string_view() : relative.substr(slash + 1);

      // Compara el nombre real porque Windows ignora mayúsculas.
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
    // Sin remove_all, que falla con rutas largas en Windows.
    const std::wstring extended = ExtendedPath(path);
    for (int attempt = 0;; ++attempt) {
      if (RemoveExtended(extended)) {
        return true;
      }
      // Reintenta si otro proceso retiene un archivo un instante.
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
      // El archivo aún está pendiente de borrado, cuestión de milisegundos.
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
