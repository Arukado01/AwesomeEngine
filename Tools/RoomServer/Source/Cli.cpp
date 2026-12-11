#include "RoomServer/Server.h"

#include "RoomServer/Sockets.h"
#include "RoomServer/System.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <string>
#include <vector>

namespace AeRooms {
  namespace {
    constexpr const char *VERSION = "1.0"; // versión de la herramienta; la del protocolo es RoomProtocolVersion
    constexpr std::size_t PROBE_FRAME_BYTES = 64 * 1024; // una página de lista cabe de sobra
    constexpr double MEGABIT = 1e6 / 8.0; // bytes por segundo de un Mbit/s
    constexpr double GIGABYTE = 1e9;

    constexpr const char *USAGE =
        "Usage:\n"
        "  ae-rooms --game TAG [--game TAG ...] [options]   serve until SIGTERM or Ctrl+C\n"
        "  ae-rooms probe HOST[:PORT] --game TAG [--protocol N] [--timeout SECONDS]\n"
        "  ae-rooms --version | --help\n"
        "\n"
        "Options:\n"
        "  --bind IPV4                     listen address (0.0.0.0)\n"
        "  --port N                        TCP port (55033)\n"
        "  --game TAG                      game tag served, repeatable (required)\n"
        "  --max-rooms N                   rooms at once (32)\n"
        "  --max-guests N                  guests per room, owner not counted (3)\n"
        "  --max-connections N             open connections (256)\n"
        "  --per-address-connections N     connections per IPv4 (12)\n"
        "  --per-address-rooms N           rooms per IPv4 (3)\n"
        "  --egress-mbit X                 server output above which new rooms and guests wait (36)\n"
        "  --room-mbit X                   owner-to-guests rate per room (16.8)\n"
        "  --month-gb X                    output per UTC month, 0 = no cap (9000)\n"
        "  --usage-file PATH               keeps the month count across restarts\n"
        "  --stats-seconds N               seconds between stats lines (60)\n"
        "  --log-addresses                 log IPv4 addresses instead of daily hashes\n";

    bool Integer(std::string_view text, std::uint64_t minimum, std::uint64_t maximum, std::uint64_t &value) {
      const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
      return result.ec == std::errc() && result.ptr == text.data() + text.size() && value >= minimum && value <= maximum;
    }

    bool Real(std::string_view text, double minimum, double maximum, double &value) {
      const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
      return result.ec == std::errc() && result.ptr == text.data() + text.size() && value >= minimum && value <= maximum;
    }

    // «HOST[:PUERTO]»: el puerto por defecto si no lo lleva.
    bool Target(std::string_view text, std::string &host, std::uint16_t &port) {
      const std::size_t colon = text.rfind(':');
      host = std::string(text.substr(0, colon));
      port = Network::RoomServerPort;
      if (colon != std::string_view::npos) {
        std::uint64_t value = 0;
        if (!Integer(text.substr(colon + 1), 1, 65535, value)) {
          return false;
        }
        port = static_cast<std::uint16_t>(value);
      }
      return !host.empty();
    }

    // Envía todo esperando a que quepa, como mucho hasta deadline (segundos del reloj monótono).
    bool SendAll(Net::Handle socket, const std::string &bytes, double deadline) {
      std::size_t done = 0;
      while (done < bytes.size()) {
        std::size_t sent = 0;
        const Net::Io io = Net::Send(socket, bytes.data() + done, bytes.size() - done, sent);
        done += sent;
        if (io == Net::Io::Closed || io == Net::Io::Failed) {
          return false;
        }
        if (done < bytes.size()) {
          const double left = deadline - System::MonotonicSeconds();
          if (left <= 0.0) {
            return false;
          }
          std::vector<Net::Watch> watches(1);
          watches[0].socket = socket;
          watches[0].write = true;
          (void)Net::Poll(watches, static_cast<int>(left * 1000.0) + 1);
        }
      }
      return true;
    }

