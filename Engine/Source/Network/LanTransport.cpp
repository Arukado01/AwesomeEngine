#include "Network/LanTransport.h"

#include "Network/Compression.h"
#include "NetworkText.h"
#include "Utils/Log.h"

#include <SFML/Network/Dns.hpp>
#include <SFML/Network/IpAddress.hpp>
#include <SFML/Network/SocketSelector.hpp>
#include <SFML/Network/TcpListener.hpp>
#include <SFML/Network/TcpSocket.hpp>
#include <SFML/System/Time.hpp>

#include <algorithm>
#include <chrono>
#include <deque>
#include <map>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

namespace Network {
  namespace {
    using Clock = std::chrono::steady_clock;

    constexpr std::size_t HEADER = 4; // longitud big-endian delante de cada trama
    constexpr std::size_t PACK_OVERHEAD = 5; // marca y tamaño original que añade un mensaje comprimido
    constexpr unsigned char RAW = 0; // mensaje sin comprimir (Compression.h)
    constexpr unsigned char PACKED = 1; // mensaje comprimido (Compression.h)
    constexpr unsigned char CLOSING = 2; // aviso de cierre: el motivo en UTF-8
    constexpr unsigned char HELLO = 3; // primera trama del invitado: marca y versión
    constexpr unsigned char WELCOME = 4; // respuesta del anfitrión que lo admite: marca, versión e identificador
    constexpr std::string_view MAGIC = "AELN"; // distingue este transporte de cualquier otro servicio TCP en el mismo puerto
    constexpr unsigned char VERSION = 1; // formato de las tramas; otro número no se entiende
    constexpr std::size_t REASON_BYTES = 200; // motivo de cierre más largo que viaja
    constexpr std::size_t CHUNK = 64 * 1024; // bytes que pide cada receive
    constexpr std::size_t EXTRA_PENDING = 4; // conexiones sin saludar que se esperan además de los invitados

    constexpr std::string_view OFFLINE = "Sin conexión";
    constexpr std::string_view ROOM_FULL = "La sala está llena";
    constexpr std::string_view OTHER_VERSION = "La sala usa otra versión de la red";
    constexpr std::string_view NOT_A_ROOM = "El equipo remoto no respondió como una sala";
    constexpr std::string_view REMOTE_CLOSED = "El otro equipo cerró la conexión";
    constexpr std::string_view LOST = "Se perdió la conexión";
    constexpr std::string_view OUT_OF_LIMITS = "Llegó un mensaje dañado o fuera de los límites";
    constexpr std::string_view FLOODED = "Llegaron demasiados mensajes sin procesar";
    constexpr std::string_view PARTIAL = "Un mensaje quedó a medias demasiado tiempo";
    constexpr std::string_view SLOW = "La conexión no recibe los mensajes a tiempo";
    constexpr std::string_view HOST_LEFT = "El anfitrión cerró la sala";
    constexpr std::string_view GUEST_LEFT = "El jugador salió de la sala";

    float Seconds(Clock::duration elapsed) { return std::chrono::duration<float>(elapsed).count(); }

    void PutBigEndian32(std::string &out, std::size_t value) {
      for (int shift = 24; shift >= 0; shift -= 8) {
        out.push_back(static_cast<char>((value >> shift) & 0xFF));
      }
    }

    std::size_t GetBigEndian32(const unsigned char *bytes) {
      return (std::size_t(bytes[0]) << 24) | (std::size_t(bytes[1]) << 16) | (std::size_t(bytes[2]) << 8) | bytes[3];
    }

    // Trama completa: longitud del cuerpo y el cuerpo.
    std::string Frame(std::string_view payload) {
      std::string frame;
      frame.reserve(HEADER + payload.size());
      PutBigEndian32(frame, payload.size());
      frame.append(payload);
      return frame;
    }

    std::string Control(unsigned char kind, std::string_view body) {
      std::string payload(1, static_cast<char>(kind));
      payload.append(body);
      return Frame(payload);
    }

    std::string Greeting(unsigned char kind, std::optional<PeerId> id) {
      std::string body(MAGIC);
      body.push_back(static_cast<char>(VERSION));
      if (id) {
        PutBigEndian32(body, *id);
      }
      return Control(kind, body);
    }

