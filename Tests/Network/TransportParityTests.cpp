// Paridad de transportes (7C.2): el mismo guion por LanTransport y por RelayTransport, manejados solo como Transport, da los mismos eventos.
// Números de participante, mensajes, motivos, resultados y su orden en cada equipo; el relevo pasa por un ae-rooms en el propio proceso, todo en 127.0.0.1.
#include "Network/LanTransport.h"
#include "Network/RelayTransport.h"
#include "RoomServer/Server.h"
#include "TestSupport.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace Network;

namespace {
  using Clock = std::chrono::steady_clock;
  const GameKey GAME{"Prueba", 7};

  // Un participante visto solo como Transport, que es lo que usa la sesión del juego.
  struct Seat {
    std::unique_ptr<Transport> net;
    std::vector<Event> events;

    void Collect() {
      for (Event &event : net->Drain()) {
        events.push_back(std::move(event));
      }
    }

    void Tick() {
      if (net) {
        net->Update();
        Collect();
      }
    }

    std::size_t Count(EventKind kind) const {
      return static_cast<std::size_t>(std::ranges::count(events, kind, &Event::kind));
    }

    bool Has(EventKind kind, PeerId peer) const {
      return std::ranges::any_of(events, [&](const Event &event) { return event.kind == kind && event.peer == peer; });
    }
  };

  // Cómo se abre la sala y cómo se entra en cada camino; el guion es común.
  class Path {
  public:
    virtual ~Path() = default;
    virtual std::unique_ptr<Transport> Open() = 0; // el anfitrión, ya pidiendo su sala
    virtual bool Ready() const = 0; // ya se puede entrar
    virtual std::unique_ptr<Transport> Enter() = 0; // un invitado que pide entrar
    virtual void Pump() {} // lo que no es de ningún participante: el punto de encuentro
  };

  class LanPath final : public Path {
  public:
    std::unique_ptr<Transport> Open() override {
      auto host = std::make_unique<LanTransport>();
      EXPECT_TRUE(host->Host(0, "127.0.0.1"));
      port_ = host->GetPort();
      return host;
    }

    bool Ready() const override { return port_ != 0; }

    std::unique_ptr<Transport> Enter() override {
      auto guest = std::make_unique<LanTransport>();
      EXPECT_TRUE(guest->Join("127.0.0.1", port_));
      return guest;
    }

  private:
    std::uint16_t port_ = 0;
  };

  class RelayPath final : public Path {
  public:
    RelayPath() : server_(Options()) { EXPECT_TRUE(server_.Start()); }

    std::unique_ptr<Transport> Open() override {
      auto host = std::make_unique<RelayTransport>();
      RoomListing listing;
      listing.name = "Paridad";
      EXPECT_TRUE(host->Host(Address(), GAME, listing));
      host_ = host.get();
      return host;
    }

    bool Ready() const override { return host_ != nullptr && host_->GetState() == RelayState::Open; }

    std::unique_ptr<Transport> Enter() override {
      auto guest = std::make_unique<RelayTransport>();
      EXPECT_TRUE(guest->Join(Address(), GAME, host_->GetRoom()));
      return guest;
    }

    void Pump() override { server_.Update(0); }

  private:
    static AeRooms::Options Options() {
      AeRooms::Options options;
      options.bindAddress = "127.0.0.1";
      options.port = 0;
      options.games = {"Prueba"};
      return options;
    }

    RoomServerAddress Address() const { return {"127.0.0.1", server_.Port()}; }

    AeRooms::Server server_;
    RelayTransport *host_ = nullptr; // solo mientras dura el guion
  };

  std::string Kind(EventKind kind) {
    switch (kind) {
      case EventKind::Connected:
        return "Connected";
      case EventKind::Message:
        return "Message";
      case EventKind::Disconnected:
        return "Disconnected";
      case EventKind::Failed:
        return "Failed";
    }
    return "?";
  }

  std::string RoleText(Role role) { return role == Role::Host ? "Host" : role == Role::Guest ? "Guest" : "Offline"; }

  std::string List(const std::vector<PeerId> &peers) {
    std::string text = "[";
    for (const PeerId peer : peers) {
      text += (text.size() > 1 ? "," : "") + std::to_string(peer);
    }
    return text + "]";
  }

  std::string Yes(bool value) { return value ? "sí" : "no"; }

