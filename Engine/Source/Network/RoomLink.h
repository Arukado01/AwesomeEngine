#pragma once

#include "Network/RoomProtocol.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// Una conexión con el punto de encuentro (7C.2), la que comparten RelayTransport y RoomDirectory: el nombre por DNS en otro hilo,
// la conexión sin bloquear, el saludo, las tramas con su tope, los latidos y los plazos. No sabe nada de salas ni de mensajes de juego.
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
      Open, // llegó la bienvenida: intercambia tramas
      Closed // terminó; Problem dice por qué
    };

    RoomLink();
    ~RoomLink();
    RoomLink(const RoomLink &) = delete;
    RoomLink &operator=(const RoomLink &) = delete;

    // Empieza a conectar y saludará con hello; false, y Closed con el motivo, si la dirección no vale.
    bool Start(const RoomServerAddress &server, const HelloMessage &hello, float connectSeconds, float partialSeconds, std::size_t frameBytes, std::size_t queueBytes);
    // Conecta, saluda, lee y escribe sin bloquear; Ping, Pong y la bienvenida los atiende él; las demás tramas van a frames, como mucho maxFrames.
    void Update(std::vector<LinkFrame> &frames, std::size_t maxFrames, std::size_t maxBytes);
    bool Send(std::string frame, std::uint32_t tag = 0); // a la cola, con una etiqueta para contarla aparte; false si no está abierto o la cola pasaría de su tope
    std::size_t Discard(std::uint32_t tag); // quita de la cola las tramas con esa etiqueta que aún no empezaron a salir; devuelve sus bytes
    void Flush(float waitSeconds); // intenta vaciar la cola esperando como mucho eso: el último aviso antes de cerrar
    void Close(std::string_view problem); // corta: Closed con ese motivo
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
