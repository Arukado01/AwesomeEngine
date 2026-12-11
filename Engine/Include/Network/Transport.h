#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// Transportes de una partida en red.
namespace Network {
  using PeerId = std::uint32_t;
  inline constexpr PeerId HostPeer = 1; // número del anfitrión
  inline constexpr PeerId FirstGuest = 2; // primer número de invitado

  enum class Role { Offline, Host, Guest };
  enum class EventKind {
    Connected, // entró un invitado o se conectó al anfitrión
    Message, // llegó un mensaje completo de peer
    Disconnected, // se cerró una conexión
    Failed // no se pudo hospedar o unirse
  };

  struct Event {
    EventKind kind = EventKind::Message;
    PeerId peer = 0; // participante, 0 si no es de uno
    std::string data; // mensaje o motivo para el jugador
  };

  // Límites que desconectan a quien los pasa.
  struct Limits {
    std::size_t guests = 3; // invitados a la vez
    std::size_t messageBytes = 512 * 1024; // tamaño máximo de un mensaje
    std::size_t queuedBytes = 8 * 1024 * 1024; // bytes pendientes por participante
    std::size_t events = 4096; // eventos sin recoger
    std::size_t messagesPerUpdate = 512; // mensajes que se leen de cada participante en un Update
    std::size_t bytesPerUpdate = 8 * 1024 * 1024; // bytes por conexión en cada Update
    float connectSeconds = 8.f; // plazo para conectar
    float partialSeconds = 8.f; // plazo para completar un mensaje empezado
  };

  // Transporte que usa la sesión de un juego.
  class Transport {
  public:
    virtual ~Transport() = default;

    virtual void Stop() = 0; // cierra todo
    virtual void Disconnect(PeerId peer, std::string_view reason) = 0; // desconecta a un participante con un motivo
    virtual void Update() = 0; // conecta, recibe y envía sin bloquear
    virtual bool Send(PeerId peer, std::string_view data) = 0; // false si no se pudo enviar
    virtual bool Broadcast(std::string_view data) = 0; // envía a todos, comprimiendo una vez
    virtual std::vector<Event> Drain() = 0; // eventos desde la última llamada, en orden

    virtual Role GetRole() const = 0;
    virtual std::vector<PeerId> Peers() const = 0; // participantes conectados, en orden
    virtual std::size_t Queued(PeerId peer) const = 0; // bytes que aún esperan a enviarse a peer
    virtual const std::string &Status() const = 0; // estado en español para la interfaz
    virtual const Limits &GetLimits() const = 0;
  };
} // namespace Network
