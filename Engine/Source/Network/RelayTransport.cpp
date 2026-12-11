#include "Network/RelayTransport.h"

#include "Network/Compression.h"
#include "RoomLink.h"
#include "Utils/Log.h"

#include <algorithm>
#include <chrono>
#include <set>
#include <utility>

namespace Network {
  namespace {
    using Clock = std::chrono::steady_clock;
    using Detail::RoomLink;

    constexpr float LISTING_SECONDS = 0.5f; // UpdateListing envía como mucho dos veces por segundo
    constexpr float FAREWELL_SECONDS = 0.05f; // lo que Stop espera a que salga el último aviso
    constexpr std::size_t FRAME_MARGIN = 32; // la trama de relevo más grande que una de LanTransport: tipo, participante y empaquetado
    constexpr std::size_t MAX_PEER = 16; // los participantes van del 2 al 16
    constexpr std::size_t CONTROL_RESERVE = 64 * 1024; // sitio de la cola que solo usan los avisos (echar, cerrar, la lista): los datos nunca los dejan fuera

    constexpr std::string_view OFFLINE = "Sin conexión";
    constexpr std::string_view HOST_LEFT = "El anfitrión cerró la sala";
    constexpr std::string_view GUEST_LEFT = "El jugador salió de la sala";
    constexpr std::string_view LOST = "Se perdió la conexión";
    constexpr std::string_view OUT_OF_LIMITS = "Llegó un mensaje dañado o fuera de los límites";
    constexpr std::string_view FLOODED = "Llegaron demasiados mensajes sin procesar";
    constexpr std::string_view SLOW = "La conexión no recibe los mensajes a tiempo";
    constexpr std::string_view SERVER_LOST = "Se perdió la conexión con el punto de encuentro";
    constexpr std::uint8_t KNOWN_REFUSALS = 17; // RoomRefusal llega hasta Slow

    // El motivo de un rechazo: el texto propio de cada código conocido; de uno desconocido, el que trae el servidor si se puede enseñar.
    std::string RefusalReason(std::string_view body) {
      RefusedMessage refused;
      if (!Decode(body, refused)) {
        return std::string(OUT_OF_LIMITS);
      }
      const auto code = static_cast<std::uint8_t>(refused.code);
      return code >= 1 && code <= KNOWN_REFUSALS ? std::string(RefusalText(refused.code)) : ReasonText(refused.reason, RefusalText(refused.code));
    }
  } // namespace

  struct RelayTransport::State {
    Limits limits;
    Role role = Role::Offline;
    RelayState relay = RelayState::Offline;
    RoomLink link;
    RoomServerAddress server;
    GameKey game;
    RoomId room{};
    RoomSecret secret{};
    RoomListing listing;
    bool requested = false; // el dueño ya pidió publicar o el invitado entrar
    bool listingDirty = false; // hay un cambio de la lista por enviar
    Clock::time_point lastListing{};
    std::set<PeerId> peers; // dueño: sus invitados; invitado: el anfitrión, al estar dentro
    std::vector<Event> events;
    std::string status{OFFLINE};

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

    // Termina: el que intentaba entrar o publicar falla; el que estaba dentro pierde a todos.
    void End(std::string_view reason) {
      const bool established = relay == RelayState::Open;
      link.Close(reason);
      status = std::string(reason);
      if (role == Role::Host) {
        for (const PeerId peer : peers) {
          Emit(EventKind::Disconnected, peer, std::string(reason));
        }
        Emit(EventKind::Failed, 0, std::string(reason));
      } else if (role == Role::Guest) {
        Emit(established ? EventKind::Disconnected : EventKind::Failed, HostPeer, std::string(reason));
      }
      LOG_INFO("Relay closed: {}", reason);
      peers.clear();
      role = Role::Offline;
      relay = RelayState::Closed;
    }

    void Reset() {
      link.Close("");
      role = Role::Offline;
      relay = RelayState::Offline;
      room = RoomId{};
      secret = RoomSecret{};
      listing = RoomListing{};
      requested = listingDirty = false;
      peers.clear();
      events.clear();
      status = std::string(OFFLINE);
    }

