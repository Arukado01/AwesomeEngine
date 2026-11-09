#pragma once

#include <cstdint>
#include <filesystem>
#include <system_error>

// Garantiza un solo escritor a la vez; el SO libera el bloqueo si el proceso muere.
class FileLock {
private:
  std::intptr_t native_ = -1; // HANDLE en Windows, descriptor de archivo en otros sistemas
  bool busy_ = false; // true si falló porque otro escritor ya tiene el bloqueo
  std::error_code error_; // motivo concreto del fallo de bloqueo

public:
  explicit FileLock(const std::filesystem::path &path); // intenta tomar el bloqueo sobre path
  ~FileLock(); // libera el bloqueo si se llegó a tomar

  FileLock(const FileLock &) = delete; // una llave copiada serían dos dueños
  FileLock &operator=(const FileLock &) = delete;

  bool Held() const { return native_ != -1; } // true si este objeto tiene el bloqueo
  bool Busy() const { return busy_; } // true si otro proceso lo tiene
  const std::error_code &Error() const { return error_; } // detalle del último fallo
};
