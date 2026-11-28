#include "Utils/FrameProfiler.h"

#include <cstdio>
#include <cstdlib>

// Abre el CSV solo si AE_FRAME_LOG da una ruta.
FrameProfiler::FrameProfiler() {
  const char *path = std::getenv("AE_FRAME_LOG"); // Ruta del CSV
  if (!path || !*path) {
    return; // sin ruta, apagado
  }

  // Cada ejecución empieza un archivo nuevo.
  out_.open(path, std::ios::out | std::ios::trunc);
  if (!out_) {
    std::fprintf(stderr, "FrameProfiler: no se pudo abrir %s\n", path);
    return; // Si falla la apertura, se comporta como desactivado
  }

  start_ = Clock::now(); // Referencia para tMs (tiempo desde el arranque)
  previous_ = start_; // Referencia para ms (intervalo entre frames)
  out_ << "frame,tMs,ms\n"; // Cabecera del CSV
}

// Vuelca lo que quede al cerrar.
FrameProfiler::~FrameProfiler() {
  if (out_) {
    out_.flush();
  }
}

// Anota un frame en el CSV.
void FrameProfiler::Frame() {
  if (!out_) {
    return;
  }

  // Reloj monotónico que no salta si cambia la hora.
  const auto now = Clock::now();

  // Tiempo desde el arranque.
  const double tMs =
      std::chrono::duration<double, std::milli>(now - start_).count();

  // Tiempo desde el frame anterior.
  const double ms =
      std::chrono::duration<double, std::milli>(now - previous_).count();

  previous_ = now; // El siguiente frame se mide desde este instante
  out_ << frame_++ << ',' << tMs << ',' << ms << '\n'; // Una fila por frame
}
