#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Sockets TCP del sistema para ae-rooms y sus pruebas: IPv4, no bloqueantes y vigilados con poll (WSAPoll en Windows). Sin SFML.
namespace AeRooms::Net {
  using Handle = std::intptr_t; // SOCKET en Windows, descriptor en POSIX
  inline constexpr Handle Invalid = -1;
  inline constexpr std::uint32_t Loopback = 0x7F000001; // 127.0.0.1 en orden de host

  enum class Io {
    Done, // se leyó o se escribió algo
    WouldBlock, // ahora no hay nada que leer o no cabe nada más
    Closed, // el otro lado cerró ordenadamente
    Failed // error de la conexión: se da por perdida
  };

  // Un socket que vigilar en Poll: lo que se espera y lo que pasó.
  struct Watch {
    Handle socket = Invalid;
    bool read = false; // esperar datos o un cierre
    bool write = false; // esperar sitio para escribir
    bool readable = false; // Poll: hay algo que leer (o el otro cerró)
    bool writable = false; // Poll: cabe algo más
    bool broken = false; // Poll: error o conexión colgada
  };

  bool Startup(); // prepara la red del sistema una sola vez: WSAStartup en Windows, SIGPIPE ignorado en POSIX
  std::optional<std::uint32_t> ParseIpv4(std::string_view text); // "a.b.c.d" estricto, en orden de host
  std::string FormatIpv4(std::uint32_t address);
  std::optional<std::uint32_t> Resolve(std::string_view host); // IPv4 escrita o la primera IPv4 del nombre por el DNS del sistema; bloquea

  Handle Listen(std::uint32_t address, std::uint16_t port, int backlog, std::string &error); // escucha no bloqueante
  std::uint16_t LocalPort(Handle socket);
  Handle Accept(Handle listener, std::uint32_t &address); // Invalid si no hay ninguna esperando; la aceptada es no bloqueante
  // Conecta esperando como mucho timeoutMilliseconds; from: IPv4 local de origen, 0 la que elija el sistema. Queda no bloqueante.
  Handle Connect(std::uint32_t address, std::uint16_t port, int timeoutMilliseconds, std::string &error, std::uint32_t from = 0);
  void Tune(Handle socket, int sendBuffer); // sin Nagle, keepalive, plazo de envío en Linux y búfer de envío del núcleo (0: el del sistema)
  Io Receive(Handle socket, char *buffer, std::size_t size, std::size_t &received);
  Io Send(Handle socket, const char *data, std::size_t size, std::size_t &sent);
  void ShutdownWrite(Handle socket); // no se enviará nada más: el otro lado lee el final de la conexión
  void Close(Handle socket);
  int Poll(std::vector<Watch> &watches, int timeoutMilliseconds); // cuántos tienen algo; -1 si el sistema falla
} // namespace AeRooms::Net
