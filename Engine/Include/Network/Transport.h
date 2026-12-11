#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// Lo común a los transportes de mensajes de una partida en red (AE_ENABLE_LAN): el directo (LanTransport) y el del punto de encuentro (RelayTransport).
// Solo mueven mensajes; el protocolo, la autoridad y la réplica son del juego.
namespace Network {
  using PeerId = std::uint32_t;
  inline constexpr PeerId HostPeer = 1; // el anfitrión visto desde un invitado (y el identificador de jugador del propio anfitrión)
  inline constexpr PeerId FirstGuest = 2; // el anfitrión numera a los invitados desde aquí: el menor libre (2, 3, 4)

  enum class Role { Offline, Host, Guest };
  enum class EventKind {
    Connected, // un invitado entró (anfitrión) o se completó la conexión con el anfitrión (invitado)
    Message, // llegó un mensaje completo de peer
    Disconnected, // se cerró una conexión que estaba establecida; data dice por qué
    Failed // no se pudo hospedar o unirse; data dice por qué
  };

  struct Event {
    EventKind kind = EventKind::Message;
    PeerId peer = 0; // 0 si el aviso no es de un participante (por ejemplo, no se pudo abrir el puerto o publicar la sala)
    std::string data; // el mensaje o el motivo, en español para enseñarlo al jugador
  };

  // Límites de recursos: lo que pasa de ellos desconecta al participante que lo provoca, nunca bloquea ni crece sin fin.
  struct Limits {
    std::size_t guests = 3; // invitados a la vez; el siguiente se rechaza
    std::size_t messageBytes = 512 * 1024; // tamaño máximo de un mensaje sin comprimir, al enviar y al recibir
    std::size_t queuedBytes = 8 * 1024 * 1024; // bytes pendientes de envío por participante; pasarlos lo desconecta
    std::size_t events = 4096; // eventos sin recoger; los mensajes que no caben desconectan a quien los envía
    std::size_t messagesPerUpdate = 512; // mensajes que se leen de cada participante en un Update
    std::size_t bytesPerUpdate = 8 * 1024 * 1024; // bytes que se leen y se escriben por conexión en un Update
    float connectSeconds = 8.f; // plazo para resolver el nombre y completar la conexión al unirse
    float partialSeconds = 8.f; // plazo para completar un mensaje empezado
  };

  // Lo que usa la sesión de un juego: los mismos eventos, números y motivos por cualquiera de los dos caminos.
  class Transport {
  public:
    virtual ~Transport() = default;

    virtual void Stop() = 0; // cierra todo y descarta los eventos pendientes; los demás ven Disconnected
    virtual void Disconnect(PeerId peer, std::string_view reason) = 0; // cierra con un participante; se le avisa con el motivo y aquí llega Disconnected
    virtual void Update() = 0; // conecta, recibe y envía; nunca bloquea
    virtual bool Send(PeerId peer, std::string_view data) = 0; // false si no está conectado, el mensaje está vacío o es demasiado grande, o su cola se desborda (y se desconecta)
    virtual bool Broadcast(std::string_view data) = 0; // a todos los conectados (el invitado, al anfitrión); comprime una sola vez
    virtual std::vector<Event> Drain() = 0; // eventos desde la última llamada, en orden

    virtual Role GetRole() const = 0;
    virtual std::vector<PeerId> Peers() const = 0; // participantes conectados, en orden
    virtual std::size_t Queued(PeerId peer) const = 0; // bytes que aún esperan a enviarse a peer
    virtual const std::string &Status() const = 0; // estado en español para la interfaz
    virtual const Limits &GetLimits() const = 0;
  };
} // namespace Network
