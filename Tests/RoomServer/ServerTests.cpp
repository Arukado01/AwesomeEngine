// El punto de encuentro (7C.2) en el propio proceso: relojes inyectados, clientes TCP a mano por 127.0.0.1 y cada límite.
// Todo escucha y conecta en 127.0.0.1 (y 127.0.0.2 para otra IPv4): nada sale a la red ni despierta al cortafuegos.
#include "Network/RoomProtocol.h"
#include "RoomServer/Server.h"
#include "RoomServer/Sockets.h"
#include "TestSupport.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace Network;
namespace Net = AeRooms::Net;
namespace fs = std::filesystem;

namespace {
  constexpr std::int64_t DECEMBER_2026 = 1796904000; // 2026-12-10T12:00:00Z
  constexpr std::int64_t JANUARY_2027 = 1798765200; // 2027-01-01T01:00:00Z
  constexpr std::uint32_t SECOND_LOOPBACK = 0x7F000002; // 127.0.0.2: otra IPv4 del mismo equipo
  const GameKey GAME{"Prueba", 1};

  struct Received {
    RoomFrame type = RoomFrame::Hello;
    std::string body; // sin longitud ni tipo
    std::string whole; // la trama entera, tal cual llegó
  };

  // Un cliente TCP a mano: escribe bytes tal cual y separa las tramas que llegan.
  class Client {
  public:
    Client(std::uint16_t port, std::uint32_t from) {
      std::string error;
      socket_ = Net::Connect(Net::Loopback, port, 2000, error, from);
    }
    ~Client() { Net::Close(socket_); }
    Client(const Client &) = delete;
    Client &operator=(const Client &) = delete;

    bool Connected() const { return socket_ != Net::Invalid; }

    // Escribe lo que quepa ahora; devuelve cuánto salió.
    std::size_t Push(std::string_view bytes) {
      std::size_t sent = 0;
      if (socket_ != Net::Invalid) {
        (void)Net::Send(socket_, bytes.data(), bytes.size(), sent);
      }
      return sent;
    }

    void Pump() {
      if (socket_ == Net::Invalid || closed_ || !reading) {
        return;
      }
      std::vector<char> chunk(64 * 1024);
      for (;;) {
        std::size_t received = 0;
        const Net::Io io = Net::Receive(socket_, chunk.data(), chunk.size(), received);
        if (io == Net::Io::Done) {
          in_.append(chunk.data(), received);
          continue;
        }
        if (io != Net::Io::WouldBlock) {
          closed_ = true;
        }
        return;
      }
    }

    std::optional<Received> Next() {
      const FramePiece piece = CutFrame(in_, 2u << 20);
      if (piece.cut != FrameCut::Complete) {
        return std::nullopt;
      }
      Received frame;
      frame.type = piece.type;
      frame.body = std::string(piece.body);
      frame.whole = in_.substr(0, piece.size);
      in_.erase(0, piece.size);
      return frame;
    }

    bool Closed() const { return closed_; }
    void Drop() {
      Net::Close(socket_);
      socket_ = Net::Invalid;
    }

    bool reading = true; // false: no lee nada, como un invitado colgado

  private:
    Net::Handle socket_ = Net::Invalid;
    std::string in_;
    bool closed_ = false;
  };

  AeRooms::Options Defaults() {
    AeRooms::Options options;
    options.bindAddress = "127.0.0.1";
    options.port = 0;
    options.games = {"Prueba", "Otro"};
    // Todas las pruebas salen de 127.0.0.1: los topes por IPv4 se suben y cada prueba baja el suyo.
    options.maxConnectionsPerAddress = 200;
    options.maxPendingPerAddress = 50;
    options.maxPending = 50;
    options.maxRoomsPerAddress = 64;
    options.publishesPerMinute = 600;
    options.joinsPerMinute = 600;
    options.connectsPerMinute = 6000;
    options.addressListsPerSecond = 100;
    options.addressListBurst = 100;
    options.monthlyEgressBytes = 0;
    return options;
  }

  // El servidor con relojes de mentira: el tiempo solo pasa cuando la prueba lo adelanta.
  struct World {
    double now = 1000.0;
    std::int64_t utc = DECEMBER_2026;
    std::unique_ptr<AeRooms::Server> server;
    std::vector<std::unique_ptr<Client>> clients;
    std::vector<std::string> log;

    explicit World(const AeRooms::Options &options = Defaults()) { Restart(options); }

    void Restart(const AeRooms::Options &options) {
      server.reset();
      server = std::make_unique<AeRooms::Server>(options, [this] { return now; }, [this] { return utc; });
      EXPECT_TRUE(server->Start());
      Collect();
    }

    void Collect() {
      for (std::string &line : server->TakeLog()) {
        log.push_back(std::move(line));
      }
    }

    Client &Open(std::uint32_t from = 0) {
      clients.push_back(std::make_unique<Client>(server->Port(), from));
      EXPECT_TRUE(clients.back()->Connected());
      return *clients.back();
    }

    void Step() {
      server->Update(0);
      for (const auto &client : clients) {
        client->Pump();
      }
      Collect();
      std::this_thread::sleep_for(std::chrono::milliseconds(1)); // lo justo para que los paquetes de 127.0.0.1 lleguen
    }

    bool Until(const std::function<bool()> &done, int steps = 3000) {
      for (int i = 0; i < steps; ++i) {
        if (done()) {
          return true;
        }
        Step();
      }
      return done();
    }

    void Settle(int steps = 40) {
      for (int i = 0; i < steps; ++i) {
        Step();
      }
    }

    void Advance(double seconds) {
      now += seconds;
      Settle(5);
    }

