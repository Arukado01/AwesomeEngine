#pragma once

#include "ProjectGenerator/Diagnostics.h"

#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace AeProject {
  struct Catalog;
  struct Descriptor;

  // Opciones booleanas de CMake del directorio binario.
  using Options = std::map<std::string, bool>;

  Options ParseOptions(const std::vector<std::string> &assignments, const Catalog &catalog,
                       std::vector<Problem> &problems); // "NOMBRE=ON|OFF", las ausentes valen OFF
  std::string DescribeOptions(const Options &options); // "AE_ENABLE_LAN=OFF", estable para huellas y mensajes

  // Por qué entra cada capacidad resuelta.
  enum class Reason {
    Profile, // obligatoria por el perfil
    Author, // solicitada por el autor en enable
    Condition, // activada por enableWhen con su opción en ON
    Default, // predeterminada del perfil y no desactivada
    Dependency, // la arrastra otra capacidad por "requires"
  };

  struct ResolvedModule {
    std::string id; // capacidad
    Reason reason; // motivo de inclusión con mayor prioridad
    std::string via; // perfil, opción o capacidad dependiente que explica el motivo
  };

  struct Resolution {
    std::string profile; // clave exacta del perfil
    std::vector<ResolvedModule> modules; // orden topológico con empates por ID
    std::vector<std::string> requiredOptions; // opciones que deben estar en ON, en orden ordinal
    std::vector<std::string> pendingOptions; // solo en plan, opciones requeridas aún en OFF

    bool Contains(std::string_view id) const;
  };

  // Plan admite opciones pendientes, create y registry no.
  enum class ResolveMode { Plan, Strict };

  std::string ReasonText(const ResolvedModule &module); // "required by profile minimal@1", "requested by the author"...

  // Resuelve las capacidades con un problema por causa.
  Resolution Resolve(const Descriptor &descriptor, const Catalog &catalog, const Options &options, ResolveMode mode,
                     std::vector<Problem> &problems);
} // namespace AeProject