    // Motivo de cierre que llega de la red: solo se enseña si es texto válido; si no, el genérico.
    std::string ReasonFrom(std::string_view text) {
      if (text.empty() || text.size() > REASON_BYTES || !Text::IsPrintableUtf8(text)) {
        return std::string(REMOTE_CLOSED);
      }
      return std::string(text);
    }

    // Resolución de un nombre en otro hilo: Join no espera al DNS. El hilo solo escribe en este estado compartido.
    struct Lookup {
      std::mutex mutex;
      bool done = false;
      std::optional<sf::IpAddress> address;
    };

    // Hilos de resolución: se unen al salir del programa, antes de que SFML cierre los sockets del sistema (se construye después).
    class Lookups {
    public:
      Lookups() = default;
      Lookups(const Lookups &) = delete;
      Lookups &operator=(const Lookups &) = delete;

      ~Lookups() {
        for (auto &entry : threads_) {
          if (entry.second.joinable()) {
            entry.second.join();
          }
        }
      }

      std::shared_ptr<Lookup> Start(std::string name) {
        const std::lock_guard guard(mutex_);
        for (auto &[lookup, thread] : threads_) {
          bool done = false;
          {
            const std::lock_guard finished(lookup->mutex);
            done = lookup->done;
          }
          if (done && thread.joinable()) {
            thread.join(); // ya terminó: la espera es inmediata
          }
        }
        std::erase_if(threads_, [](const auto &entry) { return !entry.second.joinable(); });
        auto lookup = std::make_shared<Lookup>();
        threads_.emplace_back(lookup, std::thread([lookup, name = std::move(name)] {
          std::optional<sf::IpAddress> found;
          if (const auto addresses = sf::Dns::resolve(sf::String(name))) {
            for (const sf::IpAddress &address : *addresses) {
              if (address.isV4()) {
                found = address;
                break;
              }
            }
          }
          const std::lock_guard guard(lookup->mutex);
          lookup->address = found;
          lookup->done = true;
        }));
        return lookup;
      }

    private:
      std::mutex mutex_;
      std::vector<std::pair<std::shared_ptr<Lookup>, std::thread>> threads_;
    };

    Lookups &PendingLookups() {
      static Lookups lookups;
      return lookups;
    }

    // Una conexión TCP: su búfer de entrada, su cola de salida y en qué punto del saludo está.
    struct Link {
      enum class Phase {
        Resolving, // invitado: buscando la dirección del nombre
        Connecting, // invitado: la conexión TCP sigue en curso
        Greeting, // invitado: espera la bienvenida; anfitrión: espera el saludo
        Open // intercambia mensajes
      };

      sf::TcpSocket socket;
      std::unique_ptr<sf::SocketSelector> selector; // avisa cuando termina la conexión saliente; declarado después del socket, se destruye antes
      Phase phase = Phase::Open;
      std::shared_ptr<Lookup> lookup; // nombre en resolución
      Clock::time_point since = Clock::now(); // inicio de la conexión o de la espera del saludo
      std::vector<unsigned char> incoming; // bytes recibidos; los primeros consumed ya se entregaron
      std::size_t consumed = 0;
      std::optional<Clock::time_point> partialSince; // desde cuándo hay una trama a medias sin progreso
      std::deque<std::string> outgoing; // tramas por enviar; de la primera ya salieron offset bytes
      std::size_t offset = 0;
      std::size_t queued = 0; // bytes de outgoing que aún no salieron
      bool greeted = false; // anfitrión: llegó un saludo válido y espera sitio
      std::string answer; // anfitrión: motivo que se le explica al cerrar una conexión sin saludo válido

      void Enqueue(std::string frame) {
        queued += frame.size();
        outgoing.push_back(std::move(frame));
      }
    };
  } // namespace

  struct LanTransport::State {
    Limits limits;
    Role role = Role::Offline;
    sf::TcpListener listener;
    std::map<PeerId, std::unique_ptr<Link>> peers; // anfitrión: invitados admitidos; invitado: el anfitrión (HostPeer)
    std::vector<std::unique_ptr<Link>> pending; // anfitrión: conexiones aceptadas que aún no saludaron
    std::vector<Event> events;
    std::string status{OFFLINE};
    std::uint16_t port = 0;
    std::string target; // invitado: la dirección que escribió el jugador, para los mensajes
    std::vector<unsigned char> chunk = std::vector<unsigned char>(CHUNK);