    // Escribe todo, dejando que el servidor lea mientras tanto.
    bool Write(Client &client, std::string_view bytes) {
      std::size_t done = 0;
      for (int i = 0; i < 20000 && done < bytes.size(); ++i) {
        done += client.Push(bytes.substr(done));
        if (done < bytes.size()) {
          Step();
        }
      }
      return done == bytes.size();
    }

    // La siguiente trama que llega a client.
    std::optional<Received> Expect(Client &client, int steps = 3000) {
      std::optional<Received> frame;
      Until([&] { return (frame = client.Next()).has_value(); }, steps);
      return frame;
    }

    bool Closed(Client &client, int steps = 3000) {
      return Until([&] { return client.Closed(); }, steps);
    }

    bool Logged(std::string_view text) const {
      return std::any_of(log.begin(), log.end(), [&](const std::string &line) { return line.find(text) != std::string::npos; });
    }
  };

  std::optional<RoomRefusal> RefusalOf(const std::optional<Received> &frame) {
    RefusedMessage refused;
    if (!frame || frame->type != RoomFrame::Refused || !Decode(frame->body, refused)) {
      return std::nullopt;
    }
    return refused.code;
  }

  std::string Reason(const std::optional<Received> &frame) {
    RoomClosedMessage closed;
    PeerLeftMessage left;
    if (frame && frame->type == RoomFrame::RoomClosed && Decode(frame->body, closed)) {
      return closed.reason;
    }
    if (frame && frame->type == RoomFrame::PeerLeft && Decode(frame->body, left)) {
      return left.reason;
    }
    return "?";
  }

  // Se conecta y saluda con ese papel; la bienvenida se queda en welcome si se pide.
  Client &Hello(World &world, ClientRole role, const GameKey &game = GAME, std::uint32_t from = 0, WelcomeMessage *welcome = nullptr) {
    Client &client = world.Open(from);
    HelloMessage hello;
    hello.role = role;
    hello.game = game;
    EXPECT_TRUE(world.Write(client, Encode(hello)));
    const auto frame = world.Expect(client);
    WelcomeMessage read;
    EXPECT_TRUE(frame && frame->type == RoomFrame::Welcome && Decode(frame->body, read));
    if (welcome != nullptr) {
      *welcome = read;
    }
    return client;
  }

  RoomListing Listing(std::string name = "Sala de Ana", std::uint8_t capacity = 4, bool listed = true) {
    RoomListing listing;
    listing.name = std::move(name);
    listing.capacity = capacity;
    listing.level = "Instalación";
    listing.mode = "Archivo fantasma";
    listing.listed = listed;
    return listing;
  }

  struct Owned {
    Client *client = nullptr;
    RoomId room{};
    RoomSecret secret{};
  };

  Owned Publish(World &world, const RoomListing &listing = Listing(), const GameKey &game = GAME, std::uint32_t from = 0) {
    Owned owned;
    owned.client = &Hello(world, ClientRole::Owner, game, from);
    PublishMessage publish;
    publish.listing = listing;
    EXPECT_TRUE(world.Write(*owned.client, Encode(publish)));
    const auto frame = world.Expect(*owned.client);
    PublishedMessage published;
    EXPECT_TRUE(frame && frame->type == RoomFrame::Published && Decode(frame->body, published));
    owned.room = published.room;
    owned.secret = published.secret;
    return owned;
  }

  // Un invitado que pide entrar; la respuesta queda en answer (Joined o Refused).
  Client &Join(World &world, const RoomId &room, std::optional<Received> &answer, const GameKey &game = GAME, std::uint32_t from = 0) {
    Client &guest = Hello(world, ClientRole::Guest, game, from);
    JoinMessage join;
    join.room = room;
    EXPECT_TRUE(world.Write(guest, Encode(join)));
    answer = world.Expect(guest);
    return guest;
  }

  // Entra y comprueba que él recibe su número y el dueño se entera.
  Client &Enter(World &world, Owned &owner, std::uint8_t expectedPeer) {
    std::optional<Received> answer;
    Client &guest = Join(world, owner.room, answer);
    JoinedMessage joined;
    EXPECT_TRUE(answer && answer->type == RoomFrame::Joined && Decode(answer->body, joined) && joined.peer == expectedPeer);
    const auto notice = world.Expect(*owner.client);
    PeerJoinedMessage peer;
    EXPECT_TRUE(notice && notice->type == RoomFrame::PeerJoined && Decode(notice->body, peer) && peer.peer == expectedPeer);
    return guest;
  }

  ListPage List(World &world, Client &browser, const ListQuery &query = {}) {
    ListMessage list;
    list.query = query;
    EXPECT_TRUE(world.Write(browser, Encode(list)));
    const auto frame = world.Expect(browser);
    RoomsMessage rooms;
    EXPECT_TRUE(frame && frame->type == RoomFrame::Rooms && Decode(frame->body, rooms));
    return rooms.page;
  }

  // La primera sala de la página, o una vacía: una página que no llegó es un fallo de la prueba, no una excepción que la tumba.
  RoomSummary First(const ListPage &page) { return page.rooms.empty() ? RoomSummary{} : page.rooms.front(); }

  std::string RawList(World &world, Client &browser) {
    ListMessage list;
    EXPECT_TRUE(world.Write(browser, Encode(list)));
    const auto frame = world.Expect(browser);
    return frame ? frame->whole : std::string();
  }

  std::string Packed(std::size_t size, char fill) {
    std::string packed(1, '\0'); // un cuerpo RAW de LanTransport
    packed.append(size, fill);
    return packed;
  }

