#pragma once

#include "ProjectGenerator/Diagnostics.h"

#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace AeProject {
  struct Catalog;
  struct Descriptor;

  // Opciones booleanas de CMake del directorio binario, por ejemplo AE_ENABLE_LAN=OFF.
  using Options = std::map<std::string, bool>;

  Options ParseOptions(const std::vector<std::string> &assignments, const Catalog &catalog,
                       std::vector<Problem> &problems); // "NOMBRE=ON|OFF"; las ausentes valen OFF
  std::string DescribeOptions(const Options &options); // "AE_ENABLE_LAN=OFF", estable para huellas y mensajes

  // Por qué una capacidad entra en el conjunto resuelto; plan lo muestra tal cual.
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
    std::vector<ResolvedModule> modules; // orden topológico; empates por ID ordinal
    std::vector<std::string> requiredOptions; // opciones que deben estar en ON, en orden ordinal
    std::vector<std::string> pendingOptions; // solo en modo plan: opciones requeridas que hoy están en OFF

    bool Contains(std::string_view id) const;
  };

  // Plan admite una opción pendiente; create y registry exigen que el build la satisfaga.
  enum class ResolveMode { Plan, Strict };

  std::string ReasonText(const ResolvedModule &module); // "required by profile minimal@1", "requested by the author"...

  // Resuelve el conjunto de capacidades del descriptor; un problema por cada causa, con archivo y campo.
  Resolution Resolve(const Descriptor &descriptor, const Catalog &catalog, const Options &options, ResolveMode mode,
                     std::vector<Problem> &problems);
} // namespace AeProject