    bool StartLink(const RoomServerAddress &address, const GameKey &key, ClientRole as) {
      server = address;
      game = key;
      HelloMessage hello;
      hello.role = as;
      hello.game = key;
      return link.Start(address, hello, limits.connectSeconds, limits.partialSeconds, limits.messageBytes + FRAME_MARGIN, limits.queuedBytes + CONTROL_RESERVE);
    }

    // Echa a un invitado: se le dice al punto de encuentro, se tira lo que aún esperaba para él y aquí llega Disconnected, como en LanTransport.
    void Kick(PeerId peer, std::string_view reason) {
      if (!peers.erase(peer)) {
        return;
      }
      (void)link.Discard(peer);
      KickMessage kick;
      kick.secret = secret;
      kick.peer = static_cast<std::uint8_t>(peer);
      kick.reason = std::string(reason);
      const bool told = link.Send(Encode(kick));
      Emit(EventKind::Disconnected, peer, std::string(reason));
      LOG_INFO("Relay guest {} removed: {}", peer, reason);
      if (!told && link.GetStage() == RoomLink::Stage::Open) {
        End(SLOW); // ni el aviso cabe: el punto de encuentro seguiría enviándole lo de la sala
      }
    }

    // El invitado con más bytes esperando en la conexión compartida; before si ninguno lo supera.
    PeerId Slowest(PeerId before) const {
      PeerId slowest = before;
      for (const PeerId other : peers) {
        if (link.QueuedFor(other) > link.QueuedFor(slowest)) {
          slowest = other;
        }
      }
      return slowest;
    }

    void SendListing() {
      UpdateMessage update;
      update.secret = secret;
      update.listing = listing;
      if (link.Send(Encode(update))) {
        listingDirty = false;
        lastListing = Clock::now();
      }
    }

    void OnOwnerFrame(const Detail::LinkFrame &frame) {
      switch (frame.type) {
        case RoomFrame::Published: {
          PublishedMessage published;
          if (relay != RelayState::Entering || !Decode(frame.body, published)) {
            End(OUT_OF_LIMITS);
            return;
          }
          room = published.room;
          secret = published.secret;
          relay = RelayState::Open;
          status = "Sala abierta en el punto de encuentro";
          lastListing = Clock::now();
          LOG_INFO("Relay room {} published", RoomIdText(room));
          return;
        }
        case RoomFrame::PeerJoined: {
          PeerJoinedMessage joined;
          if (!Decode(frame.body, joined) || joined.peer < FirstGuest || joined.peer > MAX_PEER || peers.contains(joined.peer)) {
            End(OUT_OF_LIMITS);
            return;
          }
          if (peers.size() >= limits.guests) {
            KickMessage kick; // el punto de encuentro ya no debería dejarlo entrar: fuera sin anunciarlo a la sesión
            kick.secret = secret;
            kick.peer = joined.peer;
            kick.reason = "La sala está llena";
            (void)link.Send(Encode(kick));
            return;
          }
          peers.insert(joined.peer);
          status = "Sala abierta en el punto de encuentro · " + std::to_string(peers.size()) + " invitado(s)";
          Emit(EventKind::Connected, joined.peer, "");
          return;
        }
        case RoomFrame::PeerLeft: {
          PeerLeftMessage left;
          if (!Decode(frame.body, left)) {
            End(OUT_OF_LIMITS);
            return;
          }
          if (peers.erase(left.peer)) {
            Emit(EventKind::Disconnected, left.peer, ReasonText(left.reason, LOST));
          }
          return;
        }
        case RoomFrame::Data: {
          const auto data = DecodeData(frame.body);
          if (!data) {
            End(OUT_OF_LIMITS);
            return;
          }
          const PeerId peer = data->first;
          if (!peers.contains(peer)) {
            return; // de alguien que ya se fue
          }
          std::optional<std::string> message = UnpackMessage(data->second, limits.messageBytes);
          if (!message || message->empty()) {
            Kick(peer, OUT_OF_LIMITS);
            return;
          }
          if (!Emit(EventKind::Message, peer, std::move(*message))) {
            Kick(peer, FLOODED);
          }
          return;
        }
        case RoomFrame::Refused:
          End(RefusalReason(frame.body));
          return;
        default:
          End(OUT_OF_LIMITS);
          return;
      }
    }