  // (1) Publicar y listar: lo que dice la lista, la bienvenida, y que nunca lleva IPv4, puertos ni secretos; una sala privada no sale.
  void TestPublishAndList() {
    std::printf("publish and list\n");
    World world;
    WelcomeMessage welcome;
    Client &browser = Hello(world, ClientRole::Browser, GAME, 0, &welcome);
    EXPECT_TRUE(welcome.terms.heartbeatSeconds == 5 && welcome.terms.deadSeconds == 20 && welcome.terms.maxGuests == 3 &&
                welcome.terms.ownerFrameBytes == 512 * 1024 + 16 && welcome.terms.guestFrameBytes == 64 * 1024);
    const Owned owner = Publish(world);
    const ListPage page = List(world, browser);
    EXPECT_TRUE(page.total == 1 && page.otherVersions == 0 && page.rooms.size() == 1);
    if (!page.rooms.empty()) {
      const RoomSummary &room = page.rooms.front();
      EXPECT_TRUE(room.id == owner.room && room.name == "Sala de Ana" && room.level == "Instalación" && room.mode == "Archivo fantasma" && room.players == 1 &&
                  room.capacity == 4 && room.phase == RoomPhase::Waiting);
    }
    const std::string raw = RawList(world, browser);
    const std::string ip("\x7F\0\0\x01", 4);
    const std::string secret(reinterpret_cast<const char *>(owner.secret.data()), owner.secret.size());
    EXPECT_TRUE(!raw.empty() && raw.find("127.0.0.1") == std::string::npos && raw.find(ip) == std::string::npos && raw.find(secret) == std::string::npos);
    const Owned hidden = Publish(world, Listing("Sala privada", 4, false));
    EXPECT_TRUE(List(world, browser).total == 1); // la privada no sale en la lista
    std::optional<Received> answer;
    Join(world, hidden.room, answer);
    EXPECT_TRUE(answer && answer->type == RoomFrame::Joined); // pero se entra con su código
    EXPECT_TRUE(world.server->GetStats().rooms == 2 && world.server->GetStats().listedRooms == 1);
  }

  // (2) La llave de la sala: el juego y su versión; los de otro juego no la ven y los de otra versión la cuentan aparte.
  void TestGameKeys() {
    std::printf("game keys\n");
    World world;
    const Owned first = Publish(world, Listing("A uno"), {"Prueba", 1});
    Publish(world, Listing("A dos"), {"Prueba", 2});
    const Owned other = Publish(world, Listing("B uno"), {"Otro", 1});
    Client &browserA = Hello(world, ClientRole::Browser, {"Prueba", 1});
    ListPage page = List(world, browserA);
    EXPECT_TRUE(page.total == 1 && page.otherVersions == 1 && page.rooms.size() == 1 && page.rooms[0].name == "A uno");
    Client &browserB = Hello(world, ClientRole::Browser, {"Otro", 1});
    page = List(world, browserB);
    EXPECT_TRUE(page.total == 1 && page.otherVersions == 0 && First(page).id == other.room);
    Client &browserNew = Hello(world, ClientRole::Browser, {"Prueba", 3});
    page = List(world, browserNew);
    EXPECT_TRUE(page.total == 0 && page.otherVersions == 2);
    std::optional<Received> answer;
    Join(world, first.room, answer, {"Prueba", 2});
    EXPECT_TRUE(RefusalOf(answer) == RoomRefusal::OtherGameVersion);
    Join(world, first.room, answer, {"Otro", 1});
    EXPECT_TRUE(RefusalOf(answer) == RoomRefusal::RoomNotFound); // la sala de otro juego no existe para este
    Client &stranger = world.Open();
    HelloMessage hello;
    hello.role = ClientRole::Browser;
    hello.game = {"Nadie", 1};
    world.Write(stranger, Encode(hello));
    EXPECT_TRUE(RefusalOf(world.Expect(stranger)) == RoomRefusal::GameNotServed && world.Closed(stranger));
  }

  // (3) Páginas: el orden estable (con plaza, más jugadores, más antiguas), sin repetidas, y el filtro de las que esperan.
  void TestPaging() {
    std::printf("paging\n");
    World world;
    std::vector<Owned> owners;
    for (int i = 1; i <= 25; ++i) {
      char name[16];
      std::snprintf(name, sizeof name, "Sala %02d", i);
      owners.push_back(Publish(world, Listing(name, i == 12 ? 2 : 4)));
    }
    Enter(world, owners[2], 2); // Sala 03: dos jugadores
    Enter(world, owners[6], 2); // Sala 07: tres
    Enter(world, owners[6], 3);
    Enter(world, owners[11], 2); // Sala 12: llena (dos plazas)
    UpdateMessage update;
    update.secret = owners[9].secret;
    update.listing = Listing("Sala 10");
    update.listing.phase = RoomPhase::Playing;
    world.Write(*owners[9].client, Encode(update));
    world.Settle();
    Client &browser = Hello(world, ClientRole::Browser);
    std::set<RoomId> seen;
    std::vector<RoomSummary> all;
    for (std::uint16_t offset = 0; offset < 30; offset += 10) {
      ListQuery query;
      query.offset = offset;
      query.limit = 10;
      const ListPage page = List(world, browser, query);
      EXPECT_TRUE(page.total == 25 && page.offset == offset);
      for (const RoomSummary &room : page.rooms) {
        seen.insert(room.id);
        all.push_back(room);
      }
    }
    EXPECT_TRUE(seen.size() == 25 && all.size() == 25);
    if (all.size() == 25) {
      EXPECT_TRUE(all[0].name == "Sala 07" && all[0].players == 3 && all[1].name == "Sala 03" && all[1].players == 2 && all[2].name == "Sala 01");
      EXPECT_TRUE(all[23].name == "Sala 12" && all[24].name == "Sala 10" && all[24].phase == RoomPhase::Playing); // las que no admiten a nadie, al final
    }
    ListQuery waiting;
    waiting.waitingOnly = true;
    EXPECT_TRUE(List(world, browser, waiting).total == 23);
  }

