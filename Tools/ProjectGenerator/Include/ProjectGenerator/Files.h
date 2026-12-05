#pragma once

#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

class FileLock; // utilidad del motor en su biblioteca mínima ae_file_lock; no se enlaza awesome_engine

// Operaciones de archivo con errores explicados; nada aquí borra datos del autor.
namespace AeProject::Files {
  std::optional<std::string> Read(const std::filesystem::path &path); // vacío si no existe; lanza si no se puede leer
  void Write(const std::filesystem::path &path, std::string_view bytes); // crea o sustituye el archivo, con sus carpetas
  bool PublishNew(const std::filesystem::path &from, const std::filesystem::path &to); // renombra sin sobrescribir; false si el destino existe
  void Replace(const std::filesystem::path &from, const std::filesystem::path &to); // sustitución atómica dentro del mismo volumen
  void MoveFolder(const std::filesystem::path &from, const std::filesystem::path &to); // renombra una carpeta a un destino que no existe; lanza si no puede
  bool ExistsExactCase(const std::filesystem::path &root, std::string_view relative); // existe con esa capitalización exacta
  bool RemoveTree(const std::filesystem::path &path); // sin seguir enlaces y con rutas largas; true si ya no existe
  bool IsLink(const std::filesystem::path &path); // enlace simbólico o punto de montaje (unión de Windows): no se sigue ni se mueve

  // Bloqueo exclusivo con espera acotada: reintenta mientras otro escritor lo tenga.
  class ExclusiveLock {
  private:
    std::unique_ptr<FileLock> lock_; // el sistema lo libera si el proceso muere

  public:
    ExclusiveLock(const std::filesystem::path &path, std::string_view label, std::chrono::milliseconds wait);
    ~ExclusiveLock();

    ExclusiveLock(const ExclusiveLock &) = delete; // un bloqueo copiado serían dos dueños
    ExclusiveLock &operator=(const ExclusiveLock &) = delete;
  };
} // namespace AeProject::Files