    std::size_t MaxPayload() const { return limits.messageBytes + PACK_OVERHEAD; }

    // Añade un evento; un mensaje que no cabe devuelve false. Los avisos de conexión desplazan al mensaje más antiguo.
    bool Emit(EventKind kind, PeerId peer, std::string data) {
      if (events.size() >= limits.events) {
        if (kind == EventKind::Message) {
          return false;
        }
        const auto message = std::ranges::find(events, EventKind::Message, &Event::kind);
        events.erase(message == events.end() ? events.begin() : message);
      }
      events.push_back({kind, peer, std::move(data)});
      return true;
    }

    // Último intento de entregar lo pendiente y el motivo antes de cerrar; si la cola no sale entera, el motivo no se manda.
    void Farewell(Link &link, std::string_view reason) {
      if (link.phase == Link::Phase::Resolving || link.phase == Link::Phase::Connecting) {
        return;
      }
      while (!link.outgoing.empty()) {
        const std::string &frame = link.outgoing.front();
        std::size_t sent = 0;
        const auto status = link.socket.send(frame.data() + link.offset, frame.size() - link.offset, sent);
        link.offset += sent;
        link.queued -= sent;
        if (status != sf::Socket::Status::Done) {
          return; // la conexión no admite más ahora: una trama cortada no puede ir seguida del aviso
        }
        link.outgoing.pop_front();
        link.offset = 0;
      }
      const std::string frame = Control(CLOSING, Text::TruncateUtf8(reason, REASON_BYTES));
      std::size_t sent = 0;
      (void)link.socket.send(frame.data(), frame.size(), sent); // mejor esfuerzo: el cierre sigue igual
    }

    // Cierra con un participante y lo anuncia; notify: se le manda el motivo antes de cerrar.
    void Drop(PeerId id, std::string_view reason, bool notify) {
      const auto found = peers.find(id);
      if (found == peers.end()) {
        return;
      }
      Link &link = *found->second;
      const bool established = link.phase == Link::Phase::Open;
      if (notify) {
        Farewell(link, reason);
      }
      link.socket.disconnect();
      peers.erase(found);
      status = reason;
      LOG_INFO("LAN peer {} closed: {}", id, reason);
      Emit(established ? EventKind::Disconnected : EventKind::Failed, id, std::string(reason));
      if (role == Role::Guest) {
        role = Role::Offline; // sin anfitrión no queda nada que hacer
        port = 0;
      }
    }

    // Conexiones nuevas del anfitrión: esperan su saludo aparte, sin identificador ni plaza.
    void Accept() {
      for (std::size_t attempt = 0; attempt < limits.guests + EXTRA_PENDING; ++attempt) {
        auto link = std::make_unique<Link>();
        link->socket.setBlocking(false);
        if (listener.accept(link->socket) != sf::Socket::Status::Done) {
          return;
        }
        link->socket.setBlocking(false);
        link->phase = Link::Phase::Greeting;
        if (pending.size() >= limits.guests + EXTRA_PENDING) {
          link->socket.disconnect(); // demasiadas conexiones mudas a la vez: la nueva no espera
          continue;
        }
        pending.push_back(std::move(link));
      }
    }

    // Un saludo válido: entra con el menor identificador libre o, si no hay plaza, se le dice antes de cerrar.
    void Admit(std::unique_ptr<Link> link) {
      if (peers.size() >= limits.guests) {
        Farewell(*link, ROOM_FULL);
        link->socket.disconnect();
        LOG_INFO("LAN guest refused: the room is full");
        return;
      }
      PeerId id = FirstGuest;
      while (peers.contains(id)) {
        ++id;
      }
      link->phase = Link::Phase::Open;
      link->since = Clock::now();
      link->Enqueue(Greeting(WELCOME, id));
      peers.emplace(id, std::move(link));
      status = "Sala abierta en el puerto " + std::to_string(port) + " · " + std::to_string(peers.size()) + " invitado(s)";
      LOG_INFO("LAN guest {} joined", id);
      Emit(EventKind::Connected, id, "");
    }

