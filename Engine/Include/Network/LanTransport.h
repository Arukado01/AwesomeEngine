#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// Transporte TCP opcional (AE_ENABLE_LAN): un equipo hospeda y los demás se unen, en la red local o por internet.
// Solo mueve mensajes; el protocolo, la autoridad y la réplica son del juego.
namespace Network {
  using PeerId = std::uint32_t;
  inline constexpr PeerId HostPeer = 1; // el anfitrión visto desde un invitado (y el identificador de jugador del propio anfitrión)
  inline constexpr PeerId FirstGuest = 2; // el anfitrión numera a los invitados desde aquí: el menor libre (2, 3, 4)
  inline constexpr std::uint16_t DefaultPort = 55031;

  enum class Role { Offline, Host, Guest };
  enum class EventKind {
    Connected, // un invitado entró (anfitrión) o se completó la conexión con el anfitrión (invitado)
    Message, // llegó un mensaje completo de peer
    Disconnected, // se cerró una conexión que estaba establecida; data dice por qué
    Failed // no se pudo hospedar o unirse; data dice por qué
  };

  struct Event {
    EventKind kind = EventKind::Message;
    PeerId peer = 0; // 0 si el aviso no es de un participante (por ejemplo, no se pudo abrir el puerto)
    std::string data; // el mensaje o el motivo, en español para enseñarlo al jugador
  };

  // Límites de recursos: lo que pasa de ellos desconecta al participante que lo provoca, nunca bloquea ni crece sin fin.
  struct Limits {
    std::size_t guests = 3; // invitados a la vez; el siguiente se rechaza
    std::size_t messageBytes = 512 * 1024; // tamaño máximo de un mensaje sin comprimir, al enviar y al recibir
    std::size_t queuedBytes = 8 * 1024 * 1024; // bytes pendientes de envío por participante; pasarlos lo desconecta
    std::size_t events = 4096; // eventos sin recoger; los mensajes que no caben desconectan a quien los envía
    std::size_t messagesPerUpdate = 512; // mensajes que se leen de cada participante en un Update
    std::size_t bytesPerUpdate = 8 * 1024 * 1024; // bytes que se leen y se escriben por participante en un Update
    float connectSeconds = 8.f; // plazo para resolver el nombre y completar la conexión al unirse
    float partialSeconds = 8.f; // plazo para completar un mensaje empezado
  };

  class LanTransport {
  public:
    explicit LanTransport(Limits limits = {});
    ~LanTransport();
    LanTransport(const LanTransport &) = delete;
    LanTransport &operator=(const LanTransport &) = delete;

    bool Host(std::uint16_t port = DefaultPort, std::string_view bindAddress = "0.0.0.0"); // puerto 0: uno libre (GetPort); las pruebas usan "127.0.0.1"
    bool Join(std::string_view address, std::uint16_t port = DefaultPort); // IPv4 o nombre de equipo; la conexión sigue en Update
    void Stop(); // cierra todo y descarta los eventos pendientes; los demás ven Disconnected
    void Disconnect(PeerId peer, std::string_view reason); // cierra con un participante; se le avisa con el motivo y aquí llega Disconnected
    void Update(); // acepta, completa conexiones, recibe y envía; nunca bloquea
    bool Send(PeerId peer, std::string_view data); // false si no está conectado, el mensaje está vacío o es demasiado grande, o su cola se desborda (y se desconecta)
    bool Broadcast(std::string_view data); // a todos los conectados (el invitado, al anfitrión); comprime una sola vez
    std::vector<Event> Drain(); // eventos desde la última llamada, en orden

    Role GetRole() const;
    std::uint16_t GetPort() const; // anfitrión: el puerto que escucha; invitado: el del anfitrión
    std::vector<PeerId> Peers() const; // participantes conectados, en orden
    std::size_t Queued(PeerId peer) const; // bytes que aún esperan a enviarse a peer
    const std::string &Status() const; // estado en español para la interfaz
    const Limits &GetLimits() const;

  private:
    struct State;
    std::unique_ptr<State> state_;
  };

  std::string LocalAddress(); // la IPv4 de este equipo en su red ("" si no tiene); no envía nada
} // namespace Network
