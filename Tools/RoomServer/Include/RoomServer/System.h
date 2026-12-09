#pragma once

#include <cstddef>
#include <cstdint>

// Lo que ae-rooms pide al sistema fuera de los sockets: azar seguro, relojes, lo que gasta el proceso y la orden de parar.
namespace AeRooms::System {
  // CPU y memoria del proceso, para la línea de cifras y la sonda de carga.
  struct Usage {
    double cpuSeconds = 0.0; // de usuario y de sistema desde que arrancó
    std::uint64_t residentBytes = 0; // memoria residente ahora
  };

  bool RandomBytes(void *buffer, std::size_t size); // del generador seguro del sistema: getrandom en Linux, BCryptGenRandom en Windows
  double MonotonicSeconds(); // reloj que solo avanza
  std::int64_t UnixSeconds(); // hora UTC
  Usage ProcessUsage();
  void WatchStopSignals(); // SIGTERM y SIGINT, o Ctrl+C y cerrar la consola en Windows, piden parar
  bool StopRequested();
  void PrepareConsole(); // en Windows la consola enseña UTF-8, como los nombres de sala del registro
} // namespace AeRooms::System