  // (4) Reenvío: números 2, 3 y 4, el cuarto invitado rechazado, el número libre reutilizado, a uno, a todos y de vuelta; el cuerpo, intacto.
  void TestRelay() {
    std::printf("relay\n");
    World world;
    Owned owner = Publish(world);
    Client &two = Enter(world, owner, 2);
    Client &three = Enter(world, owner, 3);
    Client &four = Enter(world, owner, 4);
    std::optional<Received> answer;
    Join(world, owner.room, answer);
    EXPECT_TRUE(RefusalOf(answer) == RoomRefusal::RoomFull);
    Client &browser = Hello(world, ClientRole::Browser);
    EXPECT_TRUE(First(List(world, browser)).players == 4);

    // Un cuerpo PACKED con el bloque roto: el servidor no lo abre, así que llega byte a byte.
    const std::string corrupt("\x01\0\0\x40\0\xFF\xFE\xFD bloque roto", 18);
    world.Write(*owner.client, EncodeData(3, corrupt));
    const auto toThree = world.Expect(three);
    const auto data = toThree ? DecodeData(toThree->body) : std::nullopt;
    EXPECT_TRUE(data && data->first == OwnerPeer && data->second == corrupt);
    EXPECT_TRUE(toThree && toThree->whole == EncodeData(OwnerPeer, corrupt));

    const std::string everyone = Packed(3000, 'x');
    world.Write(*owner.client, EncodeData(AllGuests, everyone));
    for (Client *guest : {&two, &three, &four}) {
      const auto frame = world.Expect(*guest);
      EXPECT_TRUE(frame && frame->whole == EncodeData(OwnerPeer, everyone));
    }
    const std::string order = Packed(240, 'o');
    world.Write(four, EncodeData(OwnerPeer, order));
    const auto fromFour = world.Expect(*owner.client);
    EXPECT_TRUE(fromFour && fromFour->whole == EncodeData(4, order)); // el remitente lo escribe el servidor

    LeaveMessage leave;
    leave.reason = "El jugador salió de la sala";
    world.Write(three, Encode(leave));
    const auto left = world.Expect(*owner.client);
    if (!left || left->type != RoomFrame::PeerLeft) {
      std::printf("  al dueño le llegó %d en lugar de PeerLeft\n", left ? static_cast<int>(left->type) : -1);
    }
    EXPECT_TRUE(left && left->type == RoomFrame::PeerLeft && Reason(left) == "El jugador salió de la sala");
    EXPECT_TRUE(world.Closed(three));
    Enter(world, owner, 3); // el número libre se reutiliza
  }

  // (5) Suplantación: un invitado que escribe a otro número se queda fuera, y su dueño lo sabe.
  void TestSpoof() {
    std::printf("spoof\n");
    World world;
    Owned owner = Publish(world);
    Client &two = Enter(world, owner, 2);
    Enter(world, owner, 3);
    world.Write(two, EncodeData(3, Packed(10, 's')));
    EXPECT_TRUE(RefusalOf(world.Expect(two)) == RoomRefusal::BadRequest && world.Closed(two));
    const auto left = world.Expect(*owner.client);
    PeerLeftMessage message;
    EXPECT_TRUE(left && left->type == RoomFrame::PeerLeft && Decode(left->body, message) && message.peer == 2 &&
                message.reason == "Llegó un mensaje dañado o fuera de los límites");
  }

  // (6) Si el dueño se va, la sala termina y cada invitado sabe por qué: cierra, se corta o deja de responder.
  void TestOwnerLeaves() {
    std::printf("owner leaves\n");
    {
      World world;
      Owned owner = Publish(world);
      Client &guest = Enter(world, owner, 2);
      CloseMessage close;
      close.secret = owner.secret;
      close.reason = "Hasta luego";
      world.Write(*owner.client, Encode(close));
      const auto closed = world.Expect(guest);
      EXPECT_TRUE(closed && closed->type == RoomFrame::RoomClosed && Reason(closed) == "Hasta luego" && world.Closed(guest));
      Client &browser = Hello(world, ClientRole::Browser);
      EXPECT_TRUE(List(world, browser).total == 0 && world.server->GetStats().rooms == 0);
    }
    {
      World world;
      Owned owner = Publish(world);
      Client &guest = Enter(world, owner, 2);
      owner.client->Drop();
      EXPECT_TRUE(Reason(world.Expect(guest)) == "Se perdió la conexión con el anfitrión" && world.Closed(guest));
    }
    {
      World world;
      Owned owner = Publish(world);
      Client &guest = Enter(world, owner, 2);
      owner.client->reading = false;
      PingMessage ping;
      for (int i = 0; i < 5; ++i) {
        world.Write(guest, Encode(ping)); // el invitado sigue vivo; el dueño calla
        world.Advance(5.0);
        while (auto frame = guest.Next()) {
          if (frame->type == RoomFrame::RoomClosed) {
            EXPECT_TRUE(Reason(frame) == "El anfitrión dejó de responder");
            i = 5;
          }
        }
      }
      EXPECT_TRUE(world.Closed(guest) && world.server->GetStats().rooms == 0);
    }
  }

  // (7) Echar: el invitado recibe el motivo; el dueño ya lo sabe y no recibe PeerLeft; la plaza queda libre.
  void TestKick() {
    std::printf("kick\n");
    World world;
    Owned owner = Publish(world);
    Client &guest = Enter(world, owner, 2);
    KickMessage kick;
    kick.secret = owner.secret;
    kick.peer = 2;
    kick.reason = "Fuera de aquí";
    world.Write(*owner.client, Encode(kick));
    EXPECT_TRUE(Reason(world.Expect(guest)) == "Fuera de aquí" && world.Closed(guest));
    world.Settle();
    EXPECT_TRUE(!owner.client->Next().has_value());
    Client &browser = Hello(world, ClientRole::Browser);
    EXPECT_TRUE(First(List(world, browser)).players == 1);
  }