    // La siguiente trama completa, esperando como mucho hasta deadline; vacía si no llega o la conexión se corta.
    std::optional<std::pair<Network::RoomFrame, std::string>> NextFrame(Net::Handle socket, std::string &buffer, double deadline) {
      std::vector<char> chunk(16 * 1024);
      for (;;) {
        const Network::FramePiece piece = Network::CutFrame(buffer, PROBE_FRAME_BYTES);
        if (piece.cut == Network::FrameCut::Complete) {
          std::pair<Network::RoomFrame, std::string> frame(piece.type, std::string(piece.body));
          buffer.erase(0, piece.size);
          return frame;
        }
        if (piece.cut != Network::FrameCut::Incomplete) {
          return std::nullopt;
        }
        const double left = deadline - System::MonotonicSeconds();
        if (left <= 0.0) {
          return std::nullopt;
        }
        std::vector<Net::Watch> watches(1);
        watches[0].socket = socket;
        watches[0].read = true;
        (void)Net::Poll(watches, static_cast<int>(left * 1000.0) + 1);
        std::size_t received = 0;
        const Net::Io io = Net::Receive(socket, chunk.data(), chunk.size(), received);
        if (io == Net::Io::Done) {
          buffer.append(chunk.data(), received);
        } else if (io != Net::Io::WouldBlock) {
          return std::nullopt;
        }
      }
    }

    std::string Refusal(std::string_view body) {
      Network::RefusedMessage refused;
      if (!Network::Decode(body, refused)) {
        return "refused (unreadable reason)";
      }
      return "refused, code " + std::to_string(static_cast<int>(refused.code)) + ": " + refused.reason;
    }

    void PrintLog(const std::vector<std::string> &lines) {
      if (lines.empty()) {
        return;
      }
      const std::int64_t now = System::UnixSeconds();
      const std::int64_t day = now / 86400, second = now % 86400;
      // Fecha civil del día Unix (H. Hinnant), para que cada línea lleve su hora UTC.
      const std::int64_t z = day + 719468, era = (z >= 0 ? z : z - 146096) / 146097, doe = z - era * 146097;
      const std::int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
      const std::int64_t mp = (5 * doy + 2) / 153, dd = doy - (153 * mp + 2) / 5 + 1, mm = mp < 10 ? mp + 3 : mp - 9, yy = yoe + era * 400 + (mm <= 2 ? 1 : 0);
      char stamp[128]; // de sobra para seis números de 64 bits: GCC comprueba el peor caso
      std::snprintf(stamp, sizeof stamp, "%04lld-%02lld-%02lldT%02lld:%02lld:%02lldZ", static_cast<long long>(yy), static_cast<long long>(mm),
                    static_cast<long long>(dd), static_cast<long long>(second / 3600), static_cast<long long>(second / 60 % 60), static_cast<long long>(second % 60));
      for (const std::string &line : lines) {
        std::printf("%s %s\n", stamp, line.c_str());
      }
      std::fflush(stdout); // journald lo recibe en el acto
    }

    int ProbeCommand(std::span<const std::string_view> arguments) {
      if (arguments.empty()) {
        std::fputs(USAGE, stderr);
        return 2;
      }
      Network::GameKey game;
      int timeout = 5000;
      for (std::size_t i = 1; i < arguments.size(); ++i) {
        const std::string_view name = arguments[i];
        if (i + 1 >= arguments.size()) {
          std::fprintf(stderr, "ae-rooms probe: missing value for %.*s\n", static_cast<int>(name.size()), name.data());
          return 2;
        }
        const std::string_view value = arguments[++i];
        std::uint64_t number = 0;
        if (name == "--game" && Network::IsGameTag(value)) {
          game.tag = std::string(value);
        } else if (name == "--protocol" && Integer(value, 0, 0xFFFFFFFFull, number)) {
          game.protocol = static_cast<std::uint32_t>(number);
        } else if (name == "--timeout" && Integer(value, 1, 120, number)) {
          timeout = static_cast<int>(number * 1000);
        } else {
          std::fprintf(stderr, "ae-rooms probe: bad option %.*s %.*s\n", static_cast<int>(name.size()), name.data(), static_cast<int>(value.size()), value.data());
          return 2;
        }
      }
      if (game.tag.empty()) {
        std::fputs("ae-rooms probe: --game TAG is required\n", stderr);
        return 2;
      }
      std::string report;
      const int code = Probe(arguments[0], game, report, timeout);
      std::fputs(report.c_str(), code == 0 ? stdout : stderr);
      return code;
    }
  } // namespace

