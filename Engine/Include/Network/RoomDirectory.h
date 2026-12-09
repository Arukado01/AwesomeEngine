#pragma once

#include "Network/RoomProtocol.h"

#include <memory>
#include <string>

// Lista de salas públicas del punto de encuentro (7C.2, AE_ENABLE_LAN): pide páginas sin bloquear y guarda la última que llegó.
namespace Network {
  enum class ListState {
    Idle, // sin pedir nada
    Waiting, // conectando o esperando la página
    Ready, // llegó una página
    Failed // no se pudo; Status dice por qué
  };

  class RoomDirectory {
  public:
    RoomDirectory();
    ~RoomDirectory();
    RoomDirectory(const RoomDirectory &) = delete;
    RoomDirectory &operator=(const RoomDirectory &) = delete;

    // Elige el punto de encuentro, el juego y su versión; no conecta hasta la primera petición. false si la dirección o el juego no valen.
    bool Start(const RoomServerAddress &server, const GameKey &game);
    // Pide una página; con otra en camino, esta la sustituye. Antes de tiempo (una por segundo) espera sola su turno.
    void Request(const ListQuery &query = {});
    void Update(); // conecta, envía y recibe; nunca bloquea. Tras 25 s sin pedir nada cierra, y la siguiente petición vuelve a conectar
    void Stop();
    ListState GetState() const;
    const ListPage &Page() const; // la última página que llegó; vacía al empezar
    float Age() const; // segundos desde que llegó
    const std::string &Status() const; // en español: buscando, cuántas hay o por qué no se pudo

  private:
    struct State;
    std::unique_ptr<State> state_;
  };
} // namespace Network
