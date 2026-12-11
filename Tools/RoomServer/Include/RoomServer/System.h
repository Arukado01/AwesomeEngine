#pragma once

#include <cstddef>
#include <cstdint>

// Azar, relojes, consumo y orden de parar del sistema.
namespace AeRooms::System {
  // CPU y memoria del proceso para cifras y sonda.
  struct Usage {
    double cpuSeconds = 0.0; // de usuario y de sistema desde que arrancó
    std::uint64_t residentBytes = 0; // memoria residente ahora
  };

  bool RandomBytes(void *buffer, std::size_t size); // del generador seguro del sistema
  double MonotonicSeconds(); // reloj que solo avanza
  std::int64_t UnixSeconds(); // hora UTC
  Usage ProcessUsage();
  void WatchStopSignals(); // SIGTERM, SIGINT o Ctrl+C piden parar
  bool StopRequested();
  void PrepareConsole(); // la consola de Windows muestra UTF-8
} // namespace AeRooms::System