  std::optional<Options> ParseOptions(std::span<const std::string_view> arguments, std::string &problem) {
    Options options;
    for (std::size_t i = 0; i < arguments.size(); ++i) {
      const std::string_view name = arguments[i];
      if (name == "--log-addresses") {
        options.logAddresses = true;
        continue;
      }
      if (i + 1 >= arguments.size()) {
        problem = name.starts_with("--") ? "missing value for " + std::string(name) : "unknown option: " + std::string(name);
        return std::nullopt;
      }
      const std::string_view value = arguments[++i];
      std::uint64_t number = 0;
      double real = 0.0;
      bool valid = true;
      if (name == "--bind") {
        valid = Net::ParseIpv4(value).has_value();
        options.bindAddress = std::string(value);
      } else if (name == "--port") {
        valid = Integer(value, 0, 65535, number);
        options.port = static_cast<std::uint16_t>(number);
      } else if (name == "--game") {
        valid = Network::IsGameTag(value);
        if (valid && std::find(options.games.begin(), options.games.end(), value) == options.games.end()) {
          options.games.emplace_back(value);
        }
      } else if (name == "--max-rooms") {
        valid = Integer(value, 1, 4096, number);
        options.maxRooms = static_cast<std::size_t>(number);
      } else if (name == "--max-guests") {
        valid = Integer(value, 1, 15, number);
        options.maxGuestsPerRoom = static_cast<std::size_t>(number);
      } else if (name == "--max-connections") {
        valid = Integer(value, 2, 65535, number);
        options.maxConnections = static_cast<std::size_t>(number);
      } else if (name == "--per-address-connections") {
        valid = Integer(value, 1, 65535, number);
        options.maxConnectionsPerAddress = static_cast<std::size_t>(number);
      } else if (name == "--per-address-rooms") {
        valid = Integer(value, 1, 4096, number);
        options.maxRoomsPerAddress = static_cast<std::size_t>(number);
      } else if (name == "--egress-mbit") {
        valid = Real(value, 0.001, 100000.0, real);
        options.egressBytesPerSecond = real * MEGABIT;
      } else if (name == "--room-mbit") {
        valid = Real(value, 0.001, 10000.0, real);
        options.roomBytesPerSecond = real * MEGABIT;
        options.roomBurstBytes = std::max(4.0 * 1024 * 1024, 2.0 * options.roomBytesPerSecond); // dos segundos de ráfaga, nunca menos de 4 MiB
      } else if (name == "--month-gb") {
        valid = Real(value, 0.0, 1e6, real);
        options.monthlyEgressBytes = real * GIGABYTE;
      } else if (name == "--usage-file") {
        valid = !value.empty();
        options.usageFile = std::string(value);
      } else if (name == "--stats-seconds") {
        valid = Integer(value, 1, 86400, number);
        options.statsSeconds = static_cast<float>(number);
      } else {
        problem = "unknown option: " + std::string(name);
        return std::nullopt;
      }
      if (!valid) {
        problem = "invalid value for " + std::string(name) + ": " + std::string(value);
        return std::nullopt;
      }
    }
    if (options.games.empty()) {
      problem = "at least one --game TAG is required";
      return std::nullopt;
    }
    return options;
  }

