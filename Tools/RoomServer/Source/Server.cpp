#include "RoomServer/Server.h"

#include "RoomServer/Sockets.h"
#include "RoomServer/System.h"
#include "Utils/Sha256.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <unordered_map>
#include <utility>

namespace AeRooms {
  namespace {
    using Network::RoomFrame;
    using Network::RoomRefusal;
    using Frame = std::shared_ptr<const std::string>; // una trama que puede ir a varias colas sin copiarse

    constexpr std::size_t READ_CHUNK = 64 * 1024; // bytes por lectura
    constexpr int READS_PER_UPDATE = 8; // lecturas por conexión y vuelta: nadie acapara el servidor
    constexpr int ACCEPTS_PER_UPDATE = 64;
    constexpr int LISTEN_BACKLOG = 128;
    constexpr int GUEST_SEND_BUFFER = 256 * 1024; // búfer de envío del núcleo hacia un invitado: ~1,7 s de instantáneas medidas
    constexpr std::size_t MAX_GUEST_SLOTS = 15; // los participantes van del 2 al 16 en un byte
    constexpr std::size_t ADDRESS_LIMIT = 4096; // IPv4 recordadas a la vez
    constexpr double ADDRESS_FORGET_SECONDS = 600.0; // una IPv4 sin conexiones ni salas se olvida tras este rato
    constexpr double CLEANUP_SECONDS = 10.0;
    constexpr double USAGE_SAVE_SECONDS = 300.0; // cada cuánto se guarda lo enviado en el mes
    constexpr std::size_t WINDOW_SECONDS = 5; // ventana de la media de entrada y salida
    constexpr std::size_t COMPACT_BYTES = 64 * 1024; // a partir de aquí se descarta lo ya leído del búfer de entrada
    constexpr int SHUTDOWN_PASS_MILLISECONDS = 10;

    // Motivos que ven los jugadores, los mismos que da LanTransport cuando el caso es el mismo.
    constexpr std::string_view OWNER_CLOSED = "El anfitrión cerró la sala";
    constexpr std::string_view OWNER_LOST = "Se perdió la conexión con el anfitrión";
    constexpr std::string_view OWNER_SILENT = "El anfitrión dejó de responder";
    constexpr std::string_view GUEST_LEFT = "El jugador salió de la sala";
    constexpr std::string_view GUEST_CLOSED = "El otro equipo cerró la conexión";
    constexpr std::string_view GUEST_LOST = "Se perdió la conexión";
    constexpr std::string_view OUT_OF_LIMITS = "Llegó un mensaje dañado o fuera de los límites";
    constexpr std::string_view SLOW = "La conexión no recibe los mensajes a tiempo";
    constexpr std::string_view KICKED = "El anfitrión te sacó de la sala";

    // Cubo de fichas: rate fichas por segundo y como mucho burst guardadas.
    struct Bucket {
      double rate = 1.0, burst = 1.0, tokens = 1.0, last = 0.0;

      void Setup(double perSecond, double capacity, double now) {
        rate = perSecond;
        burst = capacity;
        tokens = capacity;
        last = now;
      }

      double Available(double now) {
        if (now > last) {
          tokens = std::min(burst, tokens + (now - last) * rate);
          last = now;
        }
        return tokens;
      }

      bool Take(double amount, double now) {
        if (Available(now) < amount) {
          return false;
        }
        tokens -= amount;
        return true;
      }

      void Spend(double amount) { tokens -= amount; }

      double SecondsUntil(double amount) const { return tokens >= amount || rate <= 0.0 ? 0.0 : (amount - tokens) / rate; }
    };

    enum class Phase {
      Pending, // aceptada, sin saludo
      Browser, // lista
      OwnerWaiting, // dueño que aún no publicó
      Owner, // dueño con sala
      GuestWaiting, // invitado que aún no pidió sala
      Guest, // invitado dentro de una sala
      Closing // dio su último aviso: se vacía su cola y se espera a que el otro cierre
    };

    // Por qué termina una conexión: decide qué se avisa a los demás y si se espera o se corta en seco.
    enum class Cause { Refused, Closed, Lost, Silent, Slow, Left, Kicked, Shutdown };

    struct Connection {
      std::uint64_t serial = 0;
      Net::Handle socket = Net::Invalid;
      std::uint32_t address = 0; // IPv4 del otro lado, en orden de host
      Phase phase = Phase::Pending;
      Phase before = Phase::Pending; // el papel que tenía al pasar a Closing: fija el tope de su cola
      Network::GameKey game;
      std::string in; // bytes recibidos; los primeros inOffset ya se atendieron
      std::size_t inOffset = 0;
      std::deque<Frame> out; // tramas por enviar; de la primera ya salieron outOffset bytes
      std::size_t outOffset = 0;
      std::size_t queued = 0; // bytes de out que aún no salieron
      double since = 0.0; // aceptada, o saludada: los plazos de saludo y de petición cuentan desde aquí
      double lastReceived = 0.0, lastSent = 0.0, lastRequest = 0.0;
      double partialSince = -1.0; // desde cuándo hay una trama a medias sin que se complete ninguna; negativo, ninguna
      double closingSince = 0.0;
      Bucket lists; // peticiones de lista de esta conexión
      Bucket data; // bytes de un invitado hacia su dueño
      Network::RoomId room{};
      bool hasRoom = false; // dueño con sala o invitado dentro de una
      std::uint8_t peer = 0; // número del invitado en su sala
      std::uint32_t nonce = 0; // número del último Ping
      bool pendingCounted = false; // cuenta aún como conexión sin saludo
      bool shutdownSent = false; // ya no se enviará nada más
      bool dead = false; // cerrada: se borra al final de la vuelta
    };

    struct Room {
      Network::RoomId id{};
      Network::RoomSecret secret{};
      Network::GameKey game;
      Network::RoomListing listing;
      std::uint64_t owner = 0; // conexión del dueño
      std::uint32_t ownerAddress = 0;
      std::array<std::uint64_t, MAX_GUEST_SLOTS> guests{}; // conexión de cada invitado por participante - 2; 0, plaza libre
      std::size_t slots = 3; // plazas de invitado: capacity - 1
      std::uint64_t order = 0; // orden de creación, para la lista
      Bucket data; // bytes del dueño hacia sus invitados
      Bucket updates;
    };

    struct Address {
      std::size_t connections = 0, pending = 0, rooms = 0;
      Bucket connects, lists, publishes, joins;
      double lastUsed = 0.0;
    };

    std::string_view CauseName(Cause cause) {
      switch (cause) {
        case Cause::Refused:
          return "refused";
        case Cause::Closed:
          return "closed";
        case Cause::Lost:
          return "lost";
        case Cause::Silent:
          return "silent";
        case Cause::Slow:
          return "slow";
        case Cause::Left:
          return "left";
        case Cause::Kicked:
          return "kicked";
        case Cause::Shutdown:
          return "shutdown";
      }
      return "unknown";
    }

    std::string_view RefusalName(RoomRefusal code) {
      switch (code) {
        case RoomRefusal::BadRequest:
          return "BadRequest";
        case RoomRefusal::OtherVersion:
          return "OtherVersion";
        case RoomRefusal::GameNotServed:
          return "GameNotServed";
        case RoomRefusal::ServerFull:
          return "ServerFull";
        case RoomRefusal::AddressBusy:
          return "AddressBusy";
        case RoomRefusal::RateLimited:
          return "RateLimited";
        case RoomRefusal::RoomNotFound:
          return "RoomNotFound";
        case RoomRefusal::RoomFull:
          return "RoomFull";
        case RoomRefusal::RoomPlaying:
          return "RoomPlaying";
        case RoomRefusal::OtherGameVersion:
          return "OtherGameVersion";
        case RoomRefusal::NotOwner:
          return "NotOwner";
        case RoomRefusal::BadText:
          return "BadText";
        case RoomRefusal::ServerBusy:
          return "ServerBusy";
        case RoomRefusal::Shutdown:
          return "Shutdown";
        case RoomRefusal::TimedOut:
          return "TimedOut";
        case RoomRefusal::TooLarge:
          return "TooLarge";
        case RoomRefusal::Slow:
          return "Slow";
      }
      return "Unknown";
    }