    // Saludo o bienvenida: la marca, la versión y, en la bienvenida, el identificador. La versión se mira antes que el tamaño: otra puede traer más campos.
    static std::optional<std::string_view> CheckGreeting(std::string_view body, std::size_t size) {
      if (body.size() <= MAGIC.size() || body.substr(0, MAGIC.size()) != MAGIC) {
        return NOT_A_ROOM;
      }
      if (static_cast<unsigned char>(body[MAGIC.size()]) != VERSION) {
        return OTHER_VERSION;
      }
      if (body.size() != size) {
        return NOT_A_ROOM;
      }
      return std::nullopt;
    }

    // Una trama completa; devuelve el motivo si hay que cerrar. stop: no seguir leyendo de esta conexión en este Update.
    std::optional<std::string> OnFrame(PeerId id, Link &link, std::string_view payload, bool &stop) {
      const auto kind = static_cast<unsigned char>(payload.front());
      const std::string_view body = payload.substr(1);
      if (kind == CLOSING) {
        return ReasonFrom(body);
      }
      if (link.phase == Link::Phase::Greeting && role == Role::Host) {
        if (kind != HELLO) {
          return std::string(NOT_A_ROOM);
        }
        if (const auto problem = CheckGreeting(body, MAGIC.size() + 1)) {
          link.answer = *problem == OTHER_VERSION ? std::string(OTHER_VERSION) : std::string();
          return std::string(*problem);
        }
        link.greeted = true;
        stop = true; // lo que siga se lee cuando tenga identificador
        return std::nullopt;
      }
      if (link.phase == Link::Phase::Greeting) {
        if (kind != WELCOME) {
          return std::string(NOT_A_ROOM);
        }
        if (const auto problem = CheckGreeting(body, MAGIC.size() + 1 + 4)) {
          return std::string(*problem);
        }
        link.phase = Link::Phase::Open;
        status = "Conectado con " + target;
        LOG_INFO("LAN joined {} as guest {}", target, GetBigEndian32(reinterpret_cast<const unsigned char *>(body.data()) + MAGIC.size() + 1));
        Emit(EventKind::Connected, id, "");
        return std::nullopt;
      }
      if (kind != RAW && kind != PACKED) {
        return std::string(OUT_OF_LIMITS);
      }
      std::optional<std::string> message = UnpackMessage(payload, limits.messageBytes);
      if (!message || message->empty()) {
        return std::string(OUT_OF_LIMITS); // Send nunca manda un mensaje vacío
      }
      if (!Emit(EventKind::Message, id, std::move(*message))) {
        return std::string(FLOODED);
      }
      return std::nullopt;
    }

    // Separa las tramas completas del búfer, como mucho las que deja el presupuesto de este Update.
    std::optional<std::string> Parse(PeerId id, Link &link, std::size_t &messages, bool &stop) {
      bool progress = false;
      std::optional<std::string> problem;
      while (!stop && messages < limits.messagesPerUpdate) {
        const std::size_t available = link.incoming.size() - link.consumed;
        if (available < HEADER) {
          break;
        }
        const unsigned char *start = link.incoming.data() + link.consumed;
        const std::size_t length = GetBigEndian32(start);
        if (length == 0 || length > MaxPayload()) {
          problem = std::string(OUT_OF_LIMITS); // ni se espera: la cabecera ya dice que no cabe
          break;
        }
        if (available < HEADER + length) {
          break;
        }
        const std::string_view payload(reinterpret_cast<const char *>(start + HEADER), length);
        problem = OnFrame(id, link, payload, stop);
        link.consumed += HEADER + length;
        progress = true;
        ++messages;
        if (problem) {
          break;
        }
      }
      if (link.consumed > 0) {
        link.incoming.erase(link.incoming.begin(), link.incoming.begin() + static_cast<std::ptrdiff_t>(link.consumed));
        link.consumed = 0;
      }
      if (link.incoming.empty()) {
        link.partialSince.reset();
      } else if (progress || !link.partialSince) {
        link.partialSince = Clock::now(); // el plazo de una trama a medias cuenta desde el último avance
      }
      return problem;
    }

