// Lista de salas (7B): anuncios por UDP solo hacia 127.0.0.1 y un buscador que solo escucha en 127.0.0.1; nada sale a la red.
#include "Network/RoomDiscovery.h"
#include "TestSupport.h"

#include <SFML/Network/IpAddress.hpp>
#include <SFML/Network/UdpSocket.hpp>

#include <chrono>
#include <cstdlib>
#include <string>
#include <thread>

namespace {
  const std::string LOOPBACK = "127.0.0.1";

  // Un puerto UDP de 127.0.0.1 libre en este momento.
  std::uint16_t FreeUdpPort() {
    sf::UdpSocket probe;
    EXPECT_TRUE(probe.bind(sf::Socket::AnyPort, sf::IpAddress::LocalHostV4) == sf::Socket::Status::Done);
    const std::uint16_t port = probe.getLocalPort();
    probe.unbind();
    return port;
  }

  // Deja que los datagramas lleguen y los lee: en 127.0.0.1 basta con unos milisegundos.
  void Settle(Network::RoomFinder &finder, float seconds = 0.f) {
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    finder.Update(seconds);
  }

  // Envía bytes cualesquiera al buscador, como lo haría otro programa de la red.
  void Inject(std::uint16_t port, const std::string &bytes) {
    sf::UdpSocket socket;
    EXPECT_TRUE(socket.bind(sf::Socket::AnyPort, sf::IpAddress::LocalHostV4) == sf::Socket::Status::Done);
    EXPECT_TRUE(socket.send(bytes.data(), bytes.size(), sf::IpAddress::LocalHostV4, port) == sf::Socket::Status::Done);
  }

  // Anuncio válido escrito a mano, con el nombre de sala que se quiera.
  std::string Announcement(std::string_view game, std::string_view name, std::uint64_t instance = 77) {
    std::string bytes = "AERM";
    bytes.push_back('\x01');
    bytes.push_back('\x00');
    for (int shift = 56; shift >= 0; shift -= 8) {
      bytes.push_back(static_cast<char>((instance >> shift) & 0xFF));
    }
    bytes += std::string("\x00\x00\x00\x05", 4); // protocolo 5
    bytes += std::string("\xD6\xF7", 2); // puerto 55031
    bytes.push_back('\x01');
    bytes.push_back('\x04');
    bytes.push_back(static_cast<char>(game.size()));
    bytes += game;
    bytes.push_back(static_cast<char>(name.size()));
    bytes += name;
    return bytes;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }

  const std::uint16_t port = FreeUdpPort();
  Network::RoomFinder finder;
  EXPECT_FALSE(finder.Running());
  EXPECT_TRUE(finder.Start("NoTrace", port, LOOPBACK) && finder.Running());

  // 1. La sala aparece con lo que anuncia y la dirección desde la que llegó.
  Network::RoomBeacon beacon;
  EXPECT_TRUE(beacon.Start("NoTrace", 7, "Sala de prueba", 55031, port, LOOPBACK) && beacon.Running());
  Settle(finder);
  EXPECT_TRUE(finder.Rooms().size() == 1);
  if (!finder.Rooms().empty()) {
    const Network::Room &room = finder.Rooms().front();
    EXPECT_TRUE(room.game == "NoTrace" && room.protocol == 7 && room.name == "Sala de prueba" && room.address == LOOPBACK && room.port == 55031);
    EXPECT_TRUE(room.players == 0 && room.capacity == 0 && room.age == 0.f);
  }

  // 2. Cambiar los jugadores se anuncia en el siguiente Update, sin esperar al segundo.
  beacon.SetPlayers(2, 4);
  beacon.Update(0.01f);
  Settle(finder, 0.01f);
  EXPECT_TRUE(finder.Rooms().size() == 1 && finder.Rooms().front().players == 2 && finder.Rooms().front().capacity == 4);

  // 3. Sin anuncios envejece y a los 3 s se olvida; el siguiente anuncio la devuelve, una sola vez.
  beacon.Update(0.5f); // no toca anunciar todavía
  Settle(finder, 2.f);
  EXPECT_TRUE(finder.Rooms().size() == 1 && finder.Rooms().front().age >= 2.f);
  finder.Update(1.1f);
  EXPECT_TRUE(finder.Rooms().empty());
  beacon.Update(1.f);
  Settle(finder);
  EXPECT_TRUE(finder.Rooms().size() == 1 && finder.Rooms().front().age == 0.f);
  beacon.Update(1.f);
  Settle(finder);
  EXPECT_TRUE(finder.Rooms().size() == 1); // el mismo anuncio repetido no duplica la sala