    // Año y mes UTC de unos segundos Unix como AAAAMM (algoritmo de días civiles de H. Hinnant).
    int MonthKey(std::int64_t unixSeconds) {
      std::int64_t days = unixSeconds / 86400;
      if (unixSeconds % 86400 < 0) {
        --days;
      }
      const std::int64_t z = days + 719468;
      const std::int64_t era = (z >= 0 ? z : z - 146096) / 146097;
      const std::int64_t doe = z - era * 146097;
      const std::int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
      const std::int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
      const std::int64_t mp = (5 * doy + 2) / 153;
      const std::int64_t month = mp < 10 ? mp + 3 : mp - 9;
      const std::int64_t year = yoe + era * 400 + (month <= 2 ? 1 : 0);
      return static_cast<int>(year * 100 + month);
    }

    std::string MonthText(int key) {
      char text[16];
      std::snprintf(text, sizeof text, "%04d-%02d", key / 100, key % 100);
      return text;
    }

    std::string Rate(double bytesPerSecond) {
      char text[32];
      std::snprintf(text, sizeof text, "%.1fKB/s", bytesPerSecond / 1000.0);
      return text;
    }

    std::string Quoted(std::string_view text) { return "\"" + std::string(text) + "\""; }
  } // namespace

  struct Server::State {
    Options options;
    std::function<double()> now;
    std::function<std::int64_t()> utcNow;
    Net::Handle listener = Net::Invalid;
    std::uint16_t port = 0;
    bool running = false;
    std::string error;
    std::uint64_t nextSerial = 1, nextOrder = 1;
    std::map<std::uint64_t, Connection> connections; // por número: la vuelta las recorre siempre en el mismo orden
    std::map<Network::RoomId, Room> rooms;
    std::unordered_map<std::uint32_t, Address> addresses;
    std::size_t pendingCount = 0;
    std::size_t totalQueued = 0;
    std::vector<std::string> log;
    Stats counters; // solo los acumulados; GetStats calcula el resto
    std::array<std::uint64_t, WINDOW_SECONDS> inWindow{}, outWindow{};
    std::int64_t windowSecond = 0;
    int month = 0;
    std::uint64_t monthBytes = 0;
    double lastUsageSave = 0.0, lastStats = 0.0, lastCleanup = 0.0;
    double statsCpu = 0.0, statsReal = 0.0; // para el porcentaje de CPU entre dos líneas de cifras
    std::array<std::uint8_t, 16> salt{};
    std::int64_t saltDay = -1;
    std::vector<char> chunk = std::vector<char>(READ_CHUNK);
    double clock = 0.0; // la hora de esta vuelta

    // --- Registro ---

    void Log(std::string line) { log.push_back(std::move(line)); }

    // La IPv4 para el registro: tal cual solo con logAddresses; si no, una huella con una sal que cambia cada día.
    std::string Tag(std::uint32_t address) {
      if (options.logAddresses) {
        return "ip=" + Net::FormatIpv4(address);
      }
      const std::int64_t day = utcNow() / 86400;
      if (day != saltDay) {
        System::RandomBytes(salt.data(), salt.size());
        saltDay = day;
      }
      const std::array<char, 4> bytes = {static_cast<char>(address >> 24), static_cast<char>(address >> 16), static_cast<char>(address >> 8),
                                         static_cast<char>(address)};
      Sha256 hash;
      hash.Update(std::string_view(reinterpret_cast<const char *>(salt.data()), salt.size()));
      hash.Update(std::string_view(bytes.data(), bytes.size()));
      return "ip#" + hash.HexDigest().substr(0, 8);
    }

    // --- Direcciones ---

    Address *AddressOf(std::uint32_t ip) {
      auto found = addresses.find(ip);
      if (found == addresses.end()) {
        if (addresses.size() >= ADDRESS_LIMIT) {
          CleanupAddresses(true);
          if (addresses.size() >= ADDRESS_LIMIT) {
            return nullptr;
          }
        }
        Address address;
        address.connects.Setup(options.connectsPerMinute / 60.0, options.connectsPerMinute, clock);
        address.lists.Setup(options.addressListsPerSecond, options.addressListBurst, clock);
        address.publishes.Setup(options.publishesPerMinute / 60.0, options.publishesPerMinute, clock);
        address.joins.Setup(options.joinsPerMinute / 60.0, options.joinsPerMinute, clock);
        found = addresses.emplace(ip, address).first;
      }
      found->second.lastUsed = clock;
      return &found->second;
    }

    // Olvida las IPv4 sin conexiones ni salas: tras ADDRESS_FORGET_SECONDS sus cubos ya estarían llenos, así que no se pierde ningún límite.
    void CleanupAddresses(bool urgent) {
      for (auto it = addresses.begin(); it != addresses.end();) {
        const Address &address = it->second;
        const bool idle = address.connections == 0 && address.rooms == 0;
        if (idle && (urgent || clock - address.lastUsed > ADDRESS_FORGET_SECONDS)) {
          it = addresses.erase(it);
        } else {
          ++it;
        }
      }
    }

    // --- Cifras ---

    void AdvanceWindow() {
      const auto second = static_cast<std::int64_t>(std::floor(clock));
      if (second <= windowSecond) {
        return;
      }
      const std::int64_t steps = std::min<std::int64_t>(second - windowSecond, static_cast<std::int64_t>(WINDOW_SECONDS));
      for (std::int64_t i = 1; i <= steps; ++i) {
        const auto slot = static_cast<std::size_t>((windowSecond + i) % static_cast<std::int64_t>(WINDOW_SECONDS));
        inWindow[slot] = 0;
        outWindow[slot] = 0;
      }
      windowSecond = second;
    }

    std::size_t Slot() const { return static_cast<std::size_t>(windowSecond % static_cast<std::int64_t>(WINDOW_SECONDS)); }

    double Average(const std::array<std::uint64_t, WINDOW_SECONDS> &window) const {
      std::uint64_t total = 0;
      for (const std::uint64_t bytes : window) {
        total += bytes;
      }
      return static_cast<double>(total) / static_cast<double>(WINDOW_SECONDS);
    }

    void CountIn(std::size_t bytes) {
      counters.bytesIn += bytes;
      inWindow[Slot()] += bytes;
    }

    void CountOut(std::size_t bytes) {
      counters.bytesOut += bytes;
      outWindow[Slot()] += bytes;
      monthBytes += bytes;
    }

    // Al tope de salida o del cupo del mes: no se admiten salas ni invitados nuevos.
    bool Busy() const {
      return (options.monthlyEgressBytes > 0.0 && static_cast<double>(monthBytes) >= options.monthlyEgressBytes) ||
             Average(outWindow) > options.egressBytesPerSecond;
    }

    void CheckMonth() {
      const int current = MonthKey(utcNow());
      if (current != month) {
        if (month != 0) {
          Log("month " + MonthText(current) + " starts: the egress count goes back to 0 (" + MonthText(month) + " sent " + std::to_string(monthBytes) + " bytes)");
        }
        month = current;
        monthBytes = 0;
      }
    }

    void LoadUsage() {
      if (options.usageFile.empty()) {
        return;
      }
      std::ifstream file(options.usageFile);
      std::string text;
      std::uint64_t bytes = 0;
      if (file >> text >> bytes && text == MonthText(month)) {
        monthBytes = bytes;
        Log("usage: " + std::to_string(bytes) + " bytes already sent in " + text);
      }
    }

    // Escribe aparte y renombra: un corte a medias deja el archivo anterior entero.
    void SaveUsage() {
      lastUsageSave = clock;
      if (options.usageFile.empty()) {
        return;
      }
      const std::filesystem::path target(options.usageFile);
      std::filesystem::path temporary = target;
      temporary += ".tmp";
      {
        std::ofstream file(temporary, std::ios::trunc);
        file << MonthText(month) << ' ' << monthBytes << '\n';
        if (!file) {
          Log("usage: cannot write " + temporary.string());
          return;
        }
      }
      std::error_code failure;
      std::filesystem::rename(temporary, target, failure);
      if (failure) {
        Log("usage: cannot replace " + target.string() + ": " + failure.message());
      }
    }