    // Lee lo disponible dentro del presupuesto y entrega los mensajes completos; devuelve el motivo si hay que cerrar.
    std::optional<std::string> Receive(PeerId id, Link &link) {
      std::size_t messages = 0;
      std::size_t bytes = 0;
      bool stop = false;
      if (auto problem = Parse(id, link, messages, stop)) {
        return problem;
      }
      while (!stop && messages < limits.messagesPerUpdate && bytes < limits.bytesPerUpdate) {
        std::size_t received = 0;
        const std::size_t wanted = std::min(chunk.size(), limits.bytesPerUpdate - bytes);
        const auto result = link.socket.receive(chunk.data(), wanted, received);
        if (result == sf::Socket::Status::NotReady || result == sf::Socket::Status::Partial) {
          break;
        }
        if (result == sf::Socket::Status::Disconnected) {
          return std::string(REMOTE_CLOSED);
        }
        if (result != sf::Socket::Status::Done || received == 0) {
          return std::string(LOST);
        }
        bytes += received;
        link.incoming.insert(link.incoming.end(), chunk.begin(), chunk.begin() + static_cast<std::ptrdiff_t>(received));
        if (auto problem = Parse(id, link, messages, stop)) {
          return problem;
        }
      }
      if (link.partialSince && Seconds(Clock::now() - *link.partialSince) >= limits.partialSeconds) {
        return std::string(PARTIAL);
      }
      return std::nullopt;
    }

    // Escribe la cola dentro del presupuesto; lo que el sistema no admite ahora espera al siguiente Update.
    std::optional<std::string> Flush(Link &link) {
      std::size_t budget = limits.bytesPerUpdate;
      while (!link.outgoing.empty() && budget > 0) {
        const std::string &frame = link.outgoing.front();
        const std::size_t amount = std::min(frame.size() - link.offset, budget);
        std::size_t sent = 0;
        const auto result = link.socket.send(frame.data() + link.offset, amount, sent);
        link.offset += sent;
        link.queued -= sent;
        budget -= sent;
        if (link.offset == frame.size()) {
          link.outgoing.pop_front();
          link.offset = 0;
        }
        if (result == sf::Socket::Status::NotReady || result == sf::Socket::Status::Partial) {
          return std::nullopt;
        }
        if (result != sf::Socket::Status::Done) {
          return std::string(LOST);
        }
      }
      return std::nullopt;
    }

    // Empieza la conexión TCP sin esperar; la termina Progress.
    std::optional<std::string> StartConnect(Link &link, sf::IpAddress address) {
      link.socket.setBlocking(false);
      const auto result = link.socket.connect(address, port);
      if (result == sf::Socket::Status::Done) {
        link.phase = Link::Phase::Greeting;
        link.Enqueue(Greeting(HELLO, std::nullopt));
        return std::nullopt;
      }
      if (result != sf::Socket::Status::NotReady) {
        return "No se pudo conectar con " + target;
      }
      link.phase = Link::Phase::Connecting;
      link.selector = std::make_unique<sf::SocketSelector>();
      if (!link.selector->add(link.socket, sf::SocketSelector::Send)) {
        return "No se pudo conectar con " + target;
      }
      return std::nullopt;
    }

    // Avanza la conexión del invitado: nombre, TCP y saludo, todo dentro del plazo de conexión.
    std::optional<std::string> Progress(Link &link) {
      const bool late = Seconds(Clock::now() - link.since) >= limits.connectSeconds;
      if (link.phase == Link::Phase::Resolving) {
        std::optional<sf::IpAddress> address;
        bool done = false;
        {
          const std::lock_guard guard(link.lookup->mutex);
          done = link.lookup->done;
          address = link.lookup->address;
        }
        if (!done) {
          return late ? std::optional<std::string>("Se agotó el plazo para encontrar «" + target + "»") : std::nullopt;
        }
        link.lookup.reset();
        if (!address) {
          return "No se encontró el equipo «" + target + "»";
        }
        if (auto problem = StartConnect(link, *address)) {
          return problem;
        }
      }
      if (link.phase == Link::Phase::Connecting) {
        const bool ready = link.selector->wait(sf::microseconds(1)) && link.selector->isReady(link.socket, sf::SocketSelector::Send);
        if (ready && link.socket.getRemoteAddress()) {
          link.selector.reset();
          link.phase = Link::Phase::Greeting; // TCP listo: falta que el anfitrión lo admita
          link.Enqueue(Greeting(HELLO, std::nullopt));
        } else if (ready) {
          return "No se pudo conectar con " + target + ": nadie espera en ese puerto";
        } else if (late) {
          return "Se agotó el plazo para conectar con " + target;
        }
      }
      if (link.phase == Link::Phase::Greeting && late) {
        return std::string(NOT_A_ROOM);
      }
      return std::nullopt;
    }

