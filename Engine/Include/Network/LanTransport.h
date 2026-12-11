#pragma once

#include "Network/Transport.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

// Transporte TCP directo (AE_ENABLE_LAN): un equipo hospeda y los demás se unen, en la red local o por internet con el puerto abierto.
// PeerId, Event y Limits viven en Transport.h; quien incluye este archivo los sigue teniendo.
namespace Network {
  inline constexpr std::uint16_t DefaultPort = 55031;

  class LanTransport final : public Transport {
  public:
    explicit LanTransport(Limits limits = {});
    ~LanTransport() override;
    LanTransport(const LanTransport &) = delete;
    LanTransport &operator=(const LanTransport &) = delete;

    bool Host(std::uint16_t port = DefaultPort, std::string_view bindAddress = "0.0.0.0"); // puerto 0: uno libre (GetPort); las pruebas usan "127.0.0.1"
    bool Join(std::string_view address, std::uint16_t port = DefaultPort); // IPv4 o nombre de equipo; la conexión sigue en Update
    void Stop() override; // cierra todo y descarta los eventos pendientes; los demás ven Disconnected
    void Disconnect(PeerId peer, std::string_view reason) override; // cierra con un participante; se le avisa con el motivo y aquí llega Disconnected
    void Update() override; // acepta, completa conexiones, recibe y envía; nunca bloquea
    bool Send(PeerId peer, std::string_view data) override; // false si no está conectado, el mensaje está vacío o es demasiado grande, o su cola se desborda (y se desconecta)
    bool Broadcast(std::string_view data) override; // a todos los conectados (el invitado, al anfitrión); comprime una sola vez
    std::vector<Event> Drain() override; // eventos desde la última llamada, en orden

    Role GetRole() const override;
    std::uint16_t GetPort() const; // anfitrión: el puerto que escucha; invitado: el del anfitrión
    std::vector<PeerId> Peers() const override; // participantes conectados, en orden
    std::size_t Queued(PeerId peer) const override; // bytes que aún esperan a enviarse a peer
    const std::string &Status() const override; // estado en español para la interfaz
    const Limits &GetLimits() const override;

  private:
    struct State;
    std::unique_ptr<State> state_;
  };

  std::string LocalAddress(); // la IPv4 de este equipo en su red ("" si no tiene); no envía nada
} // namespace Network