    void StatsLine() {
      lastStats = clock;
      const System::Usage usage = System::ProcessUsage();
      const double real = System::MonotonicSeconds();
      const double cpu = real > statsReal && statsReal > 0.0 ? 100.0 * (usage.cpuSeconds - statsCpu) / (real - statsReal) : 0.0;
      statsCpu = usage.cpuSeconds;
      statsReal = real;
      const Stats stats = Snapshot();
      char numbers[96];
      std::snprintf(numbers, sizeof numbers, "cpu=%.1f%% rss=%.1fMB", cpu, static_cast<double>(usage.residentBytes) / 1e6);
      Log("stats rooms=" + std::to_string(stats.rooms) + " listed=" + std::to_string(stats.listedRooms) + " conns=" + std::to_string(stats.connections) +
          " owners=" + std::to_string(stats.owners) + " guests=" + std::to_string(stats.guests) + " browsers=" + std::to_string(stats.browsers) +
          " pending=" + std::to_string(stats.pending) + " in=" + Rate(stats.inPerSecond) + " out=" + Rate(stats.outPerSecond) + " " + numbers +
          " queued=" + std::to_string(stats.queuedBytes) + " refused=" + std::to_string(stats.refused) + " dropped=" + std::to_string(stats.dropped) +
          " month=" + std::to_string(stats.monthBytesOut));
    }

    Stats Snapshot() const {
      Stats stats = counters;
      stats.rooms = rooms.size();
      stats.listedRooms = static_cast<std::size_t>(std::count_if(rooms.begin(), rooms.end(), [](const auto &entry) { return entry.second.listing.listed; }));
      stats.connections = stats.owners = stats.guests = stats.browsers = stats.pending = stats.bufferedBytes = 0;
      for (const auto &[serial, connection] : connections) {
        if (connection.dead) {
          continue;
        }
        ++stats.connections;
        stats.owners += connection.phase == Phase::Owner || connection.phase == Phase::OwnerWaiting ? 1 : 0;
        stats.guests += connection.phase == Phase::Guest || connection.phase == Phase::GuestWaiting ? 1 : 0;
        stats.browsers += connection.phase == Phase::Browser ? 1 : 0;
        stats.pending += connection.phase == Phase::Pending ? 1 : 0;
        stats.bufferedBytes += connection.in.size() - connection.inOffset;
      }
      stats.inPerSecond = Average(inWindow);
      stats.outPerSecond = Average(outWindow);
      stats.monthBytesOut = monthBytes;
      stats.queuedBytes = totalQueued;
      return stats;
    }

    // --- Colas ---

    Connection *Find(std::uint64_t serial) {
      const auto found = connections.find(serial);
      return found == connections.end() || found->second.dead ? nullptr : &found->second;
    }

    std::size_t QueueLimit(const Connection &connection) const {
      switch (connection.phase == Phase::Closing ? connection.before : connection.phase) {
        case Phase::Owner:
        case Phase::OwnerWaiting:
          return options.ownerQueueBytes;
        case Phase::Guest:
        case Phase::GuestWaiting:
          return options.guestQueueBytes;
        case Phase::Browser:
          return options.browserQueueBytes;
        default:
          return options.controlFrameBytes;
      }
    }

    std::size_t FrameLimit(const Connection &connection) const {
      switch (connection.phase) {
        case Phase::Pending:
          return options.helloFrameBytes;
        case Phase::Owner:
          return options.ownerFrameBytes;
        case Phase::Guest:
          return options.guestFrameBytes;
        default:
          return options.controlFrameBytes;
      }
    }

    // Pone una trama en la cola; false si no cabe en el tope de esa conexión (quien llama decide qué hacer).
    bool Enqueue(Connection &connection, const Frame &frame) {
      if (connection.dead) {
        return true;
      }
      if (connection.queued + frame->size() > QueueLimit(connection)) {
        return false;
      }
      connection.out.push_back(frame);
      connection.queued += frame->size();
      connection.lastSent = clock; // lo que espera en la cola también cuenta para el latido: no se amontonan Ping
      totalQueued += frame->size();
      return true;
    }

    // Envía un mensaje propio; si no cabe, la conexión no recibe a tiempo y se corta.
    void Send(Connection &connection, std::string bytes) {
      if (!Enqueue(connection, std::make_shared<const std::string>(std::move(bytes)))) {
        Finish(connection, Cause::Slow);
      }
    }

    void Flush(Connection &connection) {
      while (!connection.dead && !connection.out.empty()) {
        const std::string &frame = *connection.out.front();
        std::size_t sent = 0;
        const Net::Io io = Net::Send(connection.socket, frame.data() + connection.outOffset, frame.size() - connection.outOffset, sent);
        if (sent > 0) {
          connection.outOffset += sent;
          connection.queued -= sent;
          totalQueued -= sent;
          CountOut(sent);
        }
        if (connection.outOffset == frame.size()) {
          connection.out.pop_front();
          connection.outOffset = 0;
          ++counters.framesOut;
          continue;
        }
        if (io == Net::Io::Closed || io == Net::Io::Failed) {
          Finish(connection, Cause::Lost);
          return;
        }
        if (io == Net::Io::WouldBlock || sent == 0) {
          break;
        }
      }
      if (!connection.dead && connection.phase == Phase::Closing && connection.out.empty() && !connection.shutdownSent) {
        Net::ShutdownWrite(connection.socket);
        connection.shutdownSent = true;
      }
    }

    // También las que cierran sin nada en cola: Flush les cierra su lado para que el otro vea el final.
    void FlushAll() {
      for (auto &[serial, connection] : connections) {
        if (!connection.dead && (!connection.out.empty() || (connection.phase == Phase::Closing && !connection.shutdownSent))) {
          Flush(connection);
        }
      }
    }

    // Más pendiente en total que el tope: se corta a quien más tiene en su cola, que es quien no recibe.
    void ShedQueues() {
      while (totalQueued > options.totalQueueBytes) {
        Connection *largest = nullptr;
        for (auto &[serial, connection] : connections) {
          if (!connection.dead && (largest == nullptr || connection.queued > largest->queued)) {
            largest = &connection;
          }
        }
        if (largest == nullptr || largest->queued == 0) {
          return;
        }
        Log("queue limit: dropping connection " + std::to_string(largest->serial) + " with " + std::to_string(largest->queued) + " bytes queued");
        if (largest->phase == Phase::Closing) {
          Kill(*largest);
        } else {
          Finish(*largest, Cause::Slow);
        }
      }
    }

    // --- Fin de una conexión ---

    void ReleasePending(Connection &connection) {
      if (!connection.pendingCounted) {
        return;
      }
      connection.pendingCounted = false;
      if (pendingCount > 0) {
        --pendingCount;
      }
      if (const auto found = addresses.find(connection.address); found != addresses.end() && found->second.pending > 0) {
        --found->second.pending;
      }
    }

    // Corta en seco: su cola se descarta.
    void Kill(Connection &connection) {
      if (connection.dead) {
        return;
      }
      if (connection.phase == Phase::Owner && connection.hasRoom) {
        EndRoom(connection, OWNER_LOST, Cause::Lost);
      } else if (connection.phase == Phase::Guest && connection.hasRoom) {
        ReleaseGuest(connection, GUEST_LOST, Cause::Lost);
      }
      ReleasePending(connection);
      totalQueued -= connection.queued;
      connection.queued = 0;
      connection.out.clear();
      Net::Close(connection.socket);
      connection.socket = Net::Invalid;
      connection.dead = true;
    }

    // Tras su último aviso: vacía la cola, cierra su lado y espera a que el otro cierre, como mucho lingerSeconds.
    void Linger(Connection &connection) {
      if (connection.dead || connection.phase == Phase::Closing) {
        return;
      }
      ReleasePending(connection);
      connection.before = connection.phase;
      connection.phase = Phase::Closing;
      connection.closingSince = clock;
    }

