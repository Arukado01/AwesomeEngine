#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace AeProject {
  // SHA-256 incremental (FIPS 180-4): huellas de descriptores, catálogo y archivos publicados.
  class Sha256 {
  private:
    std::array<std::uint32_t, 8> state_; // h0..h7 del estándar
    std::array<unsigned char, 64> block_{}; // bloque que todavía no se ha procesado
    std::size_t used_ = 0; // bytes ocupados en block_
    std::uint64_t length_ = 0; // bytes totales recibidos

    void Compress(const unsigned char *block); // mezcla un bloque de 64 bytes en el estado

  public:
    Sha256();

    void Update(std::string_view bytes); // añade bytes al cálculo
    std::string HexDigest(); // termina el cálculo y devuelve 64 dígitos hexadecimales en minúscula
  };

  std::string Sha256Hex(std::string_view bytes); // huella de un bloque completo
} // namespace AeProject
