// Transporte por el punto de encuentro (7C.2): dueño e invitados con RelayTransport contra un ae-rooms de verdad en el propio proceso, por 127.0.0.1.
// Los mismos eventos y motivos que LanTransport, los rechazos del punto de encuentro, los topes y la lista con RoomDirectory.
#include "Network/Compression.h"
#include "Network/RelayTransport.h"
#include "Network/RoomDirectory.h"
#include "RoomServer/Server.h"
#include "TestSupport.h"

#include <SFML/Network/IpAddress.hpp>
#include <SFML/Network/TcpListener.hpp>
#include <SFML/Network/TcpSocket.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <vector>

using namespace Network;

namespace {
  using Clock = std::chrono::steady_clock;
  const GameKey GAME{"Prueba", 7};

  // Un transporte con los eventos que va soltando.
  struct Node {
    RelayTransport net;
    std::vector<Event> events;

    explicit Node(Limits limits = {}) : net(limits) {}

    void Tick() {
      net.Update();
      Collect();
    }

    // Recoge lo que ya soltó el transporte sin pedirle más: lo que pasa «en el acto» se mira así.
    void Collect() {
      for (Event &event : net.Drain()) {
        events.push_back(std::move(event));
      }
    }

    std::size_t Count(EventKind kind, PeerId peer = 0) const {
      return static_cast<std::size_t>(std::ranges::count_if(events, [&](const Event &event) { return event.kind == kind && (peer == 0 || event.peer == peer); }));
    }

    const Event *Find(EventKind kind, PeerId peer = 0) const {
      const auto found = std::ranges::find_if(events, [&](const Event &event) { return event.kind == kind && (peer == 0 || event.peer == peer); });
      return found == events.end() ? nullptr : &*found;
    }

    std::vector<std::string> Messages(PeerId peer) const {
      std::vector<std::string> messages;
      for (const Event &event : events) {
        if (event.kind == EventKind::Message && event.peer == peer) {
          messages.push_back(event.data);
        }
      }
      return messages;
    }

    // El motivo del primer evento de ese tipo, o una marca si no llegó: un fallo de la prueba, no un puntero nulo.
    std::string Reason(EventKind kind, PeerId peer) const {
      const Event *event = Find(kind, peer);
      return event ? event->data : std::string("(no llegó)");
    }

    // El mensaje número index de peer, o una marca si no llegó.
    std::string Message(PeerId peer, std::size_t index) const {
      const std::vector<std::string> messages = Messages(peer);
      return index < messages.size() ? messages[index] : std::string("(no llegó)");
    }
  };

  // El punto de encuentro en el proceso, con el reloj de verdad (RelayTransport también lo usa).
  struct World {
    AeRooms::Server server;
    std::vector<Node *> nodes;
    std::vector<RoomDirectory *> lists;

    static AeRooms::Options Options() {
      AeRooms::Options options;
      options.bindAddress = "127.0.0.1";
      options.port = 0;
      options.games = {"Prueba"};
      options.maxConnectionsPerAddress = 64;
      options.maxPendingPerAddress = 16;
      options.publishesPerMinute = 120;
      options.joinsPerMinute = 120;
      options.connectsPerMinute = 600;
      return options;
    }

    explicit World(const AeRooms::Options &options = Options()) : server(options) { EXPECT_TRUE(server.Start()); }

    RoomServerAddress Address() const { return {"127.0.0.1", server.Port()}; }

