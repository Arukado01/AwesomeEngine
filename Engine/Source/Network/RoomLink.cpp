#include "RoomLink.h"

#include <SFML/Network/Dns.hpp>
#include <SFML/Network/IpAddress.hpp>
#include <SFML/Network/SocketSelector.hpp>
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

namespace Network::Detail {
  namespace {
    using Clock = std::chrono::steady_clock;
    constexpr std::size_t CHUNK = 64 * 1024; // bytes que pide cada receive

    constexpr std::string_view NO_ADDRESS = "Falta la dirección del punto de encuentro";
    constexpr std::string_view LOST = "Se perdió la conexión con el punto de encuentro";
    constexpr std::string_view SILENT = "El punto de encuentro dejó de responder";
    constexpr std::string_view NOT_A_SERVER = "El equipo remoto no respondió como un punto de encuentro";
    constexpr std::string_view OUT_OF_LIMITS = "Llegó un mensaje dañado o fuera de los límites";
    constexpr std::string_view PARTIAL = "Un mensaje quedó a medias demasiado tiempo";

    float Seconds(Clock::duration elapsed) { return std::chrono::duration<float>(elapsed).count(); }

    // Resolución de un nombre en otro hilo: Start no espera al DNS. El hilo solo escribe en este estado compartido.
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

    // Una trama en la cola de salida, con su etiqueta para contar los bytes de cada participante.
    struct Outgoing {
      std::string bytes;
      std::uint32_t tag = 0;
    };
  } // namespace

  struct RoomLink::State {
    Stage stage = Stage::Idle;
    std::string problem;
    RoomServerAddress server;
    std::string hello; // la trama del saludo, que sale en cuanto conecta
    float connectSeconds = 8.f, partialSeconds = 8.f;
    std::size_t frameBytes = 64 * 1024, queueBytes = 1024 * 1024;
    ServerTerms terms;
    sf::TcpSocket socket;
    std::unique_ptr<sf::SocketSelector> selector; // avisa cuando termina la conexión; declarado después del socket, se destruye antes
    std::shared_ptr<Lookup> lookup;
    Clock::time_point since = Clock::now(); // inicio de la conexión: el plazo de conectar y saludar cuenta desde aquí
    Clock::time_point lastReceived = Clock::now(), lastSent = Clock::now();
    std::optional<Clock::time_point> partialSince; // desde cuándo hay una trama a medias sin que se complete ninguna
    std::string incoming;
    std::deque<Outgoing> outgoing;
    std::size_t offset = 0; // de la primera trama ya salieron offset bytes
    std::size_t queued = 0;
    std::map<std::uint32_t, std::size_t> queuedByTag;
    std::uint32_t nonce = 0;
    std::vector<char> chunk = std::vector<char>(CHUNK);

    void Enqueue(std::string bytes, std::uint32_t tag) {
      queued += bytes.size();
      queuedByTag[tag] += bytes.size();
      outgoing.push_back({std::move(bytes), tag});
    }

    void Shut(std::string_view reason) {
      if (stage == Stage::Closed) {
        return;
      }
      stage = Stage::Closed;
      problem = std::string(reason);
      socket.disconnect();
      selector.reset();
      lookup.reset();
      outgoing.clear();
      offset = queued = 0;
      queuedByTag.clear();
      incoming.clear();
    }

    // Empieza la conexión TCP sin esperar; la termina Progress.
    void StartConnect(sf::IpAddress address) {
      socket.setBlocking(false);
      const auto result = socket.connect(address, server.port);
      if (result == sf::Socket::Status::Done) {
        Greet();
        return;
      }
      if (result != sf::Socket::Status::NotReady) {
        Shut("No se pudo conectar con el punto de encuentro (" + server.host + ")");
        return;
      }
      stage = Stage::Connecting;
      selector = std::make_unique<sf::SocketSelector>();
      if (!selector->add(socket, sf::SocketSelector::Send)) {
        Shut("No se pudo conectar con el punto de encuentro (" + server.host + ")");
      }
    }

    void Greet() {
      selector.reset();
      stage = Stage::Greeting;
      Enqueue(hello, 0);
    }