    void OnGuestFrame(const Detail::LinkFrame &frame) {
      switch (frame.type) {
        case RoomFrame::Joined: {
          JoinedMessage joined;
          if (relay != RelayState::Entering || !Decode(frame.body, joined)) {
            End(OUT_OF_LIMITS);
            return;
          }
          relay = RelayState::Open;
          peers = {HostPeer};
          status = "Dentro de la sala del punto de encuentro";
          LOG_INFO("Relay joined room {} as guest {}", RoomIdText(room), static_cast<int>(joined.peer));
          Emit(EventKind::Connected, HostPeer, "");
          return;
        }
        case RoomFrame::Data: {
          const auto data = DecodeData(frame.body);
          std::optional<std::string> message = data && data->first == OwnerPeer ? UnpackMessage(data->second, limits.messageBytes) : std::nullopt;
          if (!message || message->empty()) {
            Leave(OUT_OF_LIMITS);
            return;
          }
          if (!Emit(EventKind::Message, HostPeer, std::move(*message))) {
            Leave(FLOODED);
          }
          return;
        }
        case RoomFrame::RoomClosed: {
          RoomClosedMessage closed;
          End(Decode(frame.body, closed) ? ReasonText(closed.reason, HOST_LEFT) : std::string(HOST_LEFT));
          return;
        }
        case RoomFrame::Refused:
          End(RefusalReason(frame.body));
          return;
        default:
          End(OUT_OF_LIMITS);
          return;
      }
    }

    // El invitado se va con un motivo: el dueño lo sabe por el punto de encuentro y aquí llega Disconnected.
    void Leave(std::string_view reason) {
      LeaveMessage leave;
      leave.reason = std::string(reason);
      (void)link.Send(Encode(leave));
      link.Flush(FAREWELL_SECONDS);
      End(reason);
    }
  };

  RelayTransport::RelayTransport(Limits limits) : state_(std::make_unique<State>()) {
    // Un cupo a cero dejaría el transporte sin poder avanzar: el mínimo es uno, como en LanTransport.
    limits.events = std::max<std::size_t>(limits.events, 1);
    limits.messagesPerUpdate = std::max<std::size_t>(limits.messagesPerUpdate, 1);
    limits.bytesPerUpdate = std::max<std::size_t>(limits.bytesPerUpdate, 1);
    limits.messageBytes = std::max<std::size_t>(limits.messageBytes, 1);
    limits.guests = std::clamp<std::size_t>(limits.guests, 1, MAX_PEER - 1);
    state_->limits = limits;
  }

  RelayTransport::~RelayTransport() { Stop(); }

  bool RelayTransport::Host(const RoomServerAddress &server, const GameKey &game, const RoomListing &listing) {
    State &state = *state_;
    state.Reset();
    RoomListing wanted = listing;
    wanted.capacity = static_cast<std::uint8_t>(1 + state.limits.guests);
    if (!IsGameTag(game.tag) || !IsValidListing(wanted, static_cast<std::uint8_t>(state.limits.guests))) {
      state.status = "Los datos de la sala no son válidos";
      state.Emit(EventKind::Failed, 0, state.status);
      return false;
    }
    state.role = Role::Host;
    state.listing = wanted;
    if (!state.StartLink(server, game, ClientRole::Owner)) {
      const std::string problem = state.link.Problem();
      state.End(problem);
      return false;
    }
    state.relay = RelayState::Connecting;
    state.status = "Conectando con el punto de encuentro…";
    LOG_INFO("Relay hosting through {}:{}", server.host, server.port);
    return true;
  }