  // El guion: tres invitados, mensajes y sus resultados, un cuarto rechazado, una salida, una expulsión, un número reutilizado y el cierre.
  std::vector<std::string> Play(Path &path) {
    std::vector<std::string> log;
    std::array<Seat, 6> seats; // 0, el anfitrión; del 1 al 5, los invitados en el orden en que llegan
    Seat &host = seats[0];
    const auto until = [&](const std::function<bool()> &done, const char *what) {
      const auto start = Clock::now();
      while (!done()) {
        if (std::chrono::duration<float>(Clock::now() - start).count() >= 10.f) {
          log.push_back(std::string("PLAZO AGOTADO: ") + what);
          return;
        }
        path.Pump();
        for (Seat &seat : seats) {
          seat.Tick();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
    };

    host.net = path.Open();
    until([&] { return path.Ready(); }, "sala abierta");
    for (std::size_t i = 1; i <= 3; ++i) {
      seats[i].net = path.Enter();
      until([&] { return seats[i].Count(EventKind::Connected) == 1 && host.Count(EventKind::Connected) == i; }, "entra un invitado");
    }
    log.push_back("participantes " + List(host.net->Peers()) + " " + List(seats[1].net->Peers()) + "; papeles " + RoleText(host.net->GetRole()) + " " +
                  RoleText(seats[1].net->GetRole()));

    log.push_back("envío directo " + Yes(host.net->Send(3, "solo para el tres")));
    until([&] { return seats[2].Count(EventKind::Message) == 1; }, "mensaje directo");
    log.push_back("orden " + Yes(seats[1].net->Send(HostPeer, "orden del dos")));
    until([&] { return host.Count(EventKind::Message) == 1; }, "orden");
    log.push_back("difusión " + Yes(host.net->Broadcast("para todos")) + " " + Yes(seats[3].net->Broadcast("del cuatro a la sala")));
    until([&] { return seats[1].Count(EventKind::Message) == 1 && seats[2].Count(EventKind::Message) == 2 && seats[3].Count(EventKind::Message) == 1 &&
                       host.Count(EventKind::Message) == 2; },
          "difusión");
    const std::size_t biggest = host.net->GetLimits().messageBytes;
    log.push_back("rechazos " + Yes(host.net->Send(3, "")) + Yes(host.net->Send(9, "nadie")) + Yes(host.net->Send(3, std::string(biggest + 1, 'x'))) +
                  Yes(seats[1].net->Send(5, "a otro")) + Yes(host.net->Broadcast("")));

    seats[4].net = path.Enter();
    until([&] { return seats[4].Count(EventKind::Failed) == 1; }, "cuarto rechazado");
    log.push_back("rechazado: papel " + RoleText(seats[4].net->GetRole()) + ", participantes " + List(seats[4].net->Peers()) + ", difusión sin nadie " +
                  Yes(seats[4].net->Broadcast("nadie me oye")));

    seats[1].net->Stop();
    until([&] { return host.Has(EventKind::Disconnected, 2); }, "salida");
    log.push_back("tras salir: papel " + RoleText(seats[1].net->GetRole()) + ", participantes " + List(seats[1].net->Peers()) + ", envío " +
                  Yes(seats[1].net->Send(HostPeer, "tarde")));

    host.net->Disconnect(3, "Fuera de aquí");
    host.Collect();
    log.push_back("expulsión en el acto " + Yes(host.Has(EventKind::Disconnected, 3)) + ", participantes " + List(host.net->Peers()));
    until([&] { return seats[2].Has(EventKind::Disconnected, HostPeer); }, "expulsión");

    seats[5].net = path.Enter();
    until([&] { return seats[5].Count(EventKind::Connected) == 1 && host.Count(EventKind::Connected) == 4; }, "número reutilizado");
    log.push_back("tras volver a entrar " + List(host.net->Peers()));

    host.net->Stop();
    host.Collect();
    until([&] { return seats[3].Has(EventKind::Disconnected, HostPeer) && seats[5].Has(EventKind::Disconnected, HostPeer); }, "cierre");
    log.push_back("tras cerrar: papeles " + RoleText(host.net->GetRole()) + " " + RoleText(seats[3].net->GetRole()) + ", participantes " +
                  List(host.net->Peers()) + " " + List(seats[3].net->Peers()));

    for (std::size_t i = 0; i < seats.size(); ++i) {
      for (const Event &event : seats[i].events) {
        log.push_back(std::to_string(i) + ": " + Kind(event.kind) + " " + std::to_string(event.peer) + " «" + event.data + "»");
      }
    }
    return log;
  }

  bool Contains(const std::vector<std::string> &log, const std::string &line) { return std::ranges::find(log, line) != log.end(); }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false); // la prueba negativa comprueba que un fallo se ve
  }
  LanPath lan;
  const std::vector<std::string> direct = Play(lan);
  RelayPath relay;
  const std::vector<std::string> relayed = Play(relay);

  // El guion por LAN es la referencia: primero se comprueba que dice lo esperado, luego que el relevo dice lo mismo.
  EXPECT_TRUE(std::ranges::none_of(direct, [](const std::string &line) { return line.starts_with("PLAZO"); }));
  EXPECT_TRUE(Contains(direct, "participantes [2,3,4] [1]; papeles Host Guest"));
  EXPECT_TRUE(Contains(direct, "0: Connected 2 «»") && Contains(direct, "0: Connected 4 «»") && Contains(direct, "0: Message 2 «orden del dos»"));
  EXPECT_TRUE(Contains(direct, "2: Message 1 «solo para el tres»") && Contains(direct, "3: Message 1 «para todos»"));
  EXPECT_TRUE(Contains(direct, "4: Failed 1 «La sala está llena»"));
  EXPECT_TRUE(Contains(direct, "0: Disconnected 2 «El jugador salió de la sala»") && Contains(direct, "0: Disconnected 3 «Fuera de aquí»"));
  EXPECT_TRUE(Contains(direct, "2: Disconnected 1 «Fuera de aquí»") && Contains(direct, "3: Disconnected 1 «El anfitrión cerró la sala»"));
  EXPECT_TRUE(Contains(direct, "tras volver a entrar [2,4]"));
  EXPECT_TRUE(direct == relayed);
  if (direct != relayed) {
    const std::size_t lines = std::max(direct.size(), relayed.size());
    for (std::size_t i = 0; i < lines; ++i) {
      const std::string a = i < direct.size() ? direct[i] : "";
      const std::string b = i < relayed.size() ? relayed[i] : "";
      std::printf("%s LAN: %s\n   relevo: %s\n", a == b ? " " : "*", a.c_str(), b.c_str());
    }
  }
  return TestSupport::Result();
}
