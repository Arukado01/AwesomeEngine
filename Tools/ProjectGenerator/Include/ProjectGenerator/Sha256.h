#pragma once

#include "Utils/Sha256.h"

// El generador usa el SHA-256 del motor, con huellas idénticas.
namespace AeProject {
  using ::Sha256;
  using ::Sha256Hex;
} // namespace AeProject
