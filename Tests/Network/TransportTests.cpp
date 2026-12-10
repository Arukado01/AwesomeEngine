// Transporte TCP (7B): anfitrión y tres invitados en 127.0.0.1 con puertos efímeros, límites, saludo, cortes y desconexiones.
// Todo escucha solo en 127.0.0.1: ni la red local ni el cortafuegos de Windows se enteran.
#include "Network/Compression.h"
#include "Network/LanTransport.h"
#include "TestSupport.h"

#include <SFML/Network/IpAddress.hpp>
#include <SFML/Network/TcpListener.hpp>
#include <SFML/Network/TcpSocket.hpp>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <vector>

using Network::Event;
using Network::EventKind;
using Network::PeerId;

namespace {
  using Clock = std::chrono::steady_clock;
  const std::string LOOPBACK = "127.0.0.1";

  float Since(Clock::time_point start) { return std::chrono::duration<float>(Clock::now() - start).count(); }

  // Repite tick hasta que done se cumple; false si pasa el plazo.
  bool Until(const std::function<bool()> &done, const std::function<void()> &tick, float seconds = 5.f) {
    const auto start = Clock::now();
    while (!done()) {
      if (Since(start) >= seconds) {
        return false;
      }
      tick();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return true;
  }

  // Un transporte con los eventos que va soltando.
  struct Node {
    Network::LanTransport net;
    std::vector<Event> events;

    explicit Node(Network::Limits limits = {}) : net(limits) {}

    void Tick() {
      net.Update();
      for (Event &event : net.Drain()) {
        events.push_back(std::move(event));
      }
    }

    // peer 0: de cualquiera.
    std::size_t Count(EventKind kind, PeerId peer = 0) const {
      return static_cast<std::size_t>(std::ranges::count_if(events, [&](const Event &event) { return event.kind == kind && (peer == 0 || event.peer == peer); }));
    }

    const Event *Find(EventKind kind, PeerId peer = 0) const {
      const auto found = std::ranges::find_if(events, [&](const Event &event) { return event.kind == kind && (peer == 0 || event.peer == peer); });
      return found == events.end() ? nullptr : &*found;
    }

    std::vector<std::string> Messages(PeerId peer = 0) const {
      std::vector<std::string> messages;
      for (const Event &event : events) {
        if (event.kind == EventKind::Message && (peer == 0 || event.peer == peer)) {
          messages.push_back(event.data);
        }
      }
      return messages;
    }

    PeerId LastConnected() const {
      PeerId id = 0;
      for (const Event &event : events) {
        if (event.kind == EventKind::Connected) {
          id = event.peer;
        }
      }
      return id;
    }
  };

  std::string Frame(std::string_view payload) {
    std::string frame;
    for (int shift = 24; shift >= 0; shift -= 8) {
      frame.push_back(static_cast<char>((payload.size() >> shift) & 0xFF));
    }
    frame.append(payload);
    return frame;
  }

  std::string Hello(std::string_view magic = "AELN", unsigned char version = 1) {
    std::string payload(1, '\x03');
    payload.append(magic);
    payload.push_back(static_cast<char>(version));
    return Frame(payload);
  }

  std::string Data(std::string_view text) { return Frame(std::string(1, '\0') + std::string(text)); }

  // Cliente TCP a mano: escribe tramas tal cual y lee las que llegan.
  struct Raw {
    sf::TcpSocket socket;
    std::string incoming;
    bool closed = false;

    bool Connect(std::uint16_t port) {
      if (socket.connect(sf::IpAddress::LocalHostV4, port, sf::seconds(2)) != sf::Socket::Status::Done) {
        return false;
      }
      socket.setBlocking(false);
      return true;
    }

    bool Write(std::string_view bytes) {
      std::size_t done = 0;
      while (done < bytes.size()) {
        std::size_t sent = 0;
        const auto status = socket.send(bytes.data() + done, bytes.size() - done, sent);
        done += sent;
        if (status == sf::Socket::Status::Done) {
          return true;
        }
        if (status != sf::Socket::Status::Partial && status != sf::Socket::Status::NotReady) {
          return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
      return true;
    }

    void Pump() {
      std::array<char, 64 * 1024> buffer{};
      while (!closed) {
        std::size_t received = 0;
        const auto status = socket.receive(buffer.data(), buffer.size(), received);
        if (status == sf::Socket::Status::Done) {
          incoming.append(buffer.data(), received);
        } else if (status == sf::Socket::Status::NotReady || status == sf::Socket::Status::Partial) {
          return;
        } else {
          closed = true;
        }
      }
    }

    std::optional<std::string> NextFrame() {
      if (incoming.size() < 4) {
        return std::nullopt;
      }
      std::size_t length = 0;
      for (int i = 0; i < 4; ++i) {
        length = (length << 8) | static_cast<unsigned char>(incoming[static_cast<std::size_t>(i)]);
      }
      if (incoming.size() < 4 + length) {
        return std::nullopt;
      }
      std::string payload = incoming.substr(4, length);
      incoming.erase(0, 4 + length);
      return payload;
    }
  };

  // Un invitado a mano que saludó y recibió la bienvenida con su identificador.
  bool Admit(Raw &raw, Node &host) {
    if (!raw.Connect(host.net.GetPort()) || !raw.Write(Hello())) {
      return false;
    }
    std::optional<std::string> welcome;
    const bool ok = Until([&] { return welcome.has_value(); }, [&] {
      host.Tick();
      raw.Pump();
      welcome = raw.NextFrame();
    });
    return ok && welcome->size() == 10 && (*welcome)[0] == '\x04' && welcome->substr(1, 4) == "AELN";
  }

  // Un puerto de 127.0.0.1 en el que nadie escucha: se reserva y se suelta.
  std::uint16_t ClosedPort() {
    sf::TcpListener reservation;
    EXPECT_TRUE(reservation.listen(0, sf::IpAddress::LocalHostV4) == sf::Socket::Status::Done);
    const std::uint16_t port = reservation.getLocalPort();
    reservation.close();
    return port;
  }

  std::string Random(std::size_t size, unsigned seed) {
    std::mt19937 generator(seed);
    std::string bytes(size, '\0');
    for (char &byte : bytes) {
      byte = static_cast<char>(generator() & 0xFF);
    }
    return bytes;
  }

  std::string Json(std::size_t bytes) {
    std::string json = "{\"tick\":7,\"agents\":[";
    for (std::size_t i = 0; json.size() < bytes; ++i) {
      json += "{\"id\":" + std::to_string(i) + ",\"x\":" + std::to_string(i * 13 % 997) + ",\"pose\":\"crouch\",\"alert\":false},";
    }
    json.resize(bytes);
    return json;
  }

  // Une un invitado al anfitrión y espera a que los dos lo vean.
  bool Connect(Node &host, Node &guest) {
    if (!guest.net.Join(LOOPBACK, host.net.GetPort())) {
      return false;
    }
    const std::size_t before = host.Count(EventKind::Connected);
    return Until([&] { return guest.Count(EventKind::Connected, Network::HostPeer) == 1 && host.Count(EventKind::Connected) == before + 1; }, [&] {
      host.Tick();
      guest.Tick();
    });
  }

  bool Contains(const std::vector<std::string> &list, std::string_view value) { return std::ranges::find(list, value) != list.end(); }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }

  // 1. Sala con tres invitados (2, 3 y 4): mensajes en los dos sentidos, directo y difusión, grandes, un cuarto rechazado y el identificador libre reutilizado.
  {
    Node host;
    EXPECT_TRUE(host.net.Host(0, LOOPBACK));
    const std::uint16_t port = host.net.GetPort();
    EXPECT_TRUE(port != 0 && host.net.GetRole() == Network::Role::Host && host.net.Status().find(std::to_string(port)) != std::string::npos);
    std::vector<std::unique_ptr<Node>> guests;
    for (int i = 0; i < 3; ++i) {
      guests.push_back(std::make_unique<Node>());
      EXPECT_TRUE(guests.back()->net.Join(LOOPBACK, port) && guests.back()->net.GetRole() == Network::Role::Guest);
      EXPECT_FALSE(guests.back()->net.Send(Network::HostPeer, "antes de tiempo")); // aún no lo admitieron
    }
    const auto tickAll = [&] {
      host.Tick();
      for (auto &guest : guests) {
        guest->Tick();
      }
    };
    EXPECT_TRUE(Until([&] { return host.Count(EventKind::Connected) == 3 && std::ranges::all_of(guests, [](const auto &guest) { return guest->Count(EventKind::Connected, Network::HostPeer) == 1; }); }, tickAll));
    EXPECT_TRUE(host.net.Peers() == std::vector<PeerId>({2, 3, 4}));
    for (const auto &guest : guests) {
      EXPECT_TRUE(guest->net.Peers() == std::vector<PeerId>({Network::HostPeer}) && guest->net.GetPort() == port);
    }

    // Cada invitado se presenta: así se sabe qué identificador le dio el anfitrión.
    for (std::size_t i = 0; i < guests.size(); ++i) {
      EXPECT_TRUE(guests[i]->net.Send(Network::HostPeer, "soy " + std::to_string(i)));
    }
    EXPECT_TRUE(Until([&] { return host.Count(EventKind::Message) == 3; }, tickAll));
    std::map<std::size_t, PeerId> idOf;
    for (const Event &event : host.events) {
      if (event.kind == EventKind::Message && event.data.starts_with("soy ")) {
        idOf[std::stoul(event.data.substr(4))] = event.peer;
      }
    }
    EXPECT_TRUE(idOf.size() == 3 && idOf[0] != idOf[1] && idOf[1] != idOf[2] && idOf[0] != idOf[2]);

    // Directo a uno y difusión a todos, en orden.
    EXPECT_TRUE(host.net.Send(idOf[1], "solo para ti"));
    EXPECT_TRUE(host.net.Broadcast("para todos"));
    EXPECT_TRUE(Until([&] { return std::ranges::all_of(guests, [](const auto &guest) { return Contains(guest->Messages(), "para todos"); }); }, tickAll));
    EXPECT_TRUE(guests[1]->Messages() == std::vector<std::string>({"solo para ti", "para todos"}));
    EXPECT_TRUE(guests[0]->Messages() == std::vector<std::string>({"para todos"}) && guests[2]->Messages() == std::vector<std::string>({"para todos"}));
    for (const auto &guest : guests) {
      EXPECT_TRUE(guest->Find(EventKind::Message)->peer == Network::HostPeer);
    }

    // Grandes: una instantánea comprimible y ruido que no se comprime, en los dos sentidos.
    const std::string snapshot = Json(200 * 1024);
    const std::string noise = Random(300 * 1024, 9);
    EXPECT_TRUE(host.net.Send(idOf[0], snapshot) && host.net.Send(idOf[0], noise));
    EXPECT_TRUE(host.net.Queued(idOf[0]) > 0); // sin Update todavía no salió nada
    EXPECT_TRUE(guests[2]->net.Send(Network::HostPeer, snapshot));
    EXPECT_TRUE(Until([&] { return guests[0]->Messages().size() == 3 && host.Count(EventKind::Message, idOf[2]) == 2; }, tickAll));
    EXPECT_TRUE(guests[0]->Messages()[1] == snapshot && guests[0]->Messages()[2] == noise);
    EXPECT_TRUE(host.Messages(idOf[2]).back() == snapshot);
    EXPECT_TRUE(Until([&] { return host.net.Queued(idOf[0]) == 0; }, tickAll));

    // Cuarto invitado: no llega a conectarse y sabe por qué.
    Node fourth;
    EXPECT_TRUE(fourth.net.Join(LOOPBACK, port));
    EXPECT_TRUE(Until([&] { return fourth.Count(EventKind::Failed) == 1; }, [&] {
      tickAll();
      fourth.Tick();
    }));
    EXPECT_TRUE(fourth.Find(EventKind::Failed) && fourth.Find(EventKind::Failed)->data == "La sala está llena");
    EXPECT_TRUE(fourth.Count(EventKind::Connected) == 0 && fourth.net.GetRole() == Network::Role::Offline);
    EXPECT_TRUE(host.Count(EventKind::Connected) == 3 && host.net.Peers().size() == 3);

    // Un invitado sale: el anfitrión lo ve con su motivo y el siguiente que entra recibe el identificador libre más bajo.
    guests[1]->net.Stop();
    EXPECT_TRUE(guests[1]->net.Drain().empty() && guests[1]->net.GetRole() == Network::Role::Offline && guests[1]->net.Peers().empty());
    EXPECT_TRUE(Until([&] { return host.Count(EventKind::Disconnected, idOf[1]) == 1; }, tickAll));
    EXPECT_TRUE(host.Find(EventKind::Disconnected, idOf[1])->data == "El jugador salió de la sala");
    Node late;
    EXPECT_TRUE(Connect(host, late));
    EXPECT_TRUE(host.LastConnected() == idOf[1]);
    EXPECT_TRUE(host.net.Peers() == std::vector<PeerId>({2, 3, 4}));
  }

  // 2. El anfitrión echa a uno con un motivo y después cierra la sala: cada invitado lo sabe y se queda sin conexión.
  {
    Node host;
    EXPECT_TRUE(host.net.Host(0, LOOPBACK));
    Node first;
    Node second;
    EXPECT_TRUE(Connect(host, first) && Connect(host, second));
    const PeerId firstId = 2;
    host.net.Disconnect(firstId, "Expulsado en la prueba");
    const std::vector<Event> local = host.net.Drain();
    EXPECT_TRUE(local.size() == 1 && local[0].kind == EventKind::Disconnected && local[0].peer == firstId && local[0].data == "Expulsado en la prueba");
    EXPECT_TRUE(Until([&] { return first.Count(EventKind::Disconnected) == 1; }, [&] {
      host.Tick();
      first.Tick();
    }));
    EXPECT_TRUE(first.Find(EventKind::Disconnected)->data == "Expulsado en la prueba" && first.Find(EventKind::Disconnected)->peer == Network::HostPeer);
    EXPECT_TRUE(first.net.GetRole() == Network::Role::Offline && first.net.GetPort() == 0 && !first.net.Send(Network::HostPeer, "x"));

    host.net.Stop();
    EXPECT_TRUE(host.net.Drain().empty() && host.net.GetRole() == Network::Role::Offline && host.net.Peers().empty() && host.net.GetPort() == 0);
    EXPECT_TRUE(host.net.Status() == "Sin conexión");
    EXPECT_TRUE(Until([&] { return second.Count(EventKind::Disconnected) == 1; }, [&] { second.Tick(); }));
    EXPECT_TRUE(second.Find(EventKind::Disconnected)->data == "El anfitrión cerró la sala" && second.net.GetRole() == Network::Role::Offline);
  }

  // 3. Límites de tamaño: vacío, uno de más, destinatario desconocido, exactamente el máximo y una cabecera que ya se pasa.
  {
    Network::Limits limits;
    limits.messageBytes = 64 * 1024;
    Node host(limits);
    Node guest(limits);
    EXPECT_TRUE(host.net.Host(0, LOOPBACK) && Connect(host, guest));
    EXPECT_TRUE(host.net.GetLimits().messageBytes == 64 * 1024);
    EXPECT_FALSE(guest.net.Send(Network::HostPeer, ""));
    EXPECT_FALSE(guest.net.Send(Network::HostPeer, std::string(64 * 1024 + 1, 'x')));
    EXPECT_FALSE(guest.net.Send(99, "x"));
    EXPECT_FALSE(host.net.Send(99, "x"));
    EXPECT_FALSE(host.net.Broadcast(std::string(64 * 1024 + 1, 'x')));
    const std::string biggest = Random(64 * 1024, 4);
    EXPECT_TRUE(guest.net.Send(Network::HostPeer, biggest));
    EXPECT_TRUE(Until([&] { return host.Count(EventKind::Message) == 1; }, [&] {
      host.Tick();
      guest.Tick();
    }));
    EXPECT_TRUE(host.Messages().front() == biggest);

    Raw raw;
    EXPECT_TRUE(Admit(raw, host));
    const PeerId rawId = host.LastConnected();
    const std::size_t messages = host.Count(EventKind::Message);
    EXPECT_TRUE(raw.Write(Frame(std::string(64 * 1024 + 6, '\0')).substr(0, 4))); // solo la cabecera: anuncia uno más que el máximo con compresión
    EXPECT_TRUE(Until([&] { return host.Count(EventKind::Disconnected, rawId) == 1; }, [&] { host.Tick(); }));
    EXPECT_TRUE(host.Count(EventKind::Message) == messages);
  }

  // 4. Cola desbordada: sin Update no sale nada; al pasar el tope el invitado lento queda fuera y su cola se descarta.
  {
    Network::Limits limits;
    limits.queuedBytes = 64 * 1024;
    Node host(limits);
    Node guest;
    EXPECT_TRUE(host.net.Host(0, LOOPBACK) && Connect(host, guest));
    const PeerId id = host.LastConnected();
    EXPECT_TRUE(host.net.Queued(id) == 0);
    const std::string chunk = Random(16 * 1024, 5);
    const std::size_t frame = 4 + 1 + chunk.size(); // cabecera, marca sin comprimir y el mensaje
    std::size_t accepted = 0;
    bool refused = false;
    for (int i = 0; i < 10 && !refused; ++i) {
      if (host.net.Send(id, chunk)) {
        ++accepted;
        EXPECT_TRUE(host.net.Queued(id) == accepted * frame);
      } else {
        refused = true;
      }
    }
    EXPECT_TRUE(refused && accepted == 3);
    const std::vector<Event> events = host.net.Drain();
    EXPECT_TRUE(events.size() == 1 && events[0].kind == EventKind::Disconnected && events[0].peer == id &&
                events[0].data == "La conexión no recibe los mensajes a tiempo");
    EXPECT_TRUE(host.net.Queued(id) == 0 && host.net.Peers().empty());
    EXPECT_TRUE(Until([&] { return guest.Count(EventKind::Disconnected) == 1; }, [&] { guest.Tick(); }));
  }

  // 5. Plazos: una conexión que no saluda se cierra sin avisar a nadie; un mensaje a medias desconecta a quien lo dejó.
  {
    Network::Limits limits;
    limits.partialSeconds = 0.3f;
    limits.connectSeconds = 0.5f;
    Node host(limits);
    EXPECT_TRUE(host.net.Host(0, LOOPBACK));
    Raw mute;
    EXPECT_TRUE(mute.Connect(host.net.GetPort()));
    EXPECT_TRUE(Until([&] { return mute.closed; }, [&] {
      host.Tick();
      mute.Pump();
    }));
    EXPECT_TRUE(host.events.empty() && mute.incoming.empty());

    Raw slow;
    EXPECT_TRUE(Admit(slow, host));
    const PeerId id = host.LastConnected();
    EXPECT_TRUE(slow.Write(Data("0123456789").substr(0, 9))); // cabecera y 5 de los 11 bytes del cuerpo
    const auto start = Clock::now();
    EXPECT_TRUE(Until([&] { return host.Count(EventKind::Disconnected, id) == 1; }, [&] { host.Tick(); }));
    EXPECT_TRUE(Since(start) >= 0.25f);
    EXPECT_TRUE(host.Find(EventKind::Disconnected, id)->data == "Un mensaje quedó a medias demasiado tiempo" && host.Count(EventKind::Message) == 0);
  }

  // 6. Tramas cortadas y juntas conservan los límites, una comprimida a mano también vale y lo que el anfitrión difunde viaja comprimido.
  {
    Node host;
    EXPECT_TRUE(host.net.Host(0, LOOPBACK));
    Raw raw;
    EXPECT_TRUE(Admit(raw, host));
    const PeerId id = host.LastConnected();
    const std::string first = Data("fragmentado");
    EXPECT_TRUE(raw.Write(first.substr(0, 2)));
    for (int i = 0; i < 20; ++i) {
      host.Tick();
    }
    EXPECT_TRUE(host.Count(EventKind::Message) == 0); // media cabecera no es un mensaje
    EXPECT_TRUE(raw.Write(first.substr(2)) && raw.Write(Data("segundo") + Data("tercero")));
    const std::string snapshot = Json(50 * 1024);
    EXPECT_TRUE(raw.Write(Frame(Network::PackMessage(snapshot))));
    EXPECT_TRUE(Until([&] { return host.Count(EventKind::Message) == 4; }, [&] { host.Tick(); }));
    EXPECT_TRUE(host.Messages(id) == std::vector<std::string>({"fragmentado", "segundo", "tercero", snapshot}));

    const std::string state = Json(100 * 1024);
    EXPECT_TRUE(host.net.Broadcast(state));
    std::optional<std::string> wire;
    EXPECT_TRUE(Until([&] { return wire.has_value(); }, [&] {
      host.Tick();
      raw.Pump();
      wire = raw.NextFrame();
    }));
    EXPECT_TRUE(wire && (*wire)[0] == '\x01' && wire->size() < state.size() / 3);
    EXPECT_TRUE(wire && Network::UnpackMessage(*wire, host.net.GetLimits().messageBytes) == state);
  }

  // 7. Saludos: otra versión recibe la explicación antes del cierre; otra marca se cierra sin más; un servidor mudo no es una sala.
  {
    Node host;
    EXPECT_TRUE(host.net.Host(0, LOOPBACK));
    Raw other;
    EXPECT_TRUE(other.Connect(host.net.GetPort()) && other.Write(Hello("AELN", 9)));
    std::optional<std::string> answer;
    EXPECT_TRUE(Until([&] { return answer.has_value(); }, [&] {
      host.Tick();
      other.Pump();
      answer = other.NextFrame();
    }));
    EXPECT_TRUE(answer == std::string("\x02") + "La sala usa otra versión de la red");
    EXPECT_TRUE(Until([&] { return other.closed; }, [&] { other.Pump(); }));

    Raw stranger;
    EXPECT_TRUE(stranger.Connect(host.net.GetPort()) && stranger.Write(Hello("HTTP", 1)));
    EXPECT_TRUE(Until([&] { return stranger.closed; }, [&] {
      host.Tick();
      stranger.Pump();
    }));
    EXPECT_TRUE(stranger.incoming.empty() && host.events.empty());

    sf::TcpListener silent;
    EXPECT_TRUE(silent.listen(0, sf::IpAddress::LocalHostV4) == sf::Socket::Status::Done);
    silent.setBlocking(false);
    sf::TcpSocket accepted;
    Network::Limits quick;
    quick.connectSeconds = 0.5f;
    Node guest(quick);
    EXPECT_TRUE(guest.net.Join(LOOPBACK, silent.getLocalPort()));
    EXPECT_TRUE(Until([&] { return guest.Count(EventKind::Failed) == 1; }, [&] {
      (void)silent.accept(accepted);
      guest.Tick();
    }));
    EXPECT_TRUE(guest.Find(EventKind::Failed)->data == "El equipo remoto no respondió como una sala" && guest.Count(EventKind::Connected) == 0);
  }

  // 8. Conexión a un puerto cerrado de este equipo: falla dentro del plazo, nunca anuncia Connected y no deja enviar.
  {
    Network::Limits quick;
    quick.connectSeconds = 1.f;
    Node guest(quick);
    EXPECT_TRUE(guest.net.Join(LOOPBACK, ClosedPort()));
    EXPECT_FALSE(guest.net.Send(Network::HostPeer, "x"));
    EXPECT_TRUE(guest.net.Peers().empty());
    const auto start = Clock::now();
    EXPECT_TRUE(Until([&] { return guest.Count(EventKind::Failed) == 1; }, [&] { guest.Tick(); }, 5.f));
    EXPECT_TRUE(Since(start) < 4.f);
    EXPECT_TRUE(guest.Count(EventKind::Connected) == 0 && guest.net.GetRole() == Network::Role::Offline && !guest.net.Send(Network::HostPeer, "x"));
  }

  // 9. Entradas inválidas y un puerto ocupado: devuelven false y lo cuentan con Failed.
  {
    Node node;
    EXPECT_FALSE(node.net.Join("", 1));
    EXPECT_FALSE(node.net.Join(LOOPBACK, 0));
    EXPECT_FALSE(node.net.Join("::1", 5000));
    EXPECT_FALSE(node.net.Host(0, "no-es-una-ip"));
    EXPECT_FALSE(node.net.Host(0, "::1"));
    const std::vector<Event> failures = node.net.Drain();
    EXPECT_TRUE(failures.size() == 1 && failures[0].kind == EventKind::Failed); // cada intento empieza limpio: queda el último
    EXPECT_TRUE(node.net.GetRole() == Network::Role::Offline);
    Node first;
    Node second;
    EXPECT_TRUE(first.net.Host(0, LOOPBACK));
    EXPECT_FALSE(second.net.Host(first.net.GetPort(), LOOPBACK));
    const std::vector<Event> busy = second.net.Drain();
    EXPECT_TRUE(busy.size() == 1 && busy[0].kind == EventKind::Failed && busy[0].data.find(std::to_string(first.net.GetPort())) != std::string::npos);
  }

  // 10. Un nombre de equipo en lugar de la IPv4: se resuelve en otro hilo y la conexión sigue igual.
  {
    Node host;
    Node guest;
    EXPECT_TRUE(host.net.Host(0, LOOPBACK));
    EXPECT_TRUE(guest.net.Join("localhost", host.net.GetPort()));
    EXPECT_TRUE(Until([&] { return guest.Count(EventKind::Connected) == 1 || guest.Count(EventKind::Failed) == 1; }, [&] {
      host.Tick();
      guest.Tick();
    }));
    EXPECT_TRUE(guest.Count(EventKind::Connected) == 1);
  }

  // 11. Eventos sin recoger: el que inunda queda fuera y la cola de eventos nunca pasa de su tope.
  {
    Network::Limits limits;
    limits.events = 8;
    Node host(limits);
    Node guest;
    EXPECT_TRUE(host.net.Host(0, LOOPBACK) && Connect(host, guest));
    const PeerId id = host.LastConnected();
    for (int i = 0; i < 20; ++i) {
      EXPECT_TRUE(guest.net.Send(Network::HostPeer, "mensaje " + std::to_string(i)));
    }
    EXPECT_TRUE(Until([&] { return guest.Count(EventKind::Disconnected) == 1; }, [&] {
      host.net.Update(); // sin Drain: los eventos se acumulan
      guest.Tick();
    }));
    const std::vector<Event> pending = host.net.Drain();
    EXPECT_TRUE(pending.size() <= 8);
    EXPECT_TRUE(std::ranges::any_of(pending, [&](const Event &event) {
      return event.kind == EventKind::Disconnected && event.peer == id && event.data == "Llegaron demasiados mensajes sin procesar";
    }));
  }

  // 12. Presupuesto por Update: con dos mensajes por vuelta, cinco llegados juntos salen en tres vueltas y en orden.
  {
    Network::Limits limits;
    limits.messagesPerUpdate = 2;
    Node host(limits);
    EXPECT_TRUE(host.net.Host(0, LOOPBACK));
    Raw raw;
    EXPECT_TRUE(Admit(raw, host));
    EXPECT_TRUE(raw.Write(Data("1") + Data("2") + Data("3") + Data("4") + Data("5")));
    std::this_thread::sleep_for(std::chrono::milliseconds(100)); // los cinco ya esperan en el sistema
    std::vector<std::size_t> perUpdate;
    std::vector<std::string> order;
    for (int i = 0; i < 3; ++i) {
      host.net.Update();
      std::size_t count = 0;
      for (const Event &event : host.net.Drain()) {
        if (event.kind == EventKind::Message) {
          ++count;
          order.push_back(event.data);
        }
      }
      perUpdate.push_back(count);
    }
    EXPECT_TRUE(perUpdate == std::vector<std::size_t>({2, 2, 1}));
    EXPECT_TRUE(order == std::vector<std::string>({"1", "2", "3", "4", "5"}));
  }

  return TestSupport::Result();
}
