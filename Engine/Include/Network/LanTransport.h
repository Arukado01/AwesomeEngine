#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// Transporte TCP opcional que solo mueve mensajes.
namespace Network {
  using PeerId = std::uint32_t;
  inline constexpr PeerId HostPeer = 1; // número del anfitrión
  inline constexpr PeerId FirstGuest = 2; // primer número de invitado
  inline constexpr std::uint16_t DefaultPort = 55031;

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

  class LanTransport {
  public:
    explicit LanTransport(Limits limits = {});
    ~LanTransport();
    LanTransport(const LanTransport &) = delete;
    LanTransport &operator=(const LanTransport &) = delete;

    bool Host(std::uint16_t port = DefaultPort, std::string_view bindAddress = "0.0.0.0"); // hospeda en un puerto, 0 para uno libre
    bool Join(std::string_view address, std::uint16_t port = DefaultPort); // se une a una IPv4 o nombre de equipo
    void Stop(); // cierra todo
    void Disconnect(PeerId peer, std::string_view reason); // desconecta a un participante con un motivo
    void Update(); // conecta, recibe y envía sin bloquear
    bool Send(PeerId peer, std::string_view data); // false si no se pudo enviar
    bool Broadcast(std::string_view data); // envía a todos, comprimiendo una vez
    std::vector<Event> Drain(); // eventos desde la última llamada, en orden

    Role GetRole() const;
    std::uint16_t GetPort() const; // puerto propio o del anfitrión
    std::vector<PeerId> Peers() const; // participantes conectados, en orden
    std::size_t Queued(PeerId peer) const; // bytes que aún esperan a enviarse a peer
    const std::string &Status() const; // estado en español para la interfaz
    const Limits &GetLimits() const;

  private:
    struct State;
    std::unique_ptr<State> state_;
  };

  std::string LocalAddress(); // IPv4 local, o vacía
} // namespace Network