  bool RelayTransport::Join(const RoomServerAddress &server, const GameKey &game, const RoomId &room) {
    State &state = *state_;
    state.Reset();
    if (!IsGameTag(game.tag)) {
      state.status = "Los datos de la sala no son válidos";
      state.Emit(EventKind::Failed, HostPeer, state.status);
      return false;
    }
    state.role = Role::Guest;
    state.room = room;
    if (!state.StartLink(server, game, ClientRole::Guest)) {
      const std::string problem = state.link.Problem();
      state.End(problem);
      return false;
    }
    state.relay = RelayState::Connecting;
    state.status = "Conectando con el punto de encuentro…";
    LOG_INFO("Relay joining room {} through {}:{}", RoomIdText(room), server.host, server.port);
    return true;
  }

  bool RelayTransport::UpdateListing(const RoomListing &listing) {
    State &state = *state_;
    RoomListing wanted = listing;
    wanted.capacity = state.listing.capacity; // las plazas no cambian tras publicar
    if (state.role != Role::Host || !IsValidListing(wanted, static_cast<std::uint8_t>(state.limits.guests))) {
      return false;
    }
    if (wanted.name == state.listing.name && wanted.level == state.listing.level && wanted.mode == state.listing.mode && wanted.phase == state.listing.phase &&
        wanted.listed == state.listing.listed) {
      return true;
    }
    state.listing = wanted;
    state.listingDirty = true; // sale en el siguiente Update que le toque
    return true;
  }

  bool RelayTransport::Unpublish() {
    RoomListing listing = state_->listing;
    listing.listed = false;
    return UpdateListing(listing);
  }

  RelayState RelayTransport::GetState() const { return state_->relay; }

  const RoomId &RelayTransport::GetRoom() const { return state_->room; }

  const RoomListing &RelayTransport::GetListing() const { return state_->listing; }

  void RelayTransport::Stop() {
    State &state = *state_;
    if (state.relay == RelayState::Open) {
      if (state.role == Role::Host) {
        CloseMessage close;
        close.secret = state.secret;
        close.reason = std::string(HOST_LEFT);
        (void)state.link.Send(Encode(close));
      } else if (state.role == Role::Guest) {
        LeaveMessage leave;
        leave.reason = std::string(GUEST_LEFT);
        (void)state.link.Send(Encode(leave));
      }
      state.link.Flush(FAREWELL_SECONDS); // el último aviso, como el CLOSING de LanTransport: mejor esfuerzo
    }
    if (state.role != Role::Offline) {
      LOG_INFO("Relay transport stopped");
    }
    state.Reset();
  }

  void RelayTransport::Disconnect(PeerId peer, std::string_view reason) {
    State &state = *state_;
    if (state.role == Role::Host) {
      state.Kick(peer, reason);
    } else if (state.role == Role::Guest && peer == HostPeer && state.relay != RelayState::Closed) {
      state.Leave(reason);
    }
  }

  void RelayTransport::Update() {
    State &state = *state_;
    if (state.role == Role::Offline) {
      return;
    }
    std::vector<Detail::LinkFrame> frames;
    const std::size_t budget = state.limits.messagesPerUpdate * (state.role == Role::Host ? state.limits.guests + 1 : 1);
    state.link.Update(frames, budget, state.limits.bytesPerUpdate);
    if (state.link.GetStage() == RoomLink::Stage::Open && !state.requested) {
      state.requested = true;
      state.relay = RelayState::Entering;
      if (state.role == Role::Host) {
        PublishMessage publish;
        publish.listing = state.listing;
        if (static_cast<std::size_t>(state.link.Terms().maxGuests) < state.limits.guests) {
          publish.listing.capacity = static_cast<std::uint8_t>(1 + state.link.Terms().maxGuests); // el punto de encuentro admite menos: se publica lo que cabe
          state.listing.capacity = publish.listing.capacity;
        }
        (void)state.link.Send(Encode(publish));
      } else {
        JoinMessage join;
        join.room = state.room;
        (void)state.link.Send(Encode(join));
      }
    }
    for (const Detail::LinkFrame &frame : frames) {
      if (state.role == Role::Offline) {
        break; // terminó con una trama anterior
      }
      if (state.role == Role::Host) {
        state.OnOwnerFrame(frame);
      } else {
        state.OnGuestFrame(frame);
      }
    }
    if (state.role != Role::Offline && state.link.GetStage() == RoomLink::Stage::Closed) {
      state.End(state.link.Problem().empty() ? std::string(SERVER_LOST) : state.link.Problem()); // el motivo de la conexión: perdida, callada, dañada…
      return;
    }
    if (state.role == Role::Host && state.relay == RelayState::Open && state.listingDirty &&
        std::chrono::duration<float>(Clock::now() - state.lastListing).count() >= LISTING_SECONDS) {
      state.SendListing();
    }
  }