    // Conexiones del anfitrión que aún no saludaron: entran, se rechazan o caducan.
    void UpdatePending() {
      for (auto it = pending.begin(); it != pending.end();) {
        Link &link = **it;
        std::optional<std::string> problem = Receive(0, link);
        if (!problem && link.greeted) {
          auto admitted = std::move(*it);
          it = pending.erase(it);
          Admit(std::move(admitted));
          continue;
        }
        if (!problem && Seconds(Clock::now() - link.since) >= limits.connectSeconds) {
          problem = std::string(NOT_A_ROOM);
        }
        if (problem) {
          if (!link.answer.empty()) {
            Farewell(link, link.answer); // solo se explica a quien habla este transporte
          }
          link.socket.disconnect();
          it = pending.erase(it);
          continue;
        }
        ++it;
      }
    }

    void Close() {
      const std::string_view reason = role == Role::Host ? HOST_LEFT : GUEST_LEFT;
      for (auto &[id, link] : peers) {
        Farewell(*link, reason);
        link->socket.disconnect();
      }
      for (auto &link : pending) {
        link->socket.disconnect();
      }
      peers.clear();
      pending.clear();
      listener.close();
      events.clear();
      if (role != Role::Offline) {
        LOG_INFO("LAN transport stopped");
      }
      role = Role::Offline;
      port = 0;
      target.clear();
      status = OFFLINE;
    }

    // Un fallo al empezar: queda sin conexión y lo cuenta con un evento.
    bool Fail(std::string reason) {
      Close();
      status = reason;
      LOG_WARNING("LAN: {}", reason);
      Emit(EventKind::Failed, 0, std::move(reason));
      return false;
    }
  };

  LanTransport::LanTransport(Limits limits) : state_(std::make_unique<State>()) {
    // Un cupo a cero dejaría el transporte sin poder avanzar: el mínimo es uno.
    limits.events = std::max<std::size_t>(limits.events, 1);
    limits.messagesPerUpdate = std::max<std::size_t>(limits.messagesPerUpdate, 1);
    limits.bytesPerUpdate = std::max<std::size_t>(limits.bytesPerUpdate, 1);
    limits.messageBytes = std::max<std::size_t>(limits.messageBytes, 1);
    state_->limits = limits;
  }

  LanTransport::~LanTransport() { state_->Close(); }

  bool LanTransport::Host(std::uint16_t port, std::string_view bindAddress) {
    State &state = *state_;
    state.Close();
    const auto address = sf::IpAddress::fromString(bindAddress);
    if (!address || !address->isV4()) {
      return state.Fail("La dirección local «" + std::string(bindAddress) + "» no es una IPv4 válida");
    }
    state.listener.setBlocking(false);
    if (state.listener.listen(port, *address) != sf::Socket::Status::Done) {
      return state.Fail("No se pudo abrir el puerto " + std::to_string(port) + " (¿lo usa otro programa?)");
    }
    state.role = Role::Host;
    state.port = state.listener.getLocalPort();
    state.status = "Sala abierta en el puerto " + std::to_string(state.port);
    LOG_INFO("LAN hosting on {}:{}", address->toString(), state.port);
    return true;
  }

  bool LanTransport::Join(std::string_view address, std::uint16_t port) {
    State &state = *state_;
    state.Close();
    const std::string name(address);
    if (name.empty() || port == 0) {
      return state.Fail("Falta la dirección o el puerto de la sala");
    }
    state.role = Role::Guest;
    state.port = port;
    state.target = name;
    auto link = std::make_unique<Link>();
    std::optional<std::string> problem;
    if (const auto ip = sf::IpAddress::fromString(name)) {
      if (!ip->isV4()) {
        return state.Fail("Solo se admiten direcciones IPv4");
      }
      problem = state.StartConnect(*link, *ip);
    } else {
      link->phase = Link::Phase::Resolving;
      link->lookup = PendingLookups().Start(name); // el DNS puede tardar segundos: lo hace otro hilo
    }
    if (problem) {
      return state.Fail(*problem);
    }
    state.status = "Conectando con " + name + "…";
    LOG_INFO("LAN joining {}:{}", name, port);
    state.peers.emplace(HostPeer, std::move(link));
    return true;
  }