    void Step() {
      server.Update(0);
      for (Node *node : nodes) {
        node->Tick();
      }
      for (RoomDirectory *list : lists) {
        list->Update();
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    bool Until(const std::function<bool()> &done, float seconds = 8.f) {
      const auto start = Clock::now();
      while (!done()) {
        if (std::chrono::duration<float>(Clock::now() - start).count() >= seconds) {
          return false;
        }
        Step();
      }
      return true;
    }

    void Settle(int steps = 60) {
      for (int i = 0; i < steps; ++i) {
        Step();
      }
    }

    // Deja pasar ese tiempo de verdad atendiendo a todos: en Windows, un paso con su sueño de 1 ms dura bastante más.
    void Wait(float seconds) {
      const auto start = Clock::now();
      Until([&] { return std::chrono::duration<float>(Clock::now() - start).count() >= seconds; }, seconds + 1.f);
    }
  };

  RoomListing Listing(std::string name = "Sala de Ana", bool listed = true) {
    RoomListing listing;
    listing.name = std::move(name);
    listing.level = "Instalación";
    listing.mode = "Archivo fantasma";
    listing.listed = listed;
    return listing;
  }

  // Un dueño con su sala ya publicada.
  bool Publish(World &world, Node &owner, const RoomListing &listing = Listing()) {
    world.nodes.push_back(&owner);
    return owner.net.Host(world.Address(), GAME, listing) && world.Until([&] { return owner.net.GetState() == RelayState::Open; });
  }

  // Un invitado que entra; el dueño ve su número.
  bool Enter(World &world, Node &owner, Node &guest, PeerId expected) {
    world.nodes.push_back(&guest);
    const std::size_t before = owner.Count(EventKind::Connected);
    return guest.net.Join(world.Address(), GAME, owner.net.GetRoom()) &&
           world.Until([&] { return guest.Count(EventKind::Connected, HostPeer) == 1 && owner.Count(EventKind::Connected) == before + 1; }) &&
           owner.events.back().kind == EventKind::Connected && owner.events.back().peer == expected;
  }

  std::string Random(std::size_t size, unsigned seed) {
    std::mt19937 generator(seed);
    std::string bytes(size, '\0');
    for (char &byte : bytes) {
      byte = static_cast<char>(generator() & 0xFF);
    }
    return bytes;
  }

  // 1. Sala con tres invitados: números 2, 3 y 4, mensajes en los dos sentidos, la difusión como una sola trama y el cuarto rechazado.
  void TestRoom() {
    std::printf("room\n");
    World world;
    Node owner, a, b, c, d;
    EXPECT_TRUE(Publish(world, owner));
    EXPECT_TRUE(owner.net.GetRole() == Role::Host && owner.net.GetRoom() != RoomId{} && owner.net.Peers().empty());
    EXPECT_TRUE(Enter(world, owner, a, 2) && Enter(world, owner, b, 3) && Enter(world, owner, c, 4));
    EXPECT_TRUE(owner.net.Peers() == std::vector<PeerId>({2, 3, 4}) && a.net.Peers() == std::vector<PeerId>({HostPeer}) && a.net.GetRole() == Role::Guest);
    EXPECT_TRUE(owner.net.Send(3, "solo para tres") && b.net.Send(HostPeer, "orden de tres"));
    EXPECT_TRUE(world.Until([&] { return b.Messages(HostPeer).size() == 1 && owner.Messages(3).size() == 1; }));
    EXPECT_TRUE(b.Message(HostPeer, 0) == "solo para tres" && owner.Message(3, 0) == "orden de tres" && a.Messages(HostPeer).empty());
    const std::uint64_t bytesBefore = world.server.GetStats().bytesIn;
    const std::string big = Random(512 * 1024, 7); // lo más grande que admite LanTransport, y sin comprimir
    EXPECT_TRUE(owner.net.Broadcast(big));
    EXPECT_TRUE(world.Until([&] { return a.Messages(HostPeer).size() == 1 && b.Messages(HostPeer).size() == 2 && c.Messages(HostPeer).size() == 1; }));
    EXPECT_TRUE(a.Message(HostPeer, 0) == big && c.Message(HostPeer, 0) == big);
    EXPECT_TRUE(world.server.GetStats().bytesIn - bytesBefore < 2 * big.size()); // una sola trama para los tres: la reparte el servidor
    std::string json = "{\"type\":\"snapshot\",\"agents\":[";
    while (json.size() < 40000) {
      json += "{\"id\":2,\"x\":160.5,\"y\":150.25,\"pose\":\"crouch\"},";
    }
    EXPECT_TRUE(owner.net.Send(2, json) && world.Until([&] { return a.Messages(HostPeer).size() == 2; }) && a.Message(HostPeer, 1) == json);
    world.nodes.push_back(&d);
    EXPECT_TRUE(d.net.Join(world.Address(), GAME, owner.net.GetRoom()));
    EXPECT_TRUE(world.Until([&] { return d.Find(EventKind::Failed, HostPeer) != nullptr; }) && d.Reason(EventKind::Failed, HostPeer) == "La sala está llena");
    EXPECT_TRUE(!owner.net.Send(2, "") && !owner.net.Send(2, std::string(512 * 1024 + 1, 'x')) && !owner.net.Send(9, "nadie"));
  }

  // 2. Salidas: el invitado sale, el dueño echa a otro, y al cerrar el dueño el último lo sabe; los motivos son los de LanTransport.
  void TestLeaving() {
    std::printf("leaving\n");
    World world;
    Node owner, a, b, c;
    EXPECT_TRUE(Publish(world, owner) && Enter(world, owner, a, 2) && Enter(world, owner, b, 3));
    a.net.Stop();
    EXPECT_TRUE(world.Until([&] { return owner.Find(EventKind::Disconnected, 2) != nullptr; }) &&
                owner.Reason(EventKind::Disconnected, 2) == "El jugador salió de la sala" && a.net.GetRole() == Role::Offline);
    owner.net.Disconnect(3, "Fuera de aquí");
    owner.Collect();
    EXPECT_TRUE(owner.Reason(EventKind::Disconnected, 3) == "Fuera de aquí"); // en el acto, como LanTransport
    EXPECT_TRUE(world.Until([&] { return b.Find(EventKind::Disconnected, HostPeer) != nullptr; }) && b.Reason(EventKind::Disconnected, HostPeer) == "Fuera de aquí");
    EXPECT_TRUE(Enter(world, owner, c, 2)); // el número libre se reutiliza
    owner.net.Stop();
    EXPECT_TRUE(world.Until([&] { return c.Find(EventKind::Disconnected, HostPeer) != nullptr; }) &&
                c.Reason(EventKind::Disconnected, HostPeer) == "El anfitrión cerró la sala" && c.net.GetRole() == Role::Offline);
    EXPECT_TRUE(world.Until([&] { return world.server.GetStats().rooms == 0; }));
  }

  // 3. Rechazos al entrar: código que no existe, otra versión, partida empezada, puerto cerrado y dirección vacía.
  void TestRefusals() {
    std::printf("refusals\n");
    World world;
    Node owner;
    EXPECT_TRUE(Publish(world, owner));
    const auto refused = [&](const RoomServerAddress &address, const GameKey &game, const RoomId &room) {
      auto guest = std::make_unique<Node>();
      world.nodes.push_back(guest.get());
      const bool started = guest->net.Join(address, game, room);
      world.Until([&] { return guest->Find(EventKind::Failed) != nullptr; }, 12.f);
      std::string reason = guest->Find(EventKind::Failed) ? guest->Find(EventKind::Failed)->data : std::string("(sin Failed)");
      world.nodes.pop_back();
      return std::pair<bool, std::string>(started, reason);
    };
    EXPECT_TRUE(refused(world.Address(), GAME, RoomId{1, 2, 3, 4, 5, 6, 7, 8}).second == "No hay ninguna sala con ese código, o ya se cerró");
    EXPECT_TRUE(refused(world.Address(), {"Prueba", 6}, owner.net.GetRoom()).second == "La sala es de otra versión del juego");
    RoomListing playing = Listing();
    playing.phase = RoomPhase::Playing;
    EXPECT_TRUE(owner.net.UpdateListing(playing));
    world.Wait(0.8f); // UpdateListing sale como mucho dos veces por segundo
    EXPECT_TRUE(refused(world.Address(), GAME, owner.net.GetRoom()).second == "La partida ya empezó");
    const auto closed = refused({"127.0.0.1", 1}, GAME, owner.net.GetRoom()); // nadie escucha: un rechazo o, en Windows, el plazo
    EXPECT_TRUE(closed.first && (closed.second.starts_with("No se pudo conectar con el punto de encuentro") || closed.second.starts_with("Se agotó el plazo para conectar")));
    const auto empty = refused({"", RoomServerPort}, GAME, owner.net.GetRoom());
    EXPECT_TRUE(!empty.first && empty.second == "Falta la dirección del punto de encuentro");
    Node lonely;
    world.nodes.push_back(&lonely);
    EXPECT_TRUE(!lonely.net.Host(world.Address(), GAME, Listing("Sala\x01")));
    lonely.Collect();
    EXPECT_TRUE(lonely.Reason(EventKind::Failed, 0) == "Los datos de la sala no son válidos");
  }

  // 4. El punto de encuentro se cierra en plena partida: el dueño pierde a sus invitados y la sala; el invitado, al anfitrión.
  void TestServerGone() {
    std::printf("server gone\n");
    World world;
    Node owner, a;
    EXPECT_TRUE(Publish(world, owner) && Enter(world, owner, a, 2));
    world.server.Shutdown("Mantenimiento");
    world.nodes.clear();
    const auto start = Clock::now();
    while ((owner.Find(EventKind::Failed, 0) == nullptr || a.Find(EventKind::Disconnected, HostPeer) == nullptr) &&
           std::chrono::duration<float>(Clock::now() - start).count() < 8.f) {
      owner.Tick();
      a.Tick();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_TRUE(owner.Find(EventKind::Disconnected, 2) != nullptr && owner.Find(EventKind::Failed, 0) != nullptr &&
                owner.Reason(EventKind::Failed, 0) == "El punto de encuentro se está reiniciando");
    EXPECT_TRUE(a.Reason(EventKind::Disconnected, HostPeer) == "Mantenimiento");
    EXPECT_TRUE(owner.net.GetRole() == Role::Offline && a.net.GetRole() == Role::Offline);
  }

  // 5. La lista: la sala pública sale con lo que dice el dueño, una privada no sale pero se entra con su código, y los cambios se agrupan.
  void TestDirectory() {
    std::printf("directory\n");
    World world;
    Node owner, hidden, guest;
    EXPECT_TRUE(Publish(world, owner) && Publish(world, hidden, Listing("Sala privada", false)));
    RoomDirectory list;
    world.lists.push_back(&list);
    EXPECT_TRUE(!list.Start({"", RoomServerPort}, GAME) && list.GetState() == ListState::Failed);
    EXPECT_TRUE(list.Start(world.Address(), GAME));
    list.Request();
    EXPECT_TRUE(world.Until([&] { return list.GetState() == ListState::Ready; }));
    EXPECT_TRUE(list.Page().total == 1 && list.Page().rooms.size() == 1 && list.Page().rooms.front().name == "Sala de Ana" && list.Page().rooms.front().players == 1 &&
                list.Status() == "1 partida por internet" && list.Age() < 5.f);
    const auto code = RoomIdFromText(RoomIdText(hidden.net.GetRoom()));
    EXPECT_TRUE(code && Enter(world, hidden, guest, 2)); // la privada: con su código
    for (int i = 1; i <= 10; ++i) {
      RoomListing listing = Listing("Nombre " + std::to_string(i));
      EXPECT_TRUE(owner.net.UpdateListing(listing));
      world.Step();
    }
    world.Wait(0.8f); // los cambios salen como mucho dos veces por segundo
    list.Request();
    EXPECT_TRUE(world.Until([&] { return list.GetState() == ListState::Ready && !list.Page().rooms.empty() && list.Page().rooms[0].name == "Nombre 10"; }));
    EXPECT_TRUE(owner.net.Unpublish());
    world.Wait(0.8f);
    list.Request();
    EXPECT_TRUE(world.Until([&] { return list.GetState() == ListState::Ready && list.Page().total == 0; }) && list.Status() == "No hay partidas por internet ahora");
    // Muchas peticiones seguidas salen de una en una y a su ritmo: el punto de encuentro no las corta por exceso.
    for (int i = 0; i < 12; ++i) {
      list.Request();
      world.Settle(5);
    }
    EXPECT_TRUE(world.Until([&] { return list.GetState() == ListState::Ready; }) && world.server.GetStats().refused == 0);
    world.server.Shutdown("fin");
    list.Request();
    EXPECT_TRUE(world.Until([&] { return list.GetState() == ListState::Failed; }) && list.Status().starts_with("No se pudo contactar con el punto de encuentro"));
    // Sin nadie escuchando, la conexión cae sin ningún aviso del otro lado: la petición pendiente acaba en fallo, no esperando para siempre.
    RoomDirectory nobody;
    world.lists.push_back(&nobody);
    EXPECT_TRUE(nobody.Start({"127.0.0.1", 1}, GAME));
    nobody.Request();
    EXPECT_TRUE(world.Until([&] { return nobody.GetState() == ListState::Failed; }, 12.f) && nobody.Status().starts_with("No se pudo contactar con el punto de encuentro"));
  }

  // 6. La cola llena: el dueño no pierde mensajes en silencio. Sale el invitado con más bytes esperando, se tira lo suyo y los demás siguen.
  void TestBackpressure() {
    std::printf("backpressure\n");
    World world;
    Limits tight;
    tight.queuedBytes = 64 * 1024;
    Node owner(tight), a, b;
    EXPECT_TRUE(Publish(world, owner) && Enter(world, owner, a, 2) && Enter(world, owner, b, 3));
    const std::string block = Random(40 * 1024, 11); // sin comprimir: cada uno ocupa lo que dice
    EXPECT_TRUE(owner.net.Send(2, block)); // sin Update no sale nada: la cola crece
    EXPECT_TRUE(owner.net.Queued(2) > 40 * 1024 && owner.net.Queued(3) < 1024);
    EXPECT_TRUE(!owner.net.Send(2, block)); // no cabe: el más lento es el propio destinatario
    EXPECT_TRUE(owner.net.Peers() == std::vector<PeerId>({3}));
    owner.Tick();
    EXPECT_TRUE(owner.Reason(EventKind::Disconnected, 2) == "La conexión no recibe los mensajes a tiempo");
    EXPECT_TRUE(owner.net.Send(3, "sigues dentro")); // lo de 2 se tiró: hay sitio
    EXPECT_TRUE(world.Until([&] { return b.Messages(HostPeer).size() == 1 && a.Find(EventKind::Disconnected, HostPeer) != nullptr; }));
    EXPECT_TRUE(a.Messages(HostPeer).empty() && a.Reason(EventKind::Disconnected, HostPeer) == "La conexión no recibe los mensajes a tiempo");
    // Otro dueño con dos invitados: el primero acumula y, al no caber lo del segundo, sale el primero y lo del segundo entra.
    Node second(tight), c, d;
    EXPECT_TRUE(Publish(world, second, Listing("Otra sala")) && Enter(world, second, c, 2) && Enter(world, second, d, 3));
    EXPECT_TRUE(second.net.Send(2, block) && second.net.Send(3, Random(30 * 1024, 12)));
    EXPECT_TRUE(second.net.Peers() == std::vector<PeerId>({3}) && second.net.Queued(2) == 0);
    EXPECT_TRUE(world.Until([&] { return d.Messages(HostPeer).size() == 1 && c.Find(EventKind::Disconnected, HostPeer) != nullptr; }));
    // Con la cola de datos al borde, el aviso de echar a alguien aún cabe en el sitio reservado: sale uno y la sala sigue.
    Node third(tight), e, f;
    EXPECT_TRUE(Publish(world, third, Listing("Tercera sala")) && Enter(world, third, e, 2) && Enter(world, third, f, 3));
    const std::string probe = Random(1000, 13);
    const std::size_t overhead = EncodeData(AllGuests, PackMessage(probe)).size() - probe.size(); // lo que el relevo añade a un mensaje que no se comprime
    const std::string edge = Random(tight.queuedBytes - overhead - 8, 14); // la difusión deja 8 bytes libres: el aviso no cabría sin la reserva
    EXPECT_TRUE(third.net.Broadcast(edge));
    third.net.Disconnect(3, "Fuera de aquí");
    EXPECT_TRUE(third.net.GetRole() == Role::Host && third.net.Peers() == std::vector<PeerId>({2}));
    const bool delivered = world.Until([&] { return e.Messages(HostPeer).size() == 1 && f.Find(EventKind::Disconnected, HostPeer) != nullptr; });
    EXPECT_TRUE(delivered && e.Message(HostPeer, 0) == edge && f.Reason(EventKind::Disconnected, HostPeer) == "Fuera de aquí" && e.net.Peers() == std::vector<PeerId>({HostPeer}));
  }

  // 7. Latidos y silencio: dos conexiones calladas siguen vivas gracias al latido; si el punto de encuentro deja de responder, los dos lados lo saben.
  void TestHeartbeat() {
    std::printf("heartbeat\n");
    AeRooms::Options options = World::Options();
    options.heartbeatSeconds = 1.f;
    options.deadSeconds = 3.f;
    World world(options);
    Node owner, guest;
    EXPECT_TRUE(Publish(world, owner) && Enter(world, owner, guest, 2));
    const auto quiet = Clock::now();
    world.Until([&] { return std::chrono::duration<float>(Clock::now() - quiet).count() >= 5.f; }, 8.f); // nadie envía nada en 5 s
    EXPECT_TRUE(owner.net.Peers() == std::vector<PeerId>({2}) && guest.net.Peers() == std::vector<PeerId>({HostPeer}) && owner.Count(EventKind::Disconnected) == 0);
    world.nodes.clear(); // el punto de encuentro deja de atender; la conexión sigue abierta
    const auto mute = Clock::now();
    while ((owner.Find(EventKind::Failed, 0) == nullptr || guest.Find(EventKind::Disconnected, HostPeer) == nullptr) &&
           std::chrono::duration<float>(Clock::now() - mute).count() < 8.f) {
      owner.Tick();
      guest.Tick();
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    EXPECT_TRUE(owner.Reason(EventKind::Failed, 0) == "El punto de encuentro dejó de responder");
    EXPECT_TRUE(guest.Reason(EventKind::Disconnected, HostPeer) == "El punto de encuentro dejó de responder");
    EXPECT_TRUE(std::chrono::duration<float>(Clock::now() - mute).count() >= 1.8f); // no antes del plazo: 3 s desde lo último recibido, que llegó como mucho 1 s antes
  }

  // 8. Un equipo que no es un punto de encuentro (un nombre mal puesto en network.json): el cliente no se queda colgado ni se cree lo que llega.
  void TestImpostor() {
    std::printf("impostor\n");
    sf::TcpListener listener;
    EXPECT_TRUE(listener.listen(sf::Socket::AnyPort, sf::IpAddress::LocalHost) == sf::Socket::Status::Done);
    listener.setBlocking(false);
    const auto attempt = [&](const std::string &reply) {
      Limits limits;
      limits.connectSeconds = 1.f;
      Node guest(limits);
      sf::TcpSocket peer;
      bool answered = false;
      EXPECT_TRUE(guest.net.Join({"127.0.0.1", listener.getLocalPort()}, GAME, RoomId{1}));
      const auto start = Clock::now();
      while (guest.Find(EventKind::Failed) == nullptr && std::chrono::duration<float>(Clock::now() - start).count() < 6.f) {
        if (!answered && listener.accept(peer) == sf::Socket::Status::Done) {
          answered = true;
          if (!reply.empty()) {
            peer.setBlocking(true);
            std::size_t sent = 0;
            (void)peer.send(reply.data(), reply.size(), sent);
          }
        }
        guest.Tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
      }
      const Event *failed = guest.Find(EventKind::Failed, HostPeer);
      const std::string reason = failed ? failed->data : std::string("(sin Failed)");
      std::printf("  %zu bytes -> %s\n", reply.size(), reason.c_str());
      return reason;
    };
    const std::string impostor = "El equipo remoto no respondió como un punto de encuentro";
    EXPECT_TRUE(attempt("") == impostor); // calla: vence el plazo de la bienvenida
    EXPECT_TRUE(attempt("HTTP/1.1 400 Bad Request\r\n\r\n") == impostor); // otro servicio en ese puerto
    PingMessage ping;
    EXPECT_TRUE(attempt(Encode(ping)) == impostor); // una trama válida, pero no la bienvenida
    WelcomeMessage welcome;
    EXPECT_TRUE(attempt(Encode(welcome)) == impostor); // una bienvenida sin topes de trama no vale
    welcome.terms.ownerFrameBytes = 512 * 1024 + 16;
    welcome.terms.guestFrameBytes = 64 * 1024;
    std::string huge = Encode(welcome);
    huge += std::string("\x7F\xFF\xFF\xFF", 4); // tras una bienvenida buena, una trama que anuncia 2 GiB
    EXPECT_TRUE(attempt(huge) == "Llegó un mensaje dañado o fuera de los límites");
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false); // la prueba negativa comprueba que un fallo se ve
  }
  TestRoom();
  TestLeaving();
  TestRefusals();
  TestServerGone();
  TestDirectory();
  TestBackpressure();
  TestHeartbeat();
  TestImpostor();
  return TestSupport::Result();
}
