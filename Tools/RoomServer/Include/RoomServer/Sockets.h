#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Sockets TCP IPv4 no bloqueantes vigilados con poll.
namespace AeRooms::Net {
  using Handle = std::intptr_t; // SOCKET en Windows, descriptor en POSIX
  inline constexpr Handle Invalid = -1;
  inline constexpr std::uint32_t Loopback = 0x7F000001; // 127.0.0.1 en orden de host

  enum class Io {
    Done, // se leyó o se escribió algo
    WouldBlock, // nada que leer o no cabe más
    Closed, // el otro lado cerró ordenadamente
    Failed // error, se da por perdida
  };

  // Socket vigilado con lo esperado y lo ocurrido.
  struct Watch {
    Handle socket = Invalid;
    bool read = false; // esperar datos o un cierre
    bool write = false; // esperar sitio para escribir
    bool readable = false; // Poll ve algo que leer o un cierre
    bool writable = false; // Poll ve que cabe algo más
    bool broken = false; // Poll ve error o conexión colgada
  };

  bool Startup(); // prepara la red una vez, WSAStartup o SIGPIPE ignorado
  std::optional<std::uint32_t> ParseIpv4(std::string_view text); // "a.b.c.d" estricto, en orden de host
  std::string FormatIpv4(std::uint32_t address);
  std::optional<std::uint32_t> Resolve(std::string_view host); // IPv4 escrita o la primera del DNS, bloquea

  Handle Listen(std::uint32_t address, std::uint16_t port, int backlog, std::string &error); // escucha no bloqueante
  std::uint16_t LocalPort(Handle socket);
  Handle Accept(Handle listener, std::uint32_t &address); // Invalid si no hay ninguna, no bloqueante
  // Conecta con plazo y queda no bloqueante.
  Handle Connect(std::uint32_t address, std::uint16_t port, int timeoutMilliseconds, std::string &error, std::uint32_t from = 0);
  void Tune(Handle socket, int sendBuffer); // sin Nagle, con keepalive, plazo y búfer de envío
  Io Receive(Handle socket, char *buffer, std::size_t size, std::size_t &received);
  Io Send(Handle socket, const char *data, std::size_t size, std::size_t &sent);
  void ShutdownWrite(Handle socket); // no se enviará más, el otro ve el final
  void Close(Handle socket);
  int Poll(std::vector<Watch> &watches, int timeoutMilliseconds); // cuántos tienen algo, -1 si falla
} // namespace AeRooms::Net
