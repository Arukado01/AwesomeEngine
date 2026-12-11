#pragma once

#include "Network/RoomProtocol.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// Conexión con el servidor de salas.
namespace Network::Detail {
  // Una trama completa que llegó del punto de encuentro.
  struct LinkFrame {
    RoomFrame type = RoomFrame::Hello;
    std::string body; // sin longitud ni tipo
  };

  class RoomLink {
  public:
    enum class Stage {
      Idle, // sin conexión
      Resolving, // buscando la dirección del nombre
      Connecting, // la conexión TCP sigue en curso
      Greeting, // saludó y espera la bienvenida
      Open, // abierta
      Closed // terminó, Problem dice por qué
    };

    RoomLink();
    ~RoomLink();
    RoomLink(const RoomLink &) = delete;
    RoomLink &operator=(const RoomLink &) = delete;

    // Empieza a conectar.
    bool Start(const RoomServerAddress &server, const HelloMessage &hello, float connectSeconds, float partialSeconds, std::size_t frameBytes, std::size_t queueBytes);
    // Conecta, saluda y mueve tramas sin bloquear.
    void Update(std::vector<LinkFrame> &frames, std::size_t maxFrames, std::size_t maxBytes);
    bool Send(std::string frame, std::uint32_t tag = 0); // encola una trama
    std::size_t Discard(std::uint32_t tag); // quita de la cola las tramas de una etiqueta
    void Flush(float waitSeconds); // vacía la cola antes de cerrar
    void Close(std::string_view problem); // cierra con un motivo
    Stage GetStage() const;
    const std::string &Problem() const; // por qué terminó, en español
    const ServerTerms &Terms() const; // los plazos y topes de la bienvenida
    std::size_t Queued() const; // bytes en la cola
    std::size_t QueuedFor(std::uint32_t tag) const; // de ellos, los de las tramas con esa etiqueta

  private:
    struct State;
    std::unique_ptr<State> state_;
  };
} // namespace Network::Detail