  int Probe(std::string_view target, const Network::GameKey &game, std::string &report, int timeoutMilliseconds) {
    std::string host;
    std::uint16_t port = 0;
    if (!Target(target, host, port)) {
      report = "error: bad target \"" + std::string(target) + "\" (HOST[:PORT])\n";
      return 2;
    }
    const auto address = Net::Resolve(host);
    if (!address) {
      report = "error: cannot resolve " + host + "\n";
      return 1;
    }
    std::string error;
    const Net::Handle socket = Net::Connect(*address, port, timeoutMilliseconds, error);
    if (socket == Net::Invalid) {
      report = "error: " + error + "\n";
      return 1;
    }
    const double deadline = System::MonotonicSeconds() + timeoutMilliseconds / 1000.0;
    std::string buffer;
    Network::HelloMessage hello;
    hello.role = Network::ClientRole::Browser;
    hello.game = game;
    int code = 0;
    std::optional<std::pair<Network::RoomFrame, std::string>> frame;
    if (!SendAll(socket, Network::Encode(hello), deadline) || !(frame = NextFrame(socket, buffer, deadline))) {
      report = "error: " + Net::FormatIpv4(*address) + ":" + std::to_string(port) + " did not answer as a meeting point\n";
      code = 1;
    } else if (frame->first == Network::RoomFrame::Refused) {
      report = "error: hello " + Refusal(frame->second) + "\n";
      code = 2;
    } else if (Network::WelcomeMessage welcome; frame->first != Network::RoomFrame::Welcome || !Network::Decode(frame->second, welcome)) {
      report = "error: unexpected answer to the hello\n";
      code = 2;
    } else {
      Network::ListMessage list;
      list.query.limit = static_cast<std::uint8_t>(Network::RoomPageMax);
      Network::RoomsMessage rooms;
      if (!SendAll(socket, Network::Encode(list), deadline) || !(frame = NextFrame(socket, buffer, deadline))) {
        report = "error: no answer to the list request\n";
        code = 1;
      } else if (frame->first == Network::RoomFrame::Refused) {
        report = "error: list " + Refusal(frame->second) + "\n";
        code = 2;
      } else if (frame->first != Network::RoomFrame::Rooms || !Network::Decode(frame->second, rooms)) {
        report = "error: unexpected answer to the list request\n";
        code = 2;
      } else {
        const Network::ListPage &page = rooms.page;
        char beat[32]; // «5», no «5.000000»
        std::snprintf(beat, sizeof beat, "%g", static_cast<double>(welcome.terms.heartbeatSeconds));
        report = "ok: " + host + ":" + std::to_string(port) + " serves " + game.tag + "/" + std::to_string(game.protocol) + ": " + std::to_string(page.total) +
                 " listed room(s), " + std::to_string(page.otherVersions) + " with other versions; heartbeat " + beat + " s, " +
                 std::to_string(welcome.terms.maxGuests) + " guests per room\n";
        for (const Network::RoomSummary &room : page.rooms) {
          report += "  " + Network::RoomIdText(room.id) + "  \"" + room.name + "\"  " + std::to_string(room.players) + "/" + std::to_string(room.capacity) + "  " +
                    (room.phase == Network::RoomPhase::Waiting ? "waiting" : "playing") + "  level=\"" + room.level + "\"  mode=\"" + room.mode + "\"\n";
        }
      }
    }
    Net::Close(socket);
    return code;
  }

  int Main(int argc, char **argv) {
    System::PrepareConsole();
    std::vector<std::string_view> arguments;
    for (int i = 1; i < argc; ++i) {
      arguments.emplace_back(argv[i]);
    }
    if (arguments.empty() || arguments[0] == "--help" || arguments[0] == "-h") {
      std::fputs(USAGE, arguments.empty() ? stderr : stdout);
      return arguments.empty() ? 2 : 0;
    }
    if (arguments[0] == "--version") {
      std::printf("ae-rooms %s (room protocol %u)\n", VERSION, static_cast<unsigned>(Network::RoomProtocolVersion));
      return 0;
    }
    if (!Net::Startup()) {
      std::fputs("ae-rooms: the system network could not start\n", stderr);
      return 1;
    }
    if (arguments[0] == "probe") {
      return ProbeCommand(std::span<const std::string_view>(arguments).subspan(1));
    }
    std::string problem;
    std::optional<Options> options = ParseOptions(arguments, problem);
    if (!options) {
      std::fprintf(stderr, "ae-rooms: %s\n\n%s", problem.c_str(), USAGE);
      return 2;
    }
    System::WatchStopSignals();
    Server server(std::move(*options));
    if (!server.Start()) {
      std::fprintf(stderr, "ae-rooms: %s\n", server.Error().c_str());
      return 1;
    }
    PrintLog(server.TakeLog());
    while (!System::StopRequested()) {
      server.Update(250);
      PrintLog(server.TakeLog());
    }
    server.Shutdown(Network::RefusalText(Network::RoomRefusal::Shutdown));
    PrintLog(server.TakeLog());
    return 0;
  }
} // namespace AeRooms
