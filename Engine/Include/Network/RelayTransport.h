#pragma once

#include "Network/RoomProtocol.h"
#include "Network/Transport.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

// Transporte por el punto de encuentro (7C.2, AE_ENABLE_LAN): el dueño y cada invitado abren una conexión saliente con ae-rooms y él pasa sus tramas.
// Nadie abre puertos ni ve la IP de otro; da los eventos, números (2, 3, 4) y motivos de LanTransport, y los mensajes van comprimidos de punta a punta.
namespace Network {
  // Cómo va la sala en el punto de encuentro, para la interfaz.
  enum class RelayState {
    Offline, // sin sala
    Connecting, // resolviendo el nombre, conectando o saludando
    Entering, // el dueño espera su identificador; el invitado, entrar en la sala
    Open, // el dueño tiene su sala; el invitado está dentro
    Closed // terminó; Status dice por qué
  };

  class RelayTransport final : public Transport {
  public:
    explicit RelayTransport(Limits limits = {});
    ~RelayTransport() override;
    RelayTransport(const RelayTransport &) = delete;
    RelayTransport &operator=(const RelayTransport &) = delete;

    // Dueño: conecta, saluda y publica la sala; cada invitado llega como Connected(2..4). false si los datos no valen; lo demás sigue en Update y un fallo llega como Failed(0).
    bool Host(const RoomServerAddress &server, const GameKey &game, const RoomListing &listing);
    // Invitado: conecta, saluda y entra en la sala; Connected(HostPeer) al estar dentro. Un rechazo llega como Failed(HostPeer) con su motivo.
    bool Join(const RoomServerAddress &server, const GameKey &game, const RoomId &room);
    // Dueño: lo que dice la lista; sale como mucho dos veces por segundo y siempre con lo último. false sin sala o si los textos no valen.
    bool UpdateListing(const RoomListing &listing);
    bool Unpublish(); // dueño: la sala deja de salir en la lista; los de dentro siguen y aún se entra con su código
    RelayState GetState() const;
    const RoomId &GetRoom() const; // la sala publicada o en la que se entró; ceros sin sala
    const RoomListing &GetListing() const; // lo último que pidió publicar el dueño

    void Stop() override; // dueño: cierra la sala y los invitados lo saben; invitado: sale y el dueño lo sabe
    void Disconnect(PeerId peer, std::string_view reason) override; // dueño: echa a ese invitado con el motivo; invitado: sale con ese motivo
    void Update() override; // conecta, recibe, envía, late y vigila plazos; nunca bloquea
    bool Send(PeerId peer, std::string_view data) override; // empaqueta como LanTransport (PackMessage); con la cola llena sale el invitado más lento, y si es peer, false
    bool Broadcast(std::string_view data) override; // dueño: una trama para todos que reparte el servidor; si no cabe, salen los más lentos y false; invitado: al dueño
    std::vector<Event> Drain() override; // eventos desde la última llamada, en orden

    Role GetRole() const override;
    std::vector<PeerId> Peers() const override; // participantes conectados, en orden
    std::size_t Queued(PeerId peer) const override; // lo que aún espera en la conexión para peer: lo suyo más lo que va para todos, como contaría su cola en LanTransport
    const std::string &Status() const override; // estado en español para la interfaz
    const Limits &GetLimits() const override;

  private:
    struct State;
    std::unique_ptr<State> state_;
  };
} // namespace Network