  // (8) El secreto: sin él no se cambia ni se cierra una sala, ni siquiera con el bueno desde otra conexión.
  void TestSecret() {
    std::printf("secret\n");
    World world;
    Owned owner = Publish(world);
    Client &guest = Enter(world, owner, 2);
    UpdateMessage update;
    update.secret = owner.secret;
    update.listing = Listing("Robada");
    world.Write(guest, Encode(update)); // el secreto bueno, desde la conexión de un invitado
    EXPECT_TRUE(RefusalOf(world.Expect(guest)) == RoomRefusal::NotOwner);
    Client &browser = Hello(world, ClientRole::Browser);
    CloseMessage close;
    close.secret = owner.secret;
    world.Write(browser, Encode(close));
    EXPECT_TRUE(RefusalOf(world.Expect(browser)) == RoomRefusal::NotOwner);
    Owned second = Publish(world, Listing("Otra"));
    update.listing = Listing("Cambiada");
    world.Write(*second.client, Encode(update)); // el secreto de otra sala
    EXPECT_TRUE(RefusalOf(world.Expect(*second.client)) == RoomRefusal::NotOwner);
    Client &viewer = Hello(world, ClientRole::Browser);
    const ListPage page = List(world, viewer);
    EXPECT_TRUE(page.total == 1 && First(page).name == "Sala de Ana");
    update.listing = Listing("Sala renombrada");
    world.Write(*owner.client, Encode(update));
    world.Settle();
    EXPECT_TRUE(First(List(world, viewer)).name == "Sala renombrada");
  }

  // (9) Tamaños: basura antes del saludo se corta sin contestar; otra versión se explica; cada papel tiene su tope.
  void TestFrameLimits() {
    std::printf("frame limits\n");
    World world;
    Client &web = world.Open();
    world.Write(web, "GET / HTTP/1.1\r\nHost: x\r\n\r\n");
    EXPECT_TRUE(world.Closed(web) && !web.Next().has_value());
    Client &huge = world.Open();
    world.Write(huge, std::string("\xFF\xFF\xFF\xF0\x01", 5)); // anuncia 4 GB: se corta sin reservar nada
    EXPECT_TRUE(world.Closed(huge) && world.server->GetStats().bufferedBytes < 1024);
    Client &future = world.Open();
    std::string newer = Encode(HelloMessage{});
    newer[RoomHeaderBytes + 4] = 9;
    world.Write(future, newer);
    EXPECT_TRUE(RefusalOf(world.Expect(future)) == RoomRefusal::OtherVersion);

    AeRooms::Options options = Defaults();
    options.ownerFrameBytes = 20000;
    options.guestFrameBytes = 2000;
    World limited(options);
    Owned owner = Publish(limited);
    Client &guest = Enter(limited, owner, 2);
    limited.Write(guest, EncodeData(OwnerPeer, Packed(2000, 'g')));
    EXPECT_TRUE(RefusalOf(limited.Expect(guest)) == RoomRefusal::TooLarge);
    EXPECT_TRUE(Reason(limited.Expect(*owner.client)) == "Llegó un mensaje dañado o fuera de los límites");
    Client &second = Enter(limited, owner, 2);
    limited.Write(*owner.client, EncodeData(2, Packed(20000, 'o')));
    EXPECT_TRUE(RefusalOf(limited.Expect(*owner.client)) == RoomRefusal::TooLarge);
    EXPECT_TRUE(Reason(limited.Expect(second)) == "Se perdió la conexión con el anfitrión");
  }

  // (10) Plazos: sin saludo, sin petición, una trama a medias y una lista olvidada.
  void TestTimeouts() {
    std::printf("timeouts\n");
    World world;
    Client &mute = world.Open();
    world.Settle(5);
    world.Advance(5.5);
    EXPECT_TRUE(RefusalOf(world.Expect(mute)) == RoomRefusal::TimedOut && world.Closed(mute));
    Client &idleOwner = Hello(world, ClientRole::Owner);
    world.Advance(10.5);
    EXPECT_TRUE(RefusalOf(world.Expect(idleOwner)) == RoomRefusal::TimedOut);
    Client &partial = Hello(world, ClientRole::Browser);
    const std::string list = Encode(ListMessage{});
    world.Write(partial, std::string_view(list).substr(0, 5));
    world.Settle(); // el servidor lee los 5 bytes ahora, antes de adelantar el reloj
    world.Advance(10.0);
    world.Write(partial, std::string_view(list).substr(5, 1)); // avanza, pero ninguna trama se completa
    world.Settle();
    world.Advance(5.5);
    EXPECT_TRUE(RefusalOf(world.Expect(partial)) == RoomRefusal::TimedOut);
    Client &forgotten = Hello(world, ClientRole::Browser);
    world.Advance(31.0);
    EXPECT_TRUE(world.Closed(forgotten) && !forgotten.Next().has_value()); // sin aviso
  }