    // Lo que una conexión deja atrás según su papel y cómo se cierra; los cortes por la red o por cola no esperan.
    void Finish(Connection &connection, Cause cause, RoomRefusal code = RoomRefusal::BadRequest) {
      if (connection.dead || connection.phase == Phase::Closing) {
        return;
      }
      if (connection.phase == Phase::Owner && connection.hasRoom) {
        const std::string_view reason = cause == Cause::Silent ? OWNER_SILENT : cause == Cause::Shutdown ? Network::RefusalText(RoomRefusal::Shutdown) : OWNER_LOST;
        EndRoom(connection, reason, cause);
      } else if (connection.phase == Phase::Guest && connection.hasRoom) {
        std::string_view reason = GUEST_LOST;
        if (cause == Cause::Closed) {
          reason = GUEST_CLOSED;
        } else if (cause == Cause::Slow) {
          reason = SLOW;
        } else if (cause == Cause::Refused && code != RoomRefusal::TimedOut) {
          reason = OUT_OF_LIMITS;
        }
        ReleaseGuest(connection, cause == Cause::Kicked || cause == Cause::Shutdown ? std::string_view() : reason, cause);
      }
      if (cause == Cause::Closed || cause == Cause::Lost || cause == Cause::Silent || cause == Cause::Slow) {
        if (cause == Cause::Slow) {
          ++counters.dropped;
        }
        Kill(connection);
      } else {
        Linger(connection);
      }
    }

    void Refuse(Connection &connection, RoomRefusal code) {
      if (connection.dead || connection.phase == Phase::Closing) {
        return;
      }
      Network::RefusedMessage refused;
      refused.code = code;
      refused.reason = std::string(Network::RefusalText(code));
      ++counters.refused;
      Log("refused " + std::string(RefusalName(code)) + " " + Tag(connection.address) + " connection=" + std::to_string(connection.serial));
      if (!Enqueue(connection, std::make_shared<const std::string>(Network::Encode(refused)))) {
        Finish(connection, Cause::Slow);
        return;
      }
      Finish(connection, Cause::Refused, code);
    }

    // La sala del dueño termina: sale de la lista y cada invitado recibe el motivo antes de cerrar.
    void EndRoom(Connection &owner, std::string_view reason, Cause cause) {
      if (!owner.hasRoom) {
        return;
      }
      owner.hasRoom = false;
      const auto found = rooms.find(owner.room);
      if (found == rooms.end()) {
        return;
      }
      const Room room = std::move(found->second);
      rooms.erase(found);
      if (const auto address = addresses.find(room.ownerAddress); address != addresses.end() && address->second.rooms > 0) {
        --address->second.rooms;
      }
      Network::RoomClosedMessage closed;
      closed.reason = std::string(reason);
      const Frame frame = std::make_shared<const std::string>(Network::Encode(closed));
      for (std::size_t slot = 0; slot < room.slots; ++slot) {
        Connection *guest = room.guests[slot] == 0 ? nullptr : Find(room.guests[slot]);
        if (guest == nullptr || guest->phase == Phase::Closing) {
          continue;
        }
        guest->hasRoom = false;
        if (!Enqueue(*guest, frame)) {
          Kill(*guest);
          continue;
        }
        Linger(*guest);
      }
      Log("room close id=" + Network::RoomIdText(room.id) + " cause=" + std::string(CauseName(cause)));
    }

    // El invitado deja su plaza; con un motivo, su dueño lo sabe.
    void ReleaseGuest(Connection &guest, std::string_view reasonForOwner, Cause cause) {
      if (!guest.hasRoom) {
        return;
      }
      guest.hasRoom = false;
      const auto found = rooms.find(guest.room);
      if (found == rooms.end()) {
        return;
      }
      Room &room = found->second;
      const std::size_t slot = guest.peer >= 2 ? guest.peer - 2u : MAX_GUEST_SLOTS;
      if (slot < room.slots && room.guests[slot] == guest.serial) {
        room.guests[slot] = 0;
      }
      Log("leave room=" + Network::RoomIdText(room.id) + " peer=" + std::to_string(guest.peer) + " cause=" + std::string(CauseName(cause)));
      Connection *owner = Find(room.owner);
      if (reasonForOwner.empty() || owner == nullptr || owner->phase != Phase::Owner) {
        return;
      }
      Network::PeerLeftMessage left;
      left.peer = guest.peer;
      left.reason = std::string(reasonForOwner);
      if (!Enqueue(*owner, std::make_shared<const std::string>(Network::Encode(left)))) {
        Finish(*owner, Cause::Slow);
      }
    }

    // --- Mensajes por papel ---

    // Lo común a quien ya saludó: Ping, Pong y las órdenes del dueño fuera de su conexión. true si la trama era de estas.
    bool Common(Connection &connection, RoomFrame type, std::string_view body) {
      if (type == RoomFrame::Ping) {
        Network::PingMessage ping;
        if (!Network::Decode(body, ping)) {
          Refuse(connection, RoomRefusal::BadRequest);
          return true;
        }
        Network::PongMessage pong;
        pong.nonce = ping.nonce;
        Send(connection, Network::Encode(pong));
        return true;
      }
      if (type == RoomFrame::Pong) {
        Network::PongMessage pong;
        if (!Network::Decode(body, pong)) {
          Refuse(connection, RoomRefusal::BadRequest);
        }
        return true;
      }
      if (connection.phase != Phase::Owner && (type == RoomFrame::Update || type == RoomFrame::Close || type == RoomFrame::Kick)) {
        Refuse(connection, RoomRefusal::NotOwner); // el secreto solo vale por la conexión del dueño
        return true;
      }
      return false;
    }

    bool Served(std::string_view tag) const { return std::find(options.games.begin(), options.games.end(), tag) != options.games.end(); }

    void OnPending(Connection &connection, RoomFrame type, std::string_view body) {
      if (type != RoomFrame::Hello) {
        ++counters.dropped;
        Kill(connection); // no habla este protocolo: se corta sin contestar
        return;
      }
      Network::HelloMessage hello;
      RoomRefusal refusal = RoomRefusal::BadRequest;
      if (!Network::Decode(body, hello, refusal)) {
        if (refusal == RoomRefusal::OtherVersion || body.substr(0, Network::RoomMagic.size()) == Network::RoomMagic) {
          Refuse(connection, refusal);
        } else {
          ++counters.dropped;
          Kill(connection);
        }
        return;
      }
      if (!Served(hello.game.tag)) {
        Refuse(connection, RoomRefusal::GameNotServed);
        return;
      }
      ReleasePending(connection);
      connection.game = hello.game;
      connection.since = clock;
      connection.lastRequest = clock;
      switch (hello.role) {
        case Network::ClientRole::Browser:
          connection.phase = Phase::Browser;
          connection.lists.Setup(options.listsPerSecond, options.listBurst, clock);
          break;
        case Network::ClientRole::Owner:
          connection.phase = Phase::OwnerWaiting;
          break;
        case Network::ClientRole::Guest:
          connection.phase = Phase::GuestWaiting;
          break;
      }
      Network::WelcomeMessage welcome;
      welcome.terms.heartbeatSeconds = static_cast<std::uint8_t>(std::clamp(std::lround(options.heartbeatSeconds), 1L, 254L));
      welcome.terms.deadSeconds = static_cast<std::uint8_t>(std::clamp(std::lround(options.deadSeconds), static_cast<long>(welcome.terms.heartbeatSeconds) + 1, 255L));
      welcome.terms.maxGuests = static_cast<std::uint8_t>(options.maxGuestsPerRoom);
      welcome.terms.ownerFrameBytes = static_cast<std::uint32_t>(options.ownerFrameBytes);
      welcome.terms.guestFrameBytes = static_cast<std::uint32_t>(options.guestFrameBytes);
      Send(connection, Network::Encode(welcome));
    }

