#include "Network/RoomDirectory.h"

#include "RoomLink.h"

#include <chrono>
#include <optional>
#include <utility>

namespace Network {
  namespace {
    using Clock = std::chrono::steady_clock;
    using Detail::RoomLink;

    constexpr float REQUEST_SECONDS = 1.f; // una petición por segundo como mucho: el ritmo que admite el punto de encuentro
    constexpr float IDLE_SECONDS = 25.f; // sin pedir nada se cierra antes que el punto de encuentro (30 s)
    constexpr float CONNECT_SECONDS = 8.f;
    constexpr std::size_t FRAME_BYTES = 64 * 1024; // una página cabe de sobra
    constexpr std::size_t QUEUE_BYTES = 64 * 1024;
    constexpr std::size_t FRAMES_PER_UPDATE = 16;
    constexpr std::uint8_t KNOWN_REFUSALS = 17;

    float Since(Clock::time_point when) { return std::chrono::duration<float>(Clock::now() - when).count(); }
  } // namespace

  struct RoomDirectory::State {
    RoomServerAddress server;
    GameKey game;
    bool started = false;
    RoomLink link;
    std::optional<ListQuery> pending; // la petición que espera su turno
    bool waiting = false; // hay una petición sin respuesta
    Clock::time_point lastRequest = Clock::now() - std::chrono::hours(1), lastActivity = Clock::now(), pageTime = Clock::now();
    ListPage page;
    ListState state = ListState::Idle;
    std::string status = "Sin buscar";

    void Fail(std::string reason) {
      link.Close(reason);
      state = ListState::Failed;
      status = "No se pudo contactar con el punto de encuentro: " + reason;
      waiting = false;
      pending.reset();
    }

    void Describe() {
      if (page.total == 0) {
        status = page.otherVersions > 0 ? "No hay partidas por internet de esta versión; hay " + std::to_string(page.otherVersions) + " de otra: actualiza el juego"
                                        : "No hay partidas por internet ahora";
      } else {
        status = std::to_string(page.total) + (page.total == 1 ? " partida por internet" : " partidas por internet");
      }
    }
  };

  RoomDirectory::RoomDirectory() : state_(std::make_unique<State>()) {}

  RoomDirectory::~RoomDirectory() = default;

  bool RoomDirectory::Start(const RoomServerAddress &server, const GameKey &game) {
    State &state = *state_;
    Stop();
    if (server.host.empty() || server.port == 0 || !IsGameTag(game.tag)) {
      state.state = ListState::Failed;
      state.status = "No hay punto de encuentro configurado";
      return false;
    }
    state.server = server;
    state.game = game;
    state.started = true;
    return true;
  }

  void RoomDirectory::Request(const ListQuery &query) {
    State &state = *state_;
    if (!state.started) {
      return;
    }
    state.pending = query;
    state.lastActivity = Clock::now();
    state.state = ListState::Waiting;
    state.status = "Buscando partidas por internet…";
    const RoomLink::Stage stage = state.link.GetStage();
    if (stage == RoomLink::Stage::Idle || stage == RoomLink::Stage::Closed) {
      HelloMessage hello;
      hello.role = ClientRole::Browser;
      hello.game = state.game;
      state.waiting = false;
      if (!state.link.Start(state.server, hello, CONNECT_SECONDS, CONNECT_SECONDS, FRAME_BYTES, QUEUE_BYTES)) {
        state.Fail(state.link.Problem());
      }
    }
  }

  void RoomDirectory::Update() {
    State &state = *state_;
    if (!state.started) {
      return;
    }
    const RoomLink::Stage before = state.link.GetStage();
    if (before == RoomLink::Stage::Idle || before == RoomLink::Stage::Closed) {
      return;
    }
    std::vector<Detail::LinkFrame> frames;
    state.link.Update(frames, FRAMES_PER_UPDATE, FRAME_BYTES);
    for (const Detail::LinkFrame &frame : frames) {
      if (frame.type == RoomFrame::Rooms) {
        RoomsMessage rooms;
        if (!Decode(frame.body, rooms)) {
          state.Fail("la lista llegó dañada");
          return;
        }
        state.page = std::move(rooms.page);
        state.pageTime = Clock::now();
        state.waiting = false;
        state.state = state.pending ? ListState::Waiting : ListState::Ready;
        state.Describe();
      } else if (frame.type == RoomFrame::Refused) {
        RefusedMessage refused;
        const bool read = Decode(frame.body, refused);
        const auto code = static_cast<std::uint8_t>(refused.code);
        state.Fail(!read ? std::string("respuesta dañada")
                         : code >= 1 && code <= KNOWN_REFUSALS ? std::string(RefusalText(refused.code)) : ReasonText(refused.reason, RefusalText(refused.code)));
        return;
      } else {
        state.Fail("respuesta inesperada");
        return;
      }
    }
    if (state.link.GetStage() == RoomLink::Stage::Closed) {
      if (state.waiting || state.pending) {
        state.Fail(state.link.Problem());
      }
      return;
    }
    if (state.link.GetStage() != RoomLink::Stage::Open) {
      return;
    }
    if (state.pending && !state.waiting && Since(state.lastRequest) >= REQUEST_SECONDS) {
      ListMessage list;
      list.query = *state.pending;
      if (state.link.Send(Encode(list))) {
        state.pending.reset();
        state.waiting = true;
        state.lastRequest = state.lastActivity = Clock::now();
      }
    }
    if (!state.waiting && !state.pending && Since(state.lastActivity) >= IDLE_SECONDS) {
      state.link.Close(""); // sin peticiones: se cierra antes de que lo haga el punto de encuentro
    }
  }

  void RoomDirectory::Stop() {
    State &state = *state_;
    state.link.Close("");
    state.started = false;
    state.pending.reset();
    state.waiting = false;
    state.page = ListPage{};
    state.state = ListState::Idle;
    state.status = "Sin buscar";
  }

  ListState RoomDirectory::GetState() const { return state_->state; }

  const ListPage &RoomDirectory::Page() const { return state_->page; }

  float RoomDirectory::Age() const { return Since(state_->pageTime); }

  const std::string &RoomDirectory::Status() const { return state_->status; }
} // namespace Network
