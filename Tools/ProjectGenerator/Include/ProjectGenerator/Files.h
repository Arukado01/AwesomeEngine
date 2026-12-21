#pragma once

#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

class FileLock; // de ae_file_lock, sin enlazar awesome_engine

// Operaciones de archivo que nunca borran datos del autor.
namespace AeProject::Files {
  std::optional<std::string> Read(const std::filesystem::path &path); // vacío si no existe, lanza si no se lee
  void Write(const std::filesystem::path &path, std::string_view bytes); // crea o sustituye el archivo, con sus carpetas
  bool PublishNew(const std::filesystem::path &from, const std::filesystem::path &to); // renombra sin sobrescribir, false si existe
  void Replace(const std::filesystem::path &from, const std::filesystem::path &to); // sustitución atómica dentro del mismo volumen
  void MoveFolder(const std::filesystem::path &from, const std::filesystem::path &to); // renombra a un destino nuevo o lanza
  void CopyTree(const std::filesystem::path &from, const std::filesystem::path &to); // copia la carpeta o lanza si una ruta no cabe
  void CopyNew(const std::filesystem::path &from, const std::filesystem::path &to); // copia a un destino nuevo con sus carpetas
  bool ExistsExactCase(const std::filesystem::path &root, std::string_view relative); // existe con esa capitalización exacta
  bool RemoveTree(const std::filesystem::path &path); // sin enlaces y con rutas largas, true si ya no está
  bool IsLink(const std::filesystem::path &path); // enlace o montaje, ni se sigue ni se mueve

  // Bloqueo exclusivo que reintenta con espera acotada.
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
