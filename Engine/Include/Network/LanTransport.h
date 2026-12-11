#pragma once

#include "Network/Transport.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

// Transporte TCP directo entre anfitrión e invitados.
namespace Network {
  inline constexpr std::uint16_t DefaultPort = 55031;

  class LanTransport final : public Transport {
  public:
    explicit LanTransport(Limits limits = {});
    ~LanTransport() override;
    LanTransport(const LanTransport &) = delete;
    LanTransport &operator=(const LanTransport &) = delete;

    bool Host(std::uint16_t port = DefaultPort, std::string_view bindAddress = "0.0.0.0"); // hospeda en un puerto, 0 para uno libre
    bool Join(std::string_view address, std::uint16_t port = DefaultPort); // se une a una IPv4 o nombre de equipo
    void Stop() override; // cierra todo
    void Disconnect(PeerId peer, std::string_view reason) override; // desconecta a un participante con un motivo
    void Update() override; // conecta, recibe y envía sin bloquear
    bool Send(PeerId peer, std::string_view data) override; // false si no se pudo enviar
    bool Broadcast(std::string_view data) override; // envía a todos, comprimiendo una vez
    std::vector<Event> Drain() override; // eventos desde la última llamada, en orden

    Role GetRole() const override;
    std::uint16_t GetPort() const; // puerto propio o del anfitrión
    std::vector<PeerId> Peers() const override; // participantes conectados, en orden
    std::size_t Queued(PeerId peer) const override; // bytes que aún esperan a enviarse a peer
    const std::string &Status() const override; // estado en español para la interfaz
    const Limits &GetLimits() const override;

  private:
    struct State;
    std::unique_ptr<State> state_;
  };

  std::string LocalAddress(); // IPv4 local, o vacía
} // namespace Network
