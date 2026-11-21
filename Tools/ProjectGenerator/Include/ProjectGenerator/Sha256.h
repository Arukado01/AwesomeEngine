#pragma once

#include "Utils/Sha256.h"

// ae-project usa la misma implementación que el motor (ae_sha256): huellas idénticas en el generador y en el Character System.
namespace AeProject {
  using ::Sha256;
  using ::Sha256Hex;
} // namespace AeProject