  // (11) Cuentas: salas en total y por IPv4, conexiones por IPv4 y en total, y las que aún no saludaron.
  void TestCounts() {
    std::printf("counts\n");
    {
      AeRooms::Options options = Defaults();
      options.maxRooms = 2;
      World world(options);
      Publish(world);
      Publish(world);
      Client &third = Hello(world, ClientRole::Owner);
      PublishMessage publish;
      publish.listing = Listing();
      world.Write(third, Encode(publish));
      EXPECT_TRUE(RefusalOf(world.Expect(third)) == RoomRefusal::ServerFull);
    }
    {
      AeRooms::Options options = Defaults();
      options.maxRoomsPerAddress = 1;
      World world(options);
      Publish(world);
      Client &again = Hello(world, ClientRole::Owner);
      PublishMessage publish;
      publish.listing = Listing();
      world.Write(again, Encode(publish));
      EXPECT_TRUE(RefusalOf(world.Expect(again)) == RoomRefusal::AddressBusy);
      Publish(world, Listing(), GAME, SECOND_LOOPBACK); // desde otra IPv4 sí
      EXPECT_TRUE(world.server->GetStats().rooms == 2);
    }
    {
      AeRooms::Options options = Defaults();
      options.maxConnectionsPerAddress = 3;
      World world(options);
      Hello(world, ClientRole::Browser);
      Hello(world, ClientRole::Browser);
      Hello(world, ClientRole::Browser);
      Client &fourth = world.Open();
      EXPECT_TRUE(RefusalOf(world.Expect(fourth)) == RoomRefusal::AddressBusy && world.Closed(fourth));
      Hello(world, ClientRole::Browser, GAME, SECOND_LOOPBACK);
    }
    {
      AeRooms::Options options = Defaults();
      options.maxPending = 2;
      World world(options);
      world.Open();
      world.Open();
      world.Settle();
      Client &third = world.Open();
      EXPECT_TRUE(RefusalOf(world.Expect(third)) == RoomRefusal::ServerFull);
    }
    {
      AeRooms::Options options = Defaults();
      options.maxConnections = 3;
      World world(options);
      Hello(world, ClientRole::Browser);
      Hello(world, ClientRole::Browser);
      Hello(world, ClientRole::Browser);
      Client &extra = world.Open();
      EXPECT_TRUE(RefusalOf(world.Expect(extra)) == RoomRefusal::ServerFull);
    }
  }

  // (12) Ritmos: listas por conexión y por IPv4, publicaciones, entradas (también las fallidas) y cambios de la lista.
  void TestRates() {
    std::printf("rates\n");
    {
      World world;
      Client &browser = Hello(world, ClientRole::Browser);
      for (int i = 0; i < 5; ++i) {
        List(world, browser);
      }
      world.Write(browser, Encode(ListMessage{}));
      EXPECT_TRUE(RefusalOf(world.Expect(browser)) == RoomRefusal::RateLimited);
      Client &patient = Hello(world, ClientRole::Browser);
      for (int i = 0; i < 8; ++i) {
        List(world, patient);
        world.Advance(1.0); // una por segundo: nunca se rechaza
      }
    }
    {
      AeRooms::Options options = Defaults();
      options.addressListsPerSecond = 1;
      options.addressListBurst = 6;
      World world(options);
      Client &a = Hello(world, ClientRole::Browser);
      Client &b = Hello(world, ClientRole::Browser);
      for (int i = 0; i < 3; ++i) {
        List(world, a);
        List(world, b);
      }
      world.Write(a, Encode(ListMessage{}));
      EXPECT_TRUE(RefusalOf(world.Expect(a)) == RoomRefusal::RateLimited);
    }
    {
      AeRooms::Options options = Defaults();
      options.publishesPerMinute = 2;
      World world(options);
      Publish(world);
      Publish(world);
      Client &third = Hello(world, ClientRole::Owner);
      PublishMessage publish;
      publish.listing = Listing();
      world.Write(third, Encode(publish));
      EXPECT_TRUE(RefusalOf(world.Expect(third)) == RoomRefusal::RateLimited);
    }
    {
      AeRooms::Options options = Defaults();
      options.joinsPerMinute = 3;
      World world(options);
      std::optional<Received> answer;
      for (int i = 0; i < 3; ++i) {
        Join(world, RoomId{1, 2, 3, 4, 5, 6, 7, static_cast<std::uint8_t>(i)}, answer);
        EXPECT_TRUE(RefusalOf(answer) == RoomRefusal::RoomNotFound);
      }
      Join(world, RoomId{9, 9, 9, 9, 9, 9, 9, 9}, answer);
      EXPECT_TRUE(RefusalOf(answer) == RoomRefusal::RateLimited); // probar códigos tiene su ritmo
    }
    {
      World world;
      Owned owner = Publish(world);
      for (int i = 1; i <= 15; ++i) {
        UpdateMessage update;
        update.secret = owner.secret;
        update.listing = Listing("Nombre " + std::to_string(i));
        world.Write(*owner.client, Encode(update));
      }
      world.Settle();
      Client &browser = Hello(world, ClientRole::Browser);
      EXPECT_TRUE(First(List(world, browser)).name == "Nombre 10"); // ráfaga de 10: los demás se descartan
      world.Advance(1.0);
      UpdateMessage later;
      later.secret = owner.secret;
      later.listing = Listing("Nombre tardío");
      world.Write(*owner.client, Encode(later));
      world.Settle();
      EXPECT_TRUE(First(List(world, browser)).name == "Nombre tardío");
      EXPECT_TRUE(!owner.client->Closed());
    }
  }

  // (13) Un invitado que no lee se queda fuera cuando su cola pasa del tope; el dueño lo sabe y el otro invitado sigue recibiendo.
  void TestSlowGuest() {
    std::printf("slow guest\n");
    AeRooms::Options options = Defaults();
    options.ownerFrameBytes = 64 * 1024;
    options.guestQueueBytes = 64 * 1024;
    options.roomBytesPerSecond = 1e9;
    options.roomBurstBytes = 1e9;
    World world(options);
    Owned owner = Publish(world);
    Client &stuck = Enter(world, owner, 2);
    Client &fine = Enter(world, owner, 3);
    stuck.reading = false;
    const std::string block = Packed(60000, 'b');
    std::size_t delivered = 0;
    bool dropped = false;
    for (int i = 0; i < 400 && !dropped; ++i) {
      world.Write(*owner.client, EncodeData(2, block));
      world.Write(*owner.client, EncodeData(3, Packed(100, 'f')));
      world.Step();
      while (auto frame = fine.Next()) {
        delivered += frame->type == RoomFrame::Data ? 1 : 0;
      }
      while (auto frame = owner.client->Next()) {
        dropped = dropped || (frame->type == RoomFrame::PeerLeft && Reason(frame) == "La conexión no recibe los mensajes a tiempo");
      }
    }
    EXPECT_TRUE(dropped);
    world.Settle();
    while (auto frame = fine.Next()) {
      delivered += frame->type == RoomFrame::Data ? 1 : 0;
    }
    EXPECT_TRUE(delivered > 0 && !fine.Closed() && world.server->GetStats().guests == 1);
    std::printf("  el atascado se cortó; el otro recibió %zu mensajes\n", delivered);
  }

