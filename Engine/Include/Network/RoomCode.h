#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

// Códigos de sala para compartir la dirección del anfitrión.
namespace Network {
  // Código de sala con la IPv4, el puerto y una comprobación.
  std::string EncodeRoomCode(std::string_view ipv4, std::uint16_t port);
  // Lee un código de sala o una dirección.
  std::optional<std::pair<std::string, std::uint16_t>> DecodeRoomCode(std::string_view text);
} // namespace Network