    // La página de una lista: solo las salas listadas de su juego y su versión, en el orden de la lista.
    Network::ListPage Page(const Network::GameKey &game, const Network::ListQuery &query) {
      struct Entry {
        const Room *room;
        std::uint8_t players;
        bool open;
      };
      std::vector<Entry> matching;
      std::size_t others = 0;
      for (const auto &[id, room] : rooms) {
        if (!room.listing.listed || room.game.tag != game.tag) {
          continue;
        }
        if (room.game.protocol != game.protocol) {
          ++others;
          continue;
        }
        const std::uint8_t players = Players(room);
        const bool open = room.listing.phase == Network::RoomPhase::Waiting && players < room.listing.capacity;
        if (!query.waitingOnly || open) {
          matching.push_back({&room, players, open});
        }
      }
      std::sort(matching.begin(), matching.end(), [](const Entry &a, const Entry &b) {
        if (a.open != b.open) {
          return a.open;
        }
        if (a.players != b.players) {
          return a.players > b.players;
        }
        if (a.room->order != b.room->order) {
          return a.room->order < b.room->order;
        }
        return a.room->id < b.room->id;
      });
      Network::ListPage page;
      page.offset = query.offset;
      page.total = static_cast<std::uint16_t>(std::min<std::size_t>(matching.size(), 65535));
      page.otherVersions = static_cast<std::uint16_t>(std::min<std::size_t>(others, 65535));
      for (std::size_t i = query.offset; i < matching.size() && page.rooms.size() < static_cast<std::size_t>(query.limit); ++i) {
        const Room &room = *matching[i].room;
        Network::RoomSummary summary;
        summary.id = room.id;
        summary.name = room.listing.name;
        summary.level = room.listing.level;
        summary.mode = room.listing.mode;
        summary.players = matching[i].players;
        summary.capacity = room.listing.capacity;
        summary.phase = room.listing.phase;
        page.rooms.push_back(std::move(summary));
      }
      return page;
    }

    static std::uint8_t Players(const Room &room) {
      std::uint8_t players = 1;
      for (std::size_t slot = 0; slot < room.slots; ++slot) {
        players = static_cast<std::uint8_t>(players + (room.guests[slot] != 0 ? 1 : 0));
      }
      return players;
    }

    void OnBrowser(Connection &connection, RoomFrame type, std::string_view body) {
      if (Common(connection, type, body)) {
        return;
      }
      Network::ListMessage list;
      if (type != RoomFrame::List || !Network::Decode(body, list)) {
        Refuse(connection, RoomRefusal::BadRequest);
        return;
      }
      Address *address = AddressOf(connection.address);
      if (!connection.lists.Take(1.0, clock) || address == nullptr || !address->lists.Take(1.0, clock)) {
        Refuse(connection, RoomRefusal::RateLimited);
        return;
      }
      connection.lastRequest = clock;
      Network::RoomsMessage rooms;
      rooms.page = Page(connection.game, list.query);
      Send(connection, Network::Encode(rooms));
    }

    void OnOwnerWaiting(Connection &connection, RoomFrame type, std::string_view body) {
      if (Common(connection, type, body)) {
        return;
      }
      Network::PublishMessage publish;
      if (type != RoomFrame::Publish || !Network::Decode(body, publish)) {
        Refuse(connection, RoomRefusal::BadRequest);
        return;
      }
      Address *address = AddressOf(connection.address);
      if (address == nullptr || !address->publishes.Take(1.0, clock)) {
        Refuse(connection, RoomRefusal::RateLimited);
        return;
      }
      if (Busy()) {
        Refuse(connection, RoomRefusal::ServerBusy);
        return;
      }
      if (rooms.size() >= options.maxRooms) {
        Refuse(connection, RoomRefusal::ServerFull);
        return;
      }
      if (address->rooms >= options.maxRoomsPerAddress) {
        Refuse(connection, RoomRefusal::AddressBusy);
        return;
      }
      const Network::RoomListing &listing = publish.listing;
      if (listing.capacity < 2 || static_cast<std::size_t>(listing.capacity) > 1 + options.maxGuestsPerRoom) {
        Refuse(connection, RoomRefusal::BadRequest);
        return;
      }
      if (!Network::IsValidListing(listing, static_cast<std::uint8_t>(options.maxGuestsPerRoom))) {
        Refuse(connection, RoomRefusal::BadText);
        return;
      }
      Room room;
      bool drawn = System::RandomBytes(room.secret.data(), room.secret.size());
      do {
        drawn = drawn && System::RandomBytes(room.id.data(), room.id.size());
      } while (drawn && (rooms.contains(room.id) || room.id == Network::RoomId{}));
      if (!drawn) {
        Log("error: the system random generator failed");
        Refuse(connection, RoomRefusal::ServerBusy);
        return;
      }
      room.game = connection.game;
      room.listing = listing;
      room.owner = connection.serial;
      room.ownerAddress = connection.address;
      room.slots = listing.capacity - 1u;
      room.order = nextOrder++;
      room.data.Setup(options.roomBytesPerSecond, options.roomBurstBytes, clock);
      room.updates.Setup(options.updatesPerSecond, options.updateBurst, clock);
      const Network::RoomId id = room.id;
      Network::PublishedMessage published;
      published.room = room.id;
      published.secret = room.secret;
      rooms.emplace(id, std::move(room));
      ++address->rooms;
      connection.phase = Phase::Owner;
      connection.room = id;
      connection.hasRoom = true;
      Log("room open id=" + Network::RoomIdText(id) + " game=" + connection.game.tag + "/" + std::to_string(connection.game.protocol) + " " + Tag(connection.address) +
          " listed=" + (listing.listed ? "1" : "0") + " capacity=" + std::to_string(listing.capacity) + " name=" + Quoted(listing.name));
      Send(connection, Network::Encode(published));
    }

    void OnOwner(Connection &connection, RoomFrame type, std::string_view body, std::string_view whole) {
      if (Common(connection, type, body)) {
        return;
      }
      const auto found = rooms.find(connection.room);
      if (!connection.hasRoom || found == rooms.end()) {
        Refuse(connection, RoomRefusal::BadRequest);
        return;
      }
      Room &room = found->second;
      switch (type) {
        case RoomFrame::Data:
          FromOwner(connection, room, body, whole);
          return;
        case RoomFrame::Update: {
          Network::UpdateMessage update;
          if (!Network::Decode(body, update)) {
            Refuse(connection, RoomRefusal::BadRequest);
            return;
          }
          if (!Network::SameSecret(update.secret, room.secret)) {
            Refuse(connection, RoomRefusal::NotOwner);
            return;
          }
          if (!room.updates.Take(1.0, clock)) {
            return; // demasiado seguido: se descarta y vale el siguiente
          }
          const Network::RoomListing &listing = update.listing;
          if (!Network::IsRoomText(listing.name, Network::RoomNameBytes, false) || !Network::IsRoomText(listing.level, Network::RoomTextBytes, true) ||
              !Network::IsRoomText(listing.mode, Network::RoomTextBytes, true)) {
            Refuse(connection, RoomRefusal::BadText);
            return;
          }
          room.listing.name = listing.name;
          room.listing.level = listing.level;
          room.listing.mode = listing.mode;
          room.listing.phase = listing.phase;
          room.listing.listed = listing.listed;
          return;
        }
        case RoomFrame::Close: {
          Network::CloseMessage close;
          if (!Network::Decode(body, close)) {
            Refuse(connection, RoomRefusal::BadRequest);
            return;
          }
          if (!Network::SameSecret(close.secret, room.secret)) {
            Refuse(connection, RoomRefusal::NotOwner);
            return;
          }
          EndRoom(connection, Network::ReasonText(close.reason, OWNER_CLOSED), Cause::Left);
          Linger(connection);
          return;
        }
        case RoomFrame::Kick: {
          Network::KickMessage kick;
          if (!Network::Decode(body, kick)) {
            Refuse(connection, RoomRefusal::BadRequest);
            return;
          }
          if (!Network::SameSecret(kick.secret, room.secret)) {
            Refuse(connection, RoomRefusal::NotOwner);
            return;
          }
          const std::size_t slot = kick.peer >= 2 ? kick.peer - 2u : MAX_GUEST_SLOTS;
          Connection *guest = slot < room.slots && room.guests[slot] != 0 ? Find(room.guests[slot]) : nullptr;
          if (guest == nullptr || guest->phase != Phase::Guest) {
            return; // ya no está: nada que hacer
          }
          Network::RoomClosedMessage closed;
          closed.reason = Network::ReasonText(kick.reason, KICKED);
          if (!Enqueue(*guest, std::make_shared<const std::string>(Network::Encode(closed)))) {
            Finish(*guest, Cause::Slow);
            return;
          }
          ReleaseGuest(*guest, std::string_view(), Cause::Kicked); // el dueño ya lo sabe: sin PeerLeft
          Linger(*guest);
          return;
        }
        default:
          Refuse(connection, RoomRefusal::BadRequest);
          return;
      }
    }