  // (14) Ritmo por sala: por encima del tope se lee más despacio, sin cortar a nadie, y al pasar el tiempo llega todo.
  void TestShaping() {
    std::printf("shaping\n");
    AeRooms::Options options = Defaults();
    options.roomBytesPerSecond = 10000;
    options.roomBurstBytes = 10000;
    World world(options);
    Owned owner = Publish(world);
    Client &guest = Enter(world, owner, 2);
    for (int i = 0; i < 6; ++i) {
      world.Write(*owner.client, EncodeData(2, Packed(5990, 'r'))); // 6 tramas de 5997 bytes: caben en los búferes del sistema
    }
    world.Settle(200);
    int arrived = 0;
    while (auto frame = guest.Next()) {
      arrived += frame->type == RoomFrame::Data ? 1 : 0;
    }
    EXPECT_TRUE(arrived == 1); // la ráfaga de 10 KB da para una trama entera y parte de otra
    for (int second = 0; second < 5; ++second) {
      world.Advance(1.0);
      world.Settle(50);
      while (auto frame = guest.Next()) {
        arrived += frame->type == RoomFrame::Data ? 1 : 0;
      }
    }
    EXPECT_TRUE(arrived == 6 && !owner.client->Closed() && !guest.Closed());
    std::printf("  llegaron %d de 6\n", arrived);
  }

  // (15) Salida al tope: lo abierto sigue, pero no entran salas ni invitados nuevos.
  void TestEgressCap() {
    std::printf("egress cap\n");
    AeRooms::Options options = Defaults();
    options.egressBytesPerSecond = 1000;
    World world(options);
    Owned owner = Publish(world);
    Client &guest = Enter(world, owner, 2);
    for (int i = 0; i < 4; ++i) {
      world.Write(*owner.client, EncodeData(2, Packed(4000, 'e')));
    }
    int arrived = 0;
    world.Until([&] {
      while (auto frame = guest.Next()) {
        arrived += frame->type == RoomFrame::Data ? 1 : 0;
      }
      return arrived == 4;
    });
    EXPECT_TRUE(arrived == 4);
    std::optional<Received> answer;
    Join(world, owner.room, answer);
    EXPECT_TRUE(RefusalOf(answer) == RoomRefusal::ServerBusy);
    Client &late = Hello(world, ClientRole::Owner);
    PublishMessage publish;
    publish.listing = Listing("Tarde");
    world.Write(late, Encode(publish));
    EXPECT_TRUE(RefusalOf(world.Expect(late)) == RoomRefusal::ServerBusy);
    world.Advance(6.0); // la media de 5 s baja: se vuelve a admitir
    Join(world, owner.room, answer);
    EXPECT_TRUE(answer && answer->type == RoomFrame::Joined);
  }

