#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// Lista de salas de la red local (AE_ENABLE_LAN): el anfitrión anuncia la suya por UDP y los invitados las escuchan.
namespace Network {
  inline constexpr std::uint16_t DiscoveryPort = 55032;

  // Una sala anunciada; address es la IPv4 desde la que llegó el anuncio.
  struct Room {
    std::string game; // juego que la anuncia: un buscador solo ve las del suyo
    std::uint32_t protocol = 0; // versión del protocolo del juego, para avisar de salas incompatibles
    std::string name; // nombre visible de la sala (UTF-8)
    std::string address; // IPv4 del anfitrión para Join
    std::uint16_t port = 0; // puerto del transporte para Join
    std::uint8_t players = 0; // jugadores dentro, según el último anuncio
    std::uint8_t capacity = 0; // plazas en total
    float age = 0.f; // segundos desde su último anuncio
  };

  // Anfitrión: anuncia su sala una vez por segundo al destino (difusión por defecto) y también a 127.0.0.1, para un invitado en el mismo equipo.
  class RoomBeacon {
  public:
    RoomBeacon();
    ~RoomBeacon(); // avisa de que la sala se cierra
    RoomBeacon(const RoomBeacon &) = delete;
    RoomBeacon &operator=(const RoomBeacon &) = delete;

    // game: hasta 32 bytes; name: se corta a 64 bytes. false si game o name no son texto válido, port es 0 o no hay socket.
    bool Start(std::string game, std::uint32_t protocol, std::string name, std::uint16_t port, std::uint16_t discoveryPort = DiscoveryPort, std::string_view target = "255.255.255.255");
    void SetPlayers(std::uint8_t players, std::uint8_t capacity); // se anuncia en el siguiente Update
    void Update(float seconds); // segundos reales desde la llamada anterior
    void Stop(); // anuncia el cierre y libera el socket
    bool Running() const;

  private:
    struct State;
    std::unique_ptr<State> state_;
  };

  // Invitado: escucha los anuncios de un juego y olvida las salas que llevan 3 s sin anunciarse.
  class RoomFinder {
  public:
    RoomFinder();
    ~RoomFinder();
    RoomFinder(const RoomFinder &) = delete;
    RoomFinder &operator=(const RoomFinder &) = delete;

    bool Start(std::string game, std::uint16_t discoveryPort = DiscoveryPort, std::string_view bindAddress = "0.0.0.0"); // false si el puerto está ocupado
    void Update(float seconds); // lee los anuncios llegados y envejece las salas
    const std::vector<Room> &Rooms() const; // en el orden en que aparecieron
    void Stop();
    bool Running() const;

  private:
    struct State;
    std::unique_ptr<State> state_;
  };
} // namespace Network