    // Un Data del dueño: el mismo cuerpo, con el participante cambiado de destino a origen, a uno o a todos sus invitados.
    void FromOwner(Connection &owner, Room &room, std::string_view body, std::string_view whole) {
      const auto data = Network::DecodeData(body);
      if (!data || data->first == Network::OwnerPeer || static_cast<std::size_t>(data->first) > 1 + room.slots) {
        Refuse(owner, RoomRefusal::BadRequest);
        return;
      }
      auto copy = std::make_shared<std::string>(whole);
      (*copy)[Network::DataPeerOffset] = static_cast<char>(Network::OwnerPeer);
      const Frame frame = std::move(copy);
      std::vector<std::uint64_t> targets;
      if (data->first == Network::AllGuests) {
        for (std::size_t slot = 0; slot < room.slots; ++slot) {
          if (room.guests[slot] != 0) {
            targets.push_back(room.guests[slot]);
          }
        }
      } else if (room.guests[data->first - 2u] != 0) {
        targets.push_back(room.guests[data->first - 2u]);
      }
      const Network::RoomId id = room.id;
      for (const std::uint64_t serial : targets) {
        Connection *guest = Find(serial);
        if (guest != nullptr && guest->phase == Phase::Guest && !Enqueue(*guest, frame)) {
          Finish(*guest, Cause::Slow); // no recibe a tiempo: fuera, y su dueño lo sabe
        }
        if (!rooms.contains(id)) {
          return; // la sala terminó por el camino: room ya no vale
        }
      }
    }

    void OnGuestWaiting(Connection &connection, RoomFrame type, std::string_view body) {
      if (Common(connection, type, body)) {
        return;
      }
      Network::JoinMessage join;
      if (type != RoomFrame::Join || !Network::Decode(body, join)) {
        Refuse(connection, RoomRefusal::BadRequest);
        return;
      }
      Address *address = AddressOf(connection.address);
      if (address == nullptr || !address->joins.Take(1.0, clock)) {
        Refuse(connection, RoomRefusal::RateLimited);
        return;
      }
      const auto found = rooms.find(join.room);
      if (found == rooms.end() || found->second.game.tag != connection.game.tag) {
        Refuse(connection, RoomRefusal::RoomNotFound); // la sala de otro juego no existe para este
        return;
      }
      Room &room = found->second;
      if (room.game.protocol != connection.game.protocol) {
        Refuse(connection, RoomRefusal::OtherGameVersion);
        return;
      }
      if (room.listing.phase == Network::RoomPhase::Playing) {
        Refuse(connection, RoomRefusal::RoomPlaying);
        return;
      }
      std::size_t slot = 0;
      while (slot < room.slots && room.guests[slot] != 0) {
        ++slot;
      }
      if (slot >= room.slots) {
        Refuse(connection, RoomRefusal::RoomFull);
        return;
      }
      if (Busy()) {
        Refuse(connection, RoomRefusal::ServerBusy);
        return;
      }
      Connection *owner = Find(room.owner);
      if (owner == nullptr || owner->phase != Phase::Owner) {
        Refuse(connection, RoomRefusal::RoomNotFound);
        return;
      }
      room.guests[slot] = connection.serial;
      connection.phase = Phase::Guest;
      connection.room = room.id;
      connection.hasRoom = true;
      connection.peer = static_cast<std::uint8_t>(slot + 2);
      connection.data.Setup(options.guestBytesPerSecond, options.guestBurstBytes, clock);
      Net::Tune(connection.socket, GUEST_SEND_BUFFER);
      Log("join room=" + Network::RoomIdText(room.id) + " peer=" + std::to_string(connection.peer) + " " + Tag(connection.address));
      Network::JoinedMessage joined;
      joined.peer = connection.peer;
      Network::PeerJoinedMessage peer;
      peer.peer = connection.peer;
      Send(connection, Network::Encode(joined)); // al invitado primero y al dueño después: su primer Data llega tras PeerJoined
      if (!Enqueue(*owner, std::make_shared<const std::string>(Network::Encode(peer)))) {
        Finish(*owner, Cause::Slow);
      }
    }

    void OnGuest(Connection &connection, RoomFrame type, std::string_view body, std::string_view whole) {
      if (Common(connection, type, body)) {
        return;
      }
      if (type == RoomFrame::Leave) {
        Network::LeaveMessage leave;
        if (!Network::Decode(body, leave)) {
          Refuse(connection, RoomRefusal::BadRequest);
          return;
        }
        ReleaseGuest(connection, Network::ReasonText(leave.reason, GUEST_LEFT), Cause::Left);
        Linger(connection);
        return;
      }
      const auto data = type == RoomFrame::Data ? Network::DecodeData(body) : std::nullopt;
      if (!data || data->first != Network::OwnerPeer) {
        Refuse(connection, RoomRefusal::BadRequest); // otro destino sería hacerse pasar por otro invitado
        return;
      }
      const auto found = rooms.find(connection.room);
      Connection *owner = connection.hasRoom && found != rooms.end() ? Find(found->second.owner) : nullptr;
      if (owner == nullptr || owner->phase != Phase::Owner) {
        return; // la sala está terminando: su aviso ya va en camino
      }
      auto copy = std::make_shared<std::string>(whole);
      (*copy)[Network::DataPeerOffset] = static_cast<char>(connection.peer); // el remitente lo pone el servidor
      if (!Enqueue(*owner, std::move(copy))) {
        Finish(*owner, Cause::Slow);
      }
    }

    void Handle(Connection &connection, RoomFrame type, std::string_view body, std::string_view whole) {
      switch (connection.phase) {
        case Phase::Pending:
          OnPending(connection, type, body);
          break;
        case Phase::Browser:
          OnBrowser(connection, type, body);
          break;
        case Phase::OwnerWaiting:
          OnOwnerWaiting(connection, type, body);
          break;
        case Phase::Owner:
          OnOwner(connection, type, body, whole);
          break;
        case Phase::GuestWaiting:
          OnGuestWaiting(connection, type, body);
          break;
        case Phase::Guest:
          OnGuest(connection, type, body, whole);
          break;
        case Phase::Closing:
          break;
      }
    }

    // --- Entrada ---

    // Separa y atiende las tramas completas; una cabecera que ya pasa del tope corta sin esperar al resto.
    void Process(Connection &connection) {
      bool completed = false;
      while (!connection.dead && connection.phase != Phase::Closing) {
        const std::string_view pending(connection.in.data() + connection.inOffset, connection.in.size() - connection.inOffset);
        const Network::FramePiece piece = Network::CutFrame(pending, FrameLimit(connection));
        if (piece.cut == Network::FrameCut::Incomplete) {
          break;
        }
        if (piece.cut != Network::FrameCut::Complete) {
          if (connection.phase == Phase::Pending) {
            ++counters.dropped;
            Kill(connection); // basura antes del saludo: no es un cliente del punto de encuentro
          } else {
            Refuse(connection, piece.cut == Network::FrameCut::TooLarge ? RoomRefusal::TooLarge : RoomRefusal::BadRequest);
          }
          return;
        }
        const std::size_t start = connection.inOffset;
        connection.inOffset += piece.size;
        ++counters.framesIn;
        completed = true;
        Handle(connection, piece.type, piece.body, std::string_view(connection.in.data() + start, piece.size));
      }
      if (connection.inOffset >= connection.in.size()) {
        connection.in.clear();
        connection.inOffset = 0;
      } else if (connection.inOffset >= COMPACT_BYTES) {
        connection.in.erase(0, connection.inOffset);
        connection.inOffset = 0;
      }
      if (connection.in.size() == connection.inOffset) {
        connection.partialSince = -1.0;
      } else if (completed || connection.partialSince < 0.0) {
        connection.partialSince = clock; // el plazo de una trama a medias cuenta desde la última completa
      }
    }

