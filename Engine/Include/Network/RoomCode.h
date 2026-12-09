#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

// Código de sala para dictarlo o copiarlo: la IPv4 y el puerto del anfitrión con una comprobación (AE_ENABLE_LAN).
namespace Network {
  // "XXXX-XXXX-XXXX": 4 bytes de dirección, 2 de puerto y 12 bits de comprobación en base 32 sin letras confundibles (ni I, ni L, ni O, ni U).
  // Vacío si ipv4 no es una IPv4 en decimal con puntos o port es 0.
  std::string EncodeRoomCode(std::string_view ipv4, std::uint16_t port);
  // Acepta el código (en mayúsculas o minúsculas, con o sin guiones o espacios; I y L valen 1 y O vale 0) o "a.b.c.d" / "a.b.c.d:puerto" (sin puerto, DefaultPort).
  // Vacío si la comprobación no cuadra, el puerto es 0 o el texto no es ninguna de las dos formas.
  std::optional<std::pair<std::string, std::uint16_t>> DecodeRoomCode(std::string_view text);
} // namespace Network
