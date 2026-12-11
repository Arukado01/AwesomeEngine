#pragma once

#include "Network/RoomProtocol.h"
#include "Network/Transport.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

// Transporte por el servidor de salas.
namespace Network {
  // Estado de la sala, para la interfaz.
  enum class RelayState {
    Offline, // sin sala
    Connecting, // resolviendo el nombre, conectando o saludando
    Entering, // esperando a entrar en la sala
    Open, // la sala está abierta
    Closed // terminó, Status dice por qué
  };

  class RelayTransport final : public Transport {
  public:
    explicit RelayTransport(Limits limits = {});
    ~RelayTransport() override;
    RelayTransport(const RelayTransport &) = delete;
    RelayTransport &operator=(const RelayTransport &) = delete;

    // Publica una sala en el servidor.
    bool Host(const RoomServerAddress &server, const GameKey &game, const RoomListing &listing);
    // Entra en una sala del servidor.
    bool Join(const RoomServerAddress &server, const GameKey &game, const RoomId &room);
    // Cambia lo que dice la lista de la sala.
    bool UpdateListing(const RoomListing &listing);
    bool Unpublish(); // quita la sala de la lista
    RelayState GetState() const;
    const RoomId &GetRoom() const; // sala actual
    const RoomListing &GetListing() const; // lo último que pidió publicar el dueño

    void Stop() override; // cierra la sala o sale de ella
    void Disconnect(PeerId peer, std::string_view reason) override; // echa a un invitado o sale
    void Update() override; // conecta, recibe y envía sin bloquear
    bool Send(PeerId peer, std::string_view data) override; // envía a un participante
    bool Broadcast(std::string_view data) override; // envía a todos por el servidor
    std::vector<Event> Drain() override; // eventos desde la última llamada, en orden

    Role GetRole() const override;
    std::vector<PeerId> Peers() const override; // participantes conectados, en orden
    std::size_t Queued(PeerId peer) const override; // bytes en cola para peer
    const std::string &Status() const override; // estado en español para la interfaz
    const Limits &GetLimits() const override;

  private:
    struct State;
    std::unique_ptr<State> state_;
  };
} // namespace Network