    // Lo que se puede leer ahora: el dueño y el invitado, según su cubo de ritmo; los demás, sin tope de ritmo.
    double ReadBudget(Connection &connection) {
      if (connection.phase == Phase::Owner) {
        const auto found = rooms.find(connection.room);
        return found == rooms.end() ? 0.0 : found->second.data.Available(clock);
      }
      if (connection.phase == Phase::Guest) {
        return connection.data.Available(clock);
      }
      return static_cast<double>(READ_CHUNK * READS_PER_UPDATE);
    }

    void Spend(Connection &connection, std::size_t bytes) {
      if (connection.phase == Phase::Owner) {
        if (const auto found = rooms.find(connection.room); found != rooms.end()) {
          found->second.data.Spend(static_cast<double>(bytes));
        }
      } else if (connection.phase == Phase::Guest) {
        connection.data.Spend(static_cast<double>(bytes));
      }
    }

    void Read(Connection &connection) {
      for (int reads = 0; reads < READS_PER_UPDATE && !connection.dead; ++reads) {
        const bool closing = connection.phase == Phase::Closing;
        const double budget = closing ? static_cast<double>(READ_CHUNK) : ReadBudget(connection);
        if (budget < 1.0) {
          return; // sin fichas: se lee cuando el cubo se llene un poco
        }
        const auto wanted = static_cast<std::size_t>(std::min(budget, static_cast<double>(READ_CHUNK)));
        std::size_t received = 0;
        const Net::Io io = Net::Receive(connection.socket, chunk.data(), wanted, received);
        if (io == Net::Io::WouldBlock) {
          return;
        }
        if (io != Net::Io::Done) {
          if (closing) {
            Kill(connection); // el otro ya cerró: el último aviso llegó
          } else {
            Finish(connection, io == Net::Io::Closed ? Cause::Closed : Cause::Lost);
          }
          return;
        }
        CountIn(received);
        connection.lastReceived = clock;
        if (closing) {
          continue; // tras el último aviso lo que llega se descarta
        }
        Spend(connection, received);
        connection.in.append(chunk.data(), received);
        Process(connection);
      }
    }

    // Lo que una conexión espera para leer; si su cubo está vacío no se vigila, y la espera de Poll no pasa de cuando vuelva a tener fichas.
    bool WantsRead(Connection &connection, int &timeout) {
      if (connection.phase != Phase::Owner && connection.phase != Phase::Guest) {
        return true;
      }
      Bucket *bucket = &connection.data;
      if (connection.phase == Phase::Owner) {
        const auto found = rooms.find(connection.room);
        if (found == rooms.end()) {
          return true;
        }
        bucket = &found->second.data;
      }
      if (bucket->Available(clock) >= 1.0) {
        return true;
      }
      const int wait = static_cast<int>(std::ceil(bucket->SecondsUntil(1.0) * 1000.0));
      timeout = std::min(timeout, std::max(wait, 1));
      return false;
    }

    void AcceptAll() {
      for (int i = 0; i < ACCEPTS_PER_UPDATE; ++i) {
        std::uint32_t ip = 0;
        const Net::Handle socket = Net::Accept(listener, ip);
        if (socket == Net::Invalid) {
          return;
        }
        Address *address = AddressOf(ip);
        std::optional<RoomRefusal> refusal;
        if (address == nullptr || connections.size() >= options.maxConnections || pendingCount >= options.maxPending) {
          refusal = RoomRefusal::ServerFull;
        } else if (address->connections >= options.maxConnectionsPerAddress || address->pending >= options.maxPendingPerAddress) {
          refusal = RoomRefusal::AddressBusy;
        } else if (!address->connects.Take(1.0, clock)) {
          refusal = RoomRefusal::RateLimited;
        }
        if (refusal) {
          // Sin plaza para atenderla: un intento de avisar, que en una conexión recién hecha siempre cabe, y se cierra.
          Network::RefusedMessage refused;
          refused.code = *refusal;
          refused.reason = std::string(Network::RefusalText(*refusal));
          const std::string bytes = Network::Encode(refused);
          std::size_t sent = 0;
          (void)Net::Send(socket, bytes.data(), bytes.size(), sent);
          Net::ShutdownWrite(socket);
          Net::Close(socket);
          ++counters.refused;
          Log("refused " + std::string(RefusalName(*refusal)) + " " + Tag(ip) + " at accept");
          continue;
        }
        Net::Tune(socket, 0);
        Connection connection;
        connection.serial = nextSerial++;
        connection.socket = socket;
        connection.address = ip;
        connection.since = connection.lastReceived = connection.lastSent = connection.lastRequest = clock;
        connection.pendingCounted = true;
        ++pendingCount;
        ++address->connections;
        ++address->pending;
        connections.emplace(connection.serial, std::move(connection));
      }
    }

    // --- Plazos ---

    void Timers(Connection &connection) {
      if (connection.dead) {
        return;
      }
      if (connection.phase == Phase::Closing) {
        if (clock - connection.closingSince > options.lingerSeconds) {
          Kill(connection);
        }
        return;
      }
      if (connection.partialSince >= 0.0 && clock - connection.partialSince > options.partialSeconds) {
        Refuse(connection, RoomRefusal::TimedOut);
        return;
      }
      switch (connection.phase) {
        case Phase::Pending:
          if (clock - connection.since > options.helloSeconds) {
            Refuse(connection, RoomRefusal::TimedOut);
          }
          return;
        case Phase::OwnerWaiting:
        case Phase::GuestWaiting:
          if (clock - connection.since > options.requestSeconds) {
            Refuse(connection, RoomRefusal::TimedOut);
          }
          return;
        case Phase::Browser:
          if (clock - connection.lastRequest > options.browserIdleSeconds) {
            Linger(connection); // una lista olvidada se cierra sin aviso
          }
          return;
        case Phase::Owner:
        case Phase::Guest:
          if (clock - connection.lastReceived > options.deadSeconds) {
            Finish(connection, Cause::Silent);
            return;
          }
          if (clock - connection.lastSent >= options.heartbeatSeconds) {
            Network::PingMessage ping;
            ping.nonce = ++connection.nonce;
            Send(connection, Network::Encode(ping));
          }
          return;
        case Phase::Closing:
          return;
      }
    }

    void Sweep() {
      for (auto it = connections.begin(); it != connections.end();) {
        if (!it->second.dead) {
          ++it;
          continue;
        }
        if (const auto address = addresses.find(it->second.address); address != addresses.end() && address->second.connections > 0) {
          --address->second.connections;
        }
        it = connections.erase(it);
      }
    }

    void Periodic() {
      CheckMonth();
      if (options.statsSeconds > 0.f && clock - lastStats >= options.statsSeconds) {
        StatsLine();
      }
      if (clock - lastUsageSave >= USAGE_SAVE_SECONDS) {
        SaveUsage();
      }
      if (clock - lastCleanup >= CLEANUP_SECONDS) {
        lastCleanup = clock;
        CleanupAddresses(false);
      }
    }