  void LanTransport::Stop() { state_->Close(); }

  void LanTransport::Disconnect(PeerId peer, std::string_view reason) { state_->Drop(peer, reason, true); }

  void LanTransport::Update() {
    State &state = *state_;
    if (state.role == Role::Host) {
      state.Accept();
      state.UpdatePending();
    }
    std::vector<std::pair<PeerId, std::string>> drops;
    for (auto &[id, link] : state.peers) {
      if (link->phase == Link::Phase::Resolving || link->phase == Link::Phase::Connecting) {
        if (auto problem = state.Progress(*link)) {
          drops.emplace_back(id, std::move(*problem));
          continue;
        }
        if (link->phase == Link::Phase::Resolving || link->phase == Link::Phase::Connecting) {
          continue;
        }
      } else if (link->phase == Link::Phase::Greeting) {
        if (auto problem = state.Progress(*link)) {
          drops.emplace_back(id, std::move(*problem));
          continue;
        }
      }
      if (auto problem = state.Receive(id, *link)) {
        drops.emplace_back(id, std::move(*problem));
        continue;
      }
      if (auto problem = state.Flush(*link)) {
        drops.emplace_back(id, std::move(*problem));
      }
    }
    for (const auto &[id, reason] : drops) {
      state.Drop(id, reason, false);
    }
  }

  bool LanTransport::Send(PeerId peer, std::string_view data) {
    State &state = *state_;
    const auto found = state.peers.find(peer);
    if (data.empty() || data.size() > state.limits.messageBytes || found == state.peers.end() ||
        found->second->phase != Link::Phase::Open) {
      return false;
    }
    std::string frame = Frame(PackMessage(data));
    if (found->second->queued + frame.size() > state.limits.queuedBytes) {
      state.Drop(peer, SLOW, false); // quien no vacía su cola a tiempo se queda fuera
      return false;
    }
    found->second->Enqueue(std::move(frame));
    return true;
  }

  bool LanTransport::Broadcast(std::string_view data) {
    State &state = *state_;
    if (data.empty() || data.size() > state.limits.messageBytes) {
      return false;
    }
    const std::string frame = Frame(PackMessage(data)); // se comprime una vez para todos
    std::vector<PeerId> slow;
    for (auto &[id, link] : state.peers) {
      if (link->phase != Link::Phase::Open) {
        continue;
      }
      if (link->queued + frame.size() > state.limits.queuedBytes) {
        slow.push_back(id);
        continue;
      }
      link->Enqueue(frame);
    }
    for (const PeerId id : slow) {
      state.Drop(id, SLOW, false);
    }
    return slow.empty();
  }

  std::vector<Event> LanTransport::Drain() { return std::exchange(state_->events, {}); }

  Role LanTransport::GetRole() const { return state_->role; }

  std::uint16_t LanTransport::GetPort() const { return state_->port; }

  std::vector<PeerId> LanTransport::Peers() const {
    std::vector<PeerId> ids;
    for (const auto &[id, link] : state_->peers) {
      if (link->phase == Link::Phase::Open) {
        ids.push_back(id);
      }
    }
    return ids;
  }

  std::size_t LanTransport::Queued(PeerId peer) const {
    const auto found = state_->peers.find(peer);
    return found == state_->peers.end() ? 0 : found->second->queued;
  }

  const std::string &LanTransport::Status() const { return state_->status; }

  const Limits &LanTransport::GetLimits() const { return state_->limits; }

  std::string LocalAddress() {
    // SFML "conecta" un socket UDP hacia fuera y lee su dirección local: no sale ningún paquete.
    const auto address = sf::IpAddress::getLocalAddress(sf::IpAddress::Type::IpV4);
    return address ? address->toString() : std::string();
  }
} // namespace Network
