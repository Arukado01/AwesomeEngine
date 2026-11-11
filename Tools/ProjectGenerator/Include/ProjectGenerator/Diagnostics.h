#pragma once

#include <stdexcept>
#include <string>
#include <vector>

namespace AeProject {
  // Un problema concreto: dónde está (archivo y campo) y por qué falla, para arreglarlo sin depurar.
  struct Problem {
    std::string file; // ruta relativa a la raíz del proyecto o del catálogo
    std::string field; // campo JSON o argumento, por ejemplo "enable[0]"; vacío si afecta al archivo entero
    std::string cause; // explicación en inglés, como el resto de mensajes de la herramienta
  };

  std::string Format(const Problem &problem); // "archivo: field 'campo': causa"

  // Familias de fallo; cada una tiene su propio código de salida en la CLI.
  enum class FailureKind {
    Invalid, // entrada o catálogo inválidos: no se escribió nada
    Conflict, // el destino tiene datos ajenos o cambió durante la operación: se conservan tal cual
    Io, // el sistema de archivos rechazó una operación
  };

  // Corta la operación y transporta todos los problemas encontrados hasta ese punto.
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