    // Las opciones que no dejarían funcionar al servidor: el motivo, o vacío si valen.
    std::string Check() const {
      if (options.games.empty()) {
        return "at least one game tag is required (--game)";
      }
      for (const std::string &game : options.games) {
        if (!Network::IsGameTag(game)) {
          return "invalid game tag: " + Quoted(game);
        }
      }
      if (options.maxGuestsPerRoom < 1 || options.maxGuestsPerRoom > MAX_GUEST_SLOTS) {
        return "max guests per room must be between 1 and " + std::to_string(MAX_GUEST_SLOTS);
      }
      if (options.maxRooms < 1 || options.maxConnections < 2 || options.maxPending < 1 || options.maxConnectionsPerAddress < 1 || options.maxPendingPerAddress < 1 ||
          options.maxRoomsPerAddress < 1) {
        return "room and connection limits must be at least 1";
      }
      if (options.helloFrameBytes < 64 || options.controlFrameBytes < 256 || options.ownerFrameBytes < 1024 || options.guestFrameBytes < 256) {
        return "frame limits are too small";
      }
      if (options.guestQueueBytes < options.ownerFrameBytes || options.ownerQueueBytes < options.guestFrameBytes || options.browserQueueBytes < 4096) {
        return "each queue must hold at least the largest frame it receives";
      }
      if (options.roomBytesPerSecond <= 0.0 || options.guestBytesPerSecond <= 0.0 || options.egressBytesPerSecond <= 0.0 || options.listsPerSecond <= 0.0 ||
          options.addressListsPerSecond <= 0.0 || options.publishesPerMinute <= 0.0 || options.joinsPerMinute <= 0.0 || options.connectsPerMinute <= 0.0 ||
          options.updatesPerSecond <= 0.0 || options.monthlyEgressBytes < 0.0) {
        return "rates must be positive";
      }
      if (options.roomBurstBytes < 1.0 || options.guestBurstBytes < 1.0 || options.listBurst < 1.0 || options.addressListBurst < 1.0 || options.updateBurst < 1.0) {
        return "bursts must be at least 1";
      }
      if (options.helloSeconds <= 0.f || options.requestSeconds <= 0.f || options.partialSeconds <= 0.f || options.browserIdleSeconds <= 0.f ||
          options.heartbeatSeconds <= 0.f || options.deadSeconds <= options.heartbeatSeconds || options.lingerSeconds < 0.f) {
        return "timeouts must be positive and the dead time longer than the heartbeat";
      }
      return {};
    }
  };

  Server::Server(Options options, std::function<double()> now, std::function<std::int64_t()> utcNow) : state_(std::make_unique<State>()) {
    state_->options = std::move(options);
    state_->now = now ? std::move(now) : std::function<double()>(&System::MonotonicSeconds);
    state_->utcNow = utcNow ? std::move(utcNow) : std::function<std::int64_t()>(&System::UnixSeconds);
  }

  Server::~Server() {
    State &state = *state_;
    for (auto &[serial, connection] : state.connections) {
      if (!connection.dead) {
        Net::Close(connection.socket);
      }
    }
    state.connections.clear();
    if (state.running) {
      state.SaveUsage();
      Net::Close(state.listener);
    }
  }

  bool Server::Start() {
    State &state = *state_;
    if (state.running) {
      return true;
    }
    state.error = state.Check();
    if (!state.error.empty()) {
      return false;
    }
    const auto bind = Net::ParseIpv4(state.options.bindAddress);
    if (!bind) {
      state.error = "invalid IPv4 bind address: " + Quoted(state.options.bindAddress);
      return false;
    }
    state.listener = Net::Listen(*bind, state.options.port, LISTEN_BACKLOG, state.error);
    if (state.listener == Net::Invalid) {
      return false;
    }
    state.port = Net::LocalPort(state.listener);
    state.clock = state.now();
    state.windowSecond = static_cast<std::int64_t>(std::floor(state.clock));
    state.lastStats = state.lastUsageSave = state.lastCleanup = state.clock;
    state.CheckMonth();
    state.LoadUsage();
    state.running = true;
    std::string games;
    for (const std::string &game : state.options.games) {
      games += (games.empty() ? "" : ",") + game;
    }
    state.Log("listening on " + Net::FormatIpv4(*bind) + ":" + std::to_string(state.port) + " games=" + games + " protocol=" +
              std::to_string(Network::RoomProtocolVersion));
    return true;
  }

  void Server::Update(int waitMilliseconds) {
    State &state = *state_;
    if (!state.running) {
      return;
    }
    state.clock = state.now();
    state.AdvanceWindow();
    int timeout = std::max(waitMilliseconds, 0);
    std::vector<Net::Watch> watches;
    std::vector<std::uint64_t> serials;
    watches.reserve(state.connections.size() + 1);
    Net::Watch listen;
    listen.socket = state.listener;
    listen.read = true;
    watches.push_back(listen);
    for (auto &[serial, connection] : state.connections) {
      if (connection.dead) {
        continue;
      }
      Net::Watch watch;
      watch.socket = connection.socket;
      watch.read = state.WantsRead(connection, timeout);
      watch.write = !connection.out.empty();
      watches.push_back(watch);
      serials.push_back(serial);
    }
    if (Net::Poll(watches, timeout) < 0) {
      state.Log("error: poll failed");
    }
    state.clock = state.now();
    state.AdvanceWindow();
    if (watches.front().readable) {
      state.AcceptAll();
    }
    for (std::size_t i = 0; i < serials.size(); ++i) {
      const Net::Watch &watch = watches[i + 1];
      Connection *connection = state.Find(serials[i]);
      if (connection != nullptr && (watch.readable || watch.broken)) {
        state.Read(*connection);
      }
    }
    state.FlushAll();
    state.ShedQueues();
    for (auto &[serial, connection] : state.connections) {
      state.Timers(connection);
    }
    state.FlushAll();
    state.Sweep();
    state.Periodic();
  }

  void Server::Shutdown(std::string_view reason) {
    State &state = *state_;
    if (!state.running) {
      return;
    }
    state.clock = state.now();
    const std::string text = Network::ReasonText(reason, Network::RefusalText(RoomRefusal::Shutdown));
    for (auto &[serial, connection] : state.connections) {
      if (connection.dead || connection.phase == Phase::Closing) {
        continue;
      }
      if (connection.phase == Phase::Owner) {
        state.EndRoom(connection, text, Cause::Shutdown);
      } else if (connection.phase == Phase::Guest) {
        Network::RoomClosedMessage closed;
        closed.reason = text;
        state.ReleaseGuest(connection, std::string_view(), Cause::Shutdown);
        (void)state.Enqueue(connection, std::make_shared<const std::string>(Network::Encode(closed)));
        state.Linger(connection);
        continue;
      }
      if (connection.phase == Phase::Closing) {
        continue;
      }
      Network::RefusedMessage refused;
      refused.code = RoomRefusal::Shutdown;
      refused.reason = text;
      (void)state.Enqueue(connection, std::make_shared<const std::string>(Network::Encode(refused)));
      state.Linger(connection);
    }
    // Lo que quede se intenta enviar durante lingerSeconds de reloj real; después se corta todo.
    const double deadline = System::MonotonicSeconds() + std::max(0.f, state.options.lingerSeconds);
    while (state.totalQueued > 0 && System::MonotonicSeconds() < deadline) {
      state.FlushAll();
      std::vector<Net::Watch> watches;
      for (auto &[serial, connection] : state.connections) {
        if (!connection.dead && !connection.out.empty()) {
          Net::Watch watch;
          watch.socket = connection.socket;
          watch.write = true;
          watches.push_back(watch);
        }
      }
      if (watches.empty()) {
        break;
      }
      (void)Net::Poll(watches, SHUTDOWN_PASS_MILLISECONDS);
    }
    for (auto &[serial, connection] : state.connections) {
      if (!connection.dead) {
        Net::ShutdownWrite(connection.socket);
        state.Kill(connection);
      }
    }
    state.Sweep();
    state.SaveUsage();
    Net::Close(state.listener);
    state.listener = Net::Invalid;
    state.running = false;
    state.Log("stopped");
  }

  bool Server::Running() const { return state_->running; }

  std::uint16_t Server::Port() const { return state_->port; }

  Stats Server::GetStats() const { return state_->Snapshot(); }

  const std::string &Server::Error() const { return state_->error; }

  std::vector<std::string> Server::TakeLog() { return std::exchange(state_->log, {}); }
} // namespace AeRooms
