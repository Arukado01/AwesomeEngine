#pragma once

#include "Network/RoomProtocol.h"

#include <memory>
#include <string>

// Lista de salas públicas del servidor.
namespace Network {
  enum class ListState {
    Idle, // sin pedir nada
    Waiting, // conectando o esperando la página
    Ready, // llegó una página
    Failed // falló, Status dice por qué
  };

  class RoomDirectory {
  public:
    RoomDirectory();
    ~RoomDirectory();
    RoomDirectory(const RoomDirectory &) = delete;
    RoomDirectory &operator=(const RoomDirectory &) = delete;

    // Elige el servidor y el juego sin conectar todavía.
    bool Start(const RoomServerAddress &server, const GameKey &game);
    // Pide una página, como mucho una por segundo.
    void Request(const ListQuery &query = {});
    void Update(); // conecta, envía y recibe sin bloquear
    void Stop();
    ListState GetState() const;
    const ListPage &Page() const; // última página recibida
    float Age() const; // segundos desde que llegó
    const std::string &Status() const; // estado de la búsqueda

  private:
    struct State;
    std::unique_ptr<State> state_;
  };
} // namespace Network