  // (16) Cupo del mes: se pasa, se rechaza, sobrevive a un reinicio en su archivo y se libera al cambiar de mes.
  void TestMonthlyCap() {
    std::printf("monthly cap\n");
    const fs::path folder = fs::temp_directory_path() / ("ae-rooms-month-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(folder);
    AeRooms::Options options = Defaults();
    options.monthlyEgressBytes = 3000;
    options.usageFile = (folder / "usage.txt").string();
    {
      World world(options);
      Owned owner = Publish(world);
      Client &guest = Enter(world, owner, 2);
      world.Write(*owner.client, EncodeData(2, Packed(5000, 'm')));
      EXPECT_TRUE(world.Expect(guest).has_value());
      Client &late = Hello(world, ClientRole::Owner);
      PublishMessage publish;
      publish.listing = Listing("Tarde");
      world.Write(late, Encode(publish));
      EXPECT_TRUE(RefusalOf(world.Expect(late)) == RoomRefusal::ServerBusy);
    }
    std::ifstream saved(options.usageFile);
    std::string month;
    std::uint64_t bytes = 0;
    EXPECT_TRUE(saved >> month >> bytes && month == "2026-12" && bytes > 3000);
    saved.close();
    {
      World world(options); // reiniciado en el mismo mes: sigue al tope
      Client &late = Hello(world, ClientRole::Owner);
      PublishMessage publish;
      publish.listing = Listing("Tras reiniciar");
      world.Write(late, Encode(publish));
      EXPECT_TRUE(RefusalOf(world.Expect(late)) == RoomRefusal::ServerBusy);
      world.utc = JANUARY_2027;
      world.Advance(1.0);
      Publish(world, Listing("Enero"));
      EXPECT_TRUE(world.server->GetStats().rooms == 1 && world.Logged("month 2027-01 starts"));
    }
    std::error_code ignored;
    fs::remove_all(folder, ignored);
  }

  // (17) Todo lo pendiente pasa del tope: se corta a quien más tiene en su cola.
  void TestTotalQueue() {
    std::printf("total queue\n");
    AeRooms::Options options = Defaults();
    options.ownerFrameBytes = 64 * 1024;
    options.guestQueueBytes = 4 * 1024 * 1024;
    options.totalQueueBytes = 300 * 1024;
    options.roomBytesPerSecond = 1e9;
    options.roomBurstBytes = 1e9;
    World world(options);
    Owned first = Publish(world, Listing("Primera"));
    Owned second = Publish(world, Listing("Segunda"));
    Client &a = Enter(world, first, 2);
    Client &b = Enter(world, second, 2);
    a.reading = false;
    b.reading = false;
    bool dropped = false;
    for (int i = 0; i < 400 && !dropped; ++i) {
      world.Write(*first.client, EncodeData(2, Packed(60000, 'a')));
      if (i % 4 == 0) {
        world.Write(*second.client, EncodeData(2, Packed(60000, 'b')));
      }
      world.Step();
      while (auto frame = first.client->Next()) {
        dropped = dropped || frame->type == RoomFrame::PeerLeft;
      }
    }
    EXPECT_TRUE(dropped && world.Logged("queue limit"));
    world.Settle();
    EXPECT_TRUE(!second.client->Next().has_value() && world.server->GetStats().guests == 1); // el de la otra sala, con menos cola, sigue
  }

  // (18) Nombres y plazas que no valen.
  void TestNames() {
    std::printf("names\n");
    World world;
    for (const std::string &name : {std::string("Sala\x01"), std::string("Sala\xE2\x80\xAE"), std::string(49, 'a'), std::string("Sala "), std::string()}) {
      Client &owner = Hello(world, ClientRole::Owner);
      PublishMessage publish;
      publish.listing = Listing(name);
      world.Write(owner, Encode(publish));
      EXPECT_TRUE(RefusalOf(world.Expect(owner)) == RoomRefusal::BadText);
    }
    for (const std::uint8_t capacity : {std::uint8_t(1), std::uint8_t(5)}) {
      Client &owner = Hello(world, ClientRole::Owner);
      PublishMessage publish;
      publish.listing = Listing("Sala", capacity);
      world.Write(owner, Encode(publish));
      EXPECT_TRUE(RefusalOf(world.Expect(owner)) == RoomRefusal::BadRequest);
    }
    EXPECT_TRUE(world.server->GetStats().rooms == 0);
  }

  // (19) Cierre del servidor: cada uno recibe el motivo antes de que se corte.
  void TestShutdown() {
    std::printf("shutdown\n");
    World world;
    Owned owner = Publish(world);
    Client &guest = Enter(world, owner, 2);
    Client &browser = Hello(world, ClientRole::Browser);
    world.server->Shutdown("Adiós");
    world.Collect();
    for (int i = 0; i < 200 && !(owner.client->Closed() && guest.Closed() && browser.Closed()); ++i) {
      owner.client->Pump();
      guest.Pump();
      browser.Pump();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    const auto toOwner = owner.client->Next();
    RefusedMessage refused;
    EXPECT_TRUE(toOwner && toOwner->type == RoomFrame::Refused && Decode(toOwner->body, refused) && refused.code == RoomRefusal::Shutdown && refused.reason == "Adiós");
    EXPECT_TRUE(Reason(guest.Next()) == "Adiós" && RefusalOf(browser.Next()) == RoomRefusal::Shutdown);
    EXPECT_TRUE(owner.client->Closed() && guest.Closed() && browser.Closed() && !world.server->Running() && world.Logged("stopped"));
  }

  // (20) El registro: huellas de la IPv4 que cambian cada día, nunca la IPv4; con logAddresses, la IPv4.
  void TestLog() {
    std::printf("log\n");
    {
      AeRooms::Options options = Defaults();
      options.statsSeconds = 2.f;
      World world(options);
      Owned owner = Publish(world);
      Enter(world, owner, 2);
      world.Advance(2.5); // la línea de cifras antes de que el silencio cierre la sala
      const bool clientAddress = std::any_of(world.log.begin(), world.log.end(), [](const std::string &line) {
        return line.find("127.0.0.1") != std::string::npos && line.find("listening on") == std::string::npos; // la del propio servidor sí sale
      });
      EXPECT_TRUE(world.Logged("room open") && world.Logged("ip#") && world.Logged("stats rooms=1") && !clientAddress);
    }
    {
      AeRooms::Options options = Defaults();
      options.logAddresses = true;
      World world(options);
      Publish(world);
      EXPECT_TRUE(world.Logged("ip=127.0.0.1"));
    }
  }

  // (21) Latidos: Ping de vuelta con su número, y el servidor late a quien calla.
  void TestHeartbeat() {
    std::printf("heartbeat\n");
    World world;
    Owned owner = Publish(world);
    PingMessage ping;
    ping.nonce = 4242;
    world.Write(*owner.client, Encode(ping));
    const auto pong = world.Expect(*owner.client);
    PongMessage read;
    EXPECT_TRUE(pong && pong->type == RoomFrame::Pong && Decode(pong->body, read) && read.nonce == 4242);
    world.Advance(6.0);
    const auto beat = world.Expect(*owner.client);
    EXPECT_TRUE(beat && beat->type == RoomFrame::Ping);
    PongMessage answer;
    world.Write(*owner.client, Encode(answer));
    world.Advance(6.0);
    world.Write(*owner.client, Encode(answer));
    world.Advance(6.0);
    world.Write(*owner.client, Encode(answer));
    world.Advance(6.0);
    EXPECT_TRUE(!owner.client->Closed() && world.server->GetStats().rooms == 1); // quien contesta sigue vivo pasados los 20 s
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false); // la prueba negativa comprueba que un fallo se ve
  }
  if (!Net::Startup()) {
    std::printf("la red del sistema no arrancó\n");
    return 1;
  }
  TestPublishAndList();
  TestGameKeys();
  TestPaging();
  TestRelay();
  TestSpoof();
  TestOwnerLeaves();
  TestKick();
  TestSecret();
  TestFrameLimits();
  TestTimeouts();
  TestCounts();
  TestRates();
  TestSlowGuest();
  TestShaping();
  TestEgressCap();
  TestMonthlyCap();
  TestTotalQueue();
  TestNames();
  TestShutdown();
  TestLog();
  TestHeartbeat();
  return TestSupport::Result();
}