  bool RelayTransport::Send(PeerId peer, std::string_view data) {
    State &state = *state_;
    if (data.empty() || data.size() > state.limits.messageBytes || state.relay != RelayState::Open || !state.peers.contains(peer)) {
      return false;
    }
    std::string frame = EncodeData(state.role == Role::Host ? static_cast<std::uint8_t>(peer) : OwnerPeer, PackMessage(data));
    if (state.role == Role::Guest && state.link.Queued() + frame.size() > state.limits.queuedBytes) {
      state.End(SLOW); // quien no vacía su cola a tiempo se queda fuera, como en LanTransport
      return false;
    }
    // Una sola conexión para todos: sale el invitado con más bytes esperando en ella hasta que quepa; si es peer, el mensaje no sale. Nunca se pierde en silencio.
    while (state.link.Queued() + frame.size() > state.limits.queuedBytes) {
      const PeerId slowest = state.Slowest(peer);
      state.Kick(slowest, SLOW);
      if (slowest == peer || state.role != Role::Host) {
        return false;
      }
    }
    return state.link.Send(std::move(frame), peer);
  }

  bool RelayTransport::Broadcast(std::string_view data) {
    State &state = *state_;
    if (data.empty() || data.size() > state.limits.messageBytes) {
      return false;
    }
    if (state.relay != RelayState::Open || state.peers.empty()) {
      return true; // nadie a quien enviar, como en LanTransport
    }
    if (state.role == Role::Guest) {
      return Send(HostPeer, data);
    }
    std::string frame = EncodeData(AllGuests, PackMessage(data)); // se comprime una vez y el punto de encuentro la reparte
    bool dropped = false;
    while (!state.peers.empty() && state.link.Queued() + frame.size() > state.limits.queuedBytes) {
      state.Kick(state.Slowest(*state.peers.begin()), SLOW); // como LanTransport: fuera los que no dan abasto, y los demás lo reciben
      dropped = true;
      if (state.role != Role::Host) {
        return false;
      }
    }
    if (!state.peers.empty() && !state.link.Send(std::move(frame), 0)) {
      return false;
    }
    return !dropped;
  }

  std::vector<Event> RelayTransport::Drain() { return std::exchange(state_->events, {}); }

  Role RelayTransport::GetRole() const { return state_->role; }

  std::vector<PeerId> RelayTransport::Peers() const {
    if (state_->relay != RelayState::Open) {
      return {};
    }
    return std::vector<PeerId>(state_->peers.begin(), state_->peers.end());
  }

  std::size_t RelayTransport::Queued(PeerId peer) const {
    const State &state = *state_;
    if (state.role == Role::Guest) {
      return peer == HostPeer ? state.link.Queued() : 0;
    }
    // Lo suyo más lo que es para todos (difusiones y avisos): lo que contaría su cola en LanTransport.
    return state.peers.contains(peer) ? state.link.QueuedFor(peer) + state.link.QueuedFor(0) : 0;
  }

  const std::string &RelayTransport::Status() const { return state_->status; }

  const Limits &RelayTransport::GetLimits() const { return state_->limits; }
} // namespace Network