    // Nombre, conexión y saludo, todo dentro del plazo de conectar.
    void Progress() {
      const bool late = Seconds(Clock::now() - since) >= connectSeconds;
      if (stage == Stage::Resolving) {
        std::optional<sf::IpAddress> address;
        bool done = false;
        {
          const std::lock_guard guard(lookup->mutex);
          done = lookup->done;
          address = lookup->address;
        }
        if (!done) {
          if (late) {
            Shut("Se agotó el plazo para encontrar «" + server.host + "»");
          }
          return;
        }
        lookup.reset();
        if (!address) {
          Shut("No se encontró el punto de encuentro «" + server.host + "»");
          return;
        }
        StartConnect(*address);
        if (stage != Stage::Connecting) {
          return;
        }
      }
      if (stage == Stage::Connecting) {
        const bool ready = selector->wait(sf::microseconds(1)) && selector->isReady(socket, sf::SocketSelector::Send);
        if (ready && socket.getRemoteAddress()) {
          Greet();
        } else if (ready) {
          Shut("No se pudo conectar con el punto de encuentro (" + server.host + "): nadie espera en ese puerto");
        } else if (late) {
          Shut("Se agotó el plazo para conectar con el punto de encuentro (" + server.host + ")");
        }
        return;
      }
      if (stage == Stage::Greeting && late) {
        Shut(NOT_A_SERVER);
      }
    }

    // Separa las tramas completas; la bienvenida, Ping y Pong se quedan aquí.
    void Parse(std::vector<LinkFrame> &frames, std::size_t maxFrames) {
      std::size_t used = 0;
      bool completed = false;
      while (stage != Stage::Closed && frames.size() < maxFrames) {
        const FramePiece piece = CutFrame(std::string_view(incoming).substr(used), frameBytes);
        if (piece.cut == FrameCut::Incomplete) {
          break;
        }
        if (piece.cut != FrameCut::Complete) {
          Shut(stage == Stage::Greeting ? NOT_A_SERVER : OUT_OF_LIMITS); // antes de la bienvenida, lo más probable es otro servicio en ese puerto
          return;
        }
        used += piece.size;
        completed = true;
        if (stage == Stage::Greeting) {
          WelcomeMessage welcome;
          if (piece.type == RoomFrame::Welcome && Decode(piece.body, welcome)) {
            terms = welcome.terms;
            stage = Stage::Open;
            continue;
          }
          if (piece.type != RoomFrame::Refused) {
            Shut(NOT_A_SERVER);
            return;
          }
        } else if (piece.type == RoomFrame::Ping) {
          PingMessage ping;
          if (Decode(piece.body, ping)) {
            PongMessage pong;
            pong.nonce = ping.nonce;
            Enqueue(Encode(pong), 0);
          }
          continue;
        } else if (piece.type == RoomFrame::Pong) {
          continue;
        }
        frames.push_back({piece.type, std::string(piece.body)});
      }
      if (stage == Stage::Closed) {
        return;
      }
      incoming.erase(0, used);
      if (incoming.empty()) {
        partialSince.reset();
      } else if (completed || !partialSince) {
        partialSince = Clock::now(); // el plazo de una trama a medias cuenta desde la última completa
      }
    }

    void Receive(std::vector<LinkFrame> &frames, std::size_t maxFrames, std::size_t maxBytes) {
      std::size_t bytes = 0;
      Parse(frames, maxFrames);
      while (stage != Stage::Closed && frames.size() < maxFrames && bytes < maxBytes) {
        std::size_t received = 0;
        const auto result = socket.receive(chunk.data(), std::min(chunk.size(), maxBytes - bytes), received);
        if (result == sf::Socket::Status::NotReady || result == sf::Socket::Status::Partial) {
          break;
        }
        if (result != sf::Socket::Status::Done || received == 0) {
          Shut(LOST);
          return;
        }
        bytes += received;
        lastReceived = Clock::now();
        incoming.append(chunk.data(), received);
        Parse(frames, maxFrames);
      }
      if (stage != Stage::Closed && partialSince && Seconds(Clock::now() - *partialSince) >= partialSeconds) {
        Shut(PARTIAL);
      }
    }

    void Write(std::size_t maxBytes) {
      std::size_t budget = maxBytes;
      while (stage != Stage::Closed && !outgoing.empty() && budget > 0) {
        Outgoing &front = outgoing.front();
        const std::size_t amount = std::min(front.bytes.size() - offset, budget);
        std::size_t sent = 0;
        const auto result = socket.send(front.bytes.data() + offset, amount, sent);
        offset += sent;
        queued -= sent;
        queuedByTag[front.tag] -= sent;
        budget -= sent;
        if (sent > 0) {
          lastSent = Clock::now();
        }
        if (offset == front.bytes.size()) {
          outgoing.pop_front();
          offset = 0;
        }
        if (result == sf::Socket::Status::NotReady || result == sf::Socket::Status::Partial) {
          return;
        }
        if (result != sf::Socket::Status::Done) {
          Shut(LOST);
          return;
        }
      }
    }
  };

