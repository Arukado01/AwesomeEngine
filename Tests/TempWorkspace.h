#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>

namespace TestSupport {
  // Carpeta temporal aislada que pasa a ser el directorio de trabajo; al destruirse restaura el anterior y la borra.
  class TempWorkspace {
  private:
    std::filesystem::path original_; // directorio de trabajo que había antes del test
    std::filesystem::path root_; // sandbox desechable de este test

  public:
    explicit TempWorkspace(const std::string &prefix) : original_(std::filesystem::current_path()) {
      static std::uint64_t counter = 0; // desempata dos sandboxes creados en el mismo instante
      const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count(); // sello monotónico
      root_ = std::filesystem::temp_directory_path() /
              (prefix + "_" + std::to_string(stamp) + "_" + std::to_string(++counter)); // ruta única bajo %TEMP%
      std::filesystem::create_directories(root_ / "Content"); // imita la raíz que espera el motor
      std::filesystem::current_path(root_); // el proceso trabaja dentro del sandbox
    }

    ~TempWorkspace() {
      std::error_code ec; // un destructor no debe lanzar
      std::filesystem::current_path(original_, ec); // restaura el directorio original
      std::filesystem::remove_all(root_, ec); // borra todo el sandbox
    }

    TempWorkspace(const TempWorkspace &) = delete; // dos copias serían dos dueños del mismo sandbox
    TempWorkspace &operator=(const TempWorkspace &) = delete;

    const std::filesystem::path &Root() const { return root_; } // sandbox completo
    std::filesystem::path Content() const { return root_ / "Content"; } // carpeta que leen los gestores
  };
} // namespace TestSupport