  // 4. Otra sala del mismo juego aparece detrás; la de otro juego no; al cerrarse, la sala se quita en el acto.
  {
    Network::RoomBeacon second;
    Network::RoomBeacon otherGame;
    EXPECT_TRUE(second.Start("NoTrace", 7, "Segunda", 55040, port, LOOPBACK));
    EXPECT_TRUE(otherGame.Start("OtroJuego", 7, "Ajena", 55041, port, LOOPBACK));
    Settle(finder);
    EXPECT_TRUE(finder.Rooms().size() == 2 && finder.Rooms().back().name == "Segunda" && finder.Rooms().back().port == 55040);
    second.Stop();
    EXPECT_FALSE(second.Running());
    Settle(finder);
    EXPECT_TRUE(finder.Rooms().size() == 1 && finder.Rooms().front().name == "Sala de prueba");
  }

  // 5. Datagramas de otro formato, cortados, demasiado grandes o con texto inválido se ignoran.
  {
    Inject(port, "hola");
    Inject(port, std::string(600, 'A'));
    const std::string valid = Announcement("NoTrace", "Hecha a mano");
    Inject(port, valid.substr(0, valid.size() - 1)); // cortado
    Inject(port, valid + "x"); // con algo de más
    Inject(port, Announcement("NoTrace", std::string("mal\xFF", 4), 78)); // UTF-8 inválido
    Inject(port, Announcement("NoTrace", std::string("con\ncontrol", 11), 79)); // carácter de control
    std::string otherVersion = Announcement("NoTrace", "Futura", 80);
    otherVersion[4] = '\x02';
    Inject(port, otherVersion);
    std::string noPort = Announcement("NoTrace", "Sin puerto", 81);
    noPort[18] = '\0';
    noPort[19] = '\0';
    Inject(port, noPort);
    Settle(finder);
    EXPECT_TRUE(finder.Rooms().size() == 1);
    Inject(port, valid); // y el mismo, bien formado, sí entra
    Settle(finder);
    EXPECT_TRUE(finder.Rooms().size() == 2 && finder.Rooms().back().name == "Hecha a mano" && finder.Rooms().back().players == 1);
  }

  // 6. Lo que Start no acepta: juego vacío o largo, texto inválido, puerto 0 y destino que no es IPv4; un nombre largo se corta.
  {
    Network::RoomBeacon invalid;
    EXPECT_FALSE(invalid.Start("", 1, "Sala", 55031, port, LOOPBACK));
    EXPECT_FALSE(invalid.Start(std::string(33, 'j'), 1, "Sala", 55031, port, LOOPBACK));
    EXPECT_FALSE(invalid.Start("NoTrace", 1, std::string("mal\x01", 4), 55031, port, LOOPBACK));
    EXPECT_FALSE(invalid.Start("NoTrace", 1, "Sala", 0, port, LOOPBACK));
    EXPECT_FALSE(invalid.Start("NoTrace", 1, "Sala", 55031, port, "no-es-ip"));
    EXPECT_FALSE(invalid.Running());
    Network::RoomBeacon longName;
    const std::string name = std::string(60, 'n') + "ñññññ"; // 70 bytes: el corte no parte ninguna ñ
    EXPECT_TRUE(longName.Start("NoTrace", 1, name, 55050, port, LOOPBACK));
    Settle(finder);
    EXPECT_TRUE(finder.Rooms().size() == 3 && finder.Rooms().back().name == std::string(60, 'n') + "ññ");
  }

  // 7. Otro buscador en el mismo puerto no puede escuchar; al parar se vacía la lista.
  {
    Network::RoomFinder busy;
    EXPECT_FALSE(busy.Start("NoTrace", port, LOOPBACK) || busy.Running());
    EXPECT_FALSE(busy.Start("NoTrace", port, "no-es-ip"));
    finder.Stop();
    EXPECT_TRUE(finder.Rooms().empty() && !finder.Running());
    beacon.Update(1.f);
    finder.Update(1.f); // parado no lee nada
    EXPECT_TRUE(finder.Rooms().empty());
  }

  return TestSupport::Result();
}