  RoomLink::RoomLink() : state_(std::make_unique<State>()) {}

  RoomLink::~RoomLink() { state_->Shut(""); }

  bool RoomLink::Start(const RoomServerAddress &server, const HelloMessage &hello, float connectSeconds, float partialSeconds, std::size_t frameBytes,
                       std::size_t queueBytes) {
    State &state = *state_;
    state.Shut("");
    state.stage = Stage::Idle;
    state.problem.clear();
    state.server = server;
    state.hello = Encode(hello);
    state.connectSeconds = connectSeconds;
    state.partialSeconds = partialSeconds;
    state.frameBytes = frameBytes;
    state.queueBytes = queueBytes;
    state.terms = ServerTerms{};
    state.since = state.lastReceived = state.lastSent = Clock::now();
    state.partialSince.reset();
    if (server.host.empty() || server.port == 0) {
      state.stage = Stage::Closed;
      state.problem = std::string(NO_ADDRESS);
      return false;
    }
    if (const auto ip = sf::IpAddress::fromString(server.host)) {
      if (!ip->isV4()) {
        state.stage = Stage::Closed;
        state.problem = "Solo se admiten direcciones IPv4";
        return false;
      }
      state.StartConnect(*ip);
    } else {
      state.stage = Stage::Resolving;
      state.lookup = PendingLookups().Start(server.host); // el DNS puede tardar segundos: lo hace otro hilo
    }
    return state.stage != Stage::Closed;
  }

  void RoomLink::Update(std::vector<LinkFrame> &frames, std::size_t maxFrames, std::size_t maxBytes) {
    State &state = *state_;
    if (state.stage == Stage::Idle || state.stage == Stage::Closed) {
      return;
    }
    if (state.stage == Stage::Resolving || state.stage == Stage::Connecting || state.stage == Stage::Greeting) {
      state.Progress();
      if (state.stage == Stage::Resolving || state.stage == Stage::Connecting || state.stage == Stage::Closed) {
        return;
      }
    }
    state.Receive(frames, maxFrames, maxBytes);
    if (state.stage == Stage::Open) {
      const auto now = Clock::now();
      if (Seconds(now - state.lastReceived) >= state.terms.deadSeconds) {
        state.Shut(SILENT);
        return;
      }
      if (Seconds(now - state.lastSent) >= state.terms.heartbeatSeconds && state.outgoing.empty()) {
        PingMessage ping;
        ping.nonce = ++state.nonce;
        state.Enqueue(Encode(ping), 0); // sigo aquí: sin él, el punto de encuentro daría la conexión por perdida
      }
    }
    state.Write(maxBytes);
  }

  bool RoomLink::Send(std::string frame, std::uint32_t tag) {
    State &state = *state_;
    if (state.stage != Stage::Open || state.queued + frame.size() > state.queueBytes) {
      return false;
    }
    state.Enqueue(std::move(frame), tag);
    return true;
  }

  std::size_t RoomLink::Discard(std::uint32_t tag) {
    State &state = *state_;
    std::size_t removed = 0;
    for (auto it = state.outgoing.begin(); it != state.outgoing.end();) {
      const bool started = it == state.outgoing.begin() && state.offset > 0; // la que está a medias sale entera: cortarla rompería la conexión
      if (it->tag != tag || started) {
        ++it;
        continue;
      }
      removed += it->bytes.size();
      it = state.outgoing.erase(it);
    }
    state.queued -= removed;
    if (removed > 0) {
      state.queuedByTag[tag] -= removed;
    }
    return removed;
  }

  void RoomLink::Flush(float waitSeconds) {
    State &state = *state_;
    const auto deadline = Clock::now() + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(waitSeconds));
    while (state.stage == Stage::Open && !state.outgoing.empty()) {
      state.Write(state.queued);
      if (state.outgoing.empty() || Clock::now() >= deadline) {
        return;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  }

  void RoomLink::Close(std::string_view problem) { state_->Shut(problem); }

  RoomLink::Stage RoomLink::GetStage() const { return state_->stage; }

  const std::string &RoomLink::Problem() const { return state_->problem; }

  const ServerTerms &RoomLink::Terms() const { return state_->terms; }

  std::size_t RoomLink::Queued() const { return state_->queued; }

  std::size_t RoomLink::QueuedFor(std::uint32_t tag) const {
    const auto found = state_->queuedByTag.find(tag);
    return found == state_->queuedByTag.end() ? 0 : found->second;
  }
} // namespace Network::Detail
