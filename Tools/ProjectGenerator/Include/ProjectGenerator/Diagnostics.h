#pragma once

#include <stdexcept>
#include <string>
#include <vector>

namespace AeProject {
  // Problema con archivo, campo y causa.
  struct Problem {
    std::string file; // ruta relativa a la raíz del proyecto o del catálogo
    std::string field; // campo o argumento como "enable[0]", vacío si es todo
    std::string cause; // explicación en inglés como la herramienta
  };

  std::string Format(const Problem &problem); // archivo, campo y causa en una línea

  // Tipos de fallo, cada uno con su código de salida.
  enum class FailureKind {
    Invalid, // entrada o catálogo inválidos, nada escrito
    Conflict, // datos ajenos o cambiados, se conservan tal cual
    Io, // el sistema de archivos rechazó una operación
  };

  // Corta la operación con todos los problemas hallados.
  class Failure : public std::runtime_error {
  private:
    FailureKind kind_; // qué familia de fallo es
    std::vector<Problem> problems_; // uno por cada causa detectada

  public:
    Failure(FailureKind kind, std::vector<Problem> problems);

    FailureKind Kind() const { return kind_; }
    const std::vector<Problem> &Problems() const { return problems_; }
  };

  void ThrowIfAny(const std::vector<Problem> &problems, FailureKind kind = FailureKind::Invalid); // lanza si hay alguno
} // namespace AeProject
