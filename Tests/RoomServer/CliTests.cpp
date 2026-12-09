// La línea de órdenes de ae-rooms (7C.2): sus opciones y «probe» contra un punto de encuentro de verdad, en 127.0.0.1 y en otro hilo.
#include "Network/RoomProtocol.h"
#include "RoomServer/Server.h"
#include "RoomServer/Sockets.h"
#include "TestSupport.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

using namespace Network;
namespace Net = AeRooms::Net;

namespace {
  std::optional<AeRooms::Options> Parse(std::vector<std::string_view> arguments, std::string &problem) { return AeRooms::ParseOptions(arguments, problem); }

  // Las opciones: los valores por defecto, cada una, y las que no valen con su motivo.
  void TestOptions() {
    std::printf("options\n");
    std::string problem;
    const auto defaults = Parse({"--game", "noTrace"}, problem);
    EXPECT_TRUE(defaults && defaults->games == std::vector<std::string>{"noTrace"} && defaults->port == RoomServerPort && defaults->bindAddress == "0.0.0.0" &&
                defaults->maxRooms == 32 && defaults->maxGuestsPerRoom == 3 && !defaults->logAddresses);
    const auto full = Parse({"--bind", "127.0.0.1", "--port", "6000", "--game", "noTrace", "--game", "Otro", "--game", "noTrace", "--max-rooms", "8", "--max-guests", "2",
                             "--max-connections", "40", "--per-address-connections", "5", "--per-address-rooms", "2", "--egress-mbit", "8", "--room-mbit", "4",
                             "--month-gb", "500", "--usage-file", "uso.txt", "--stats-seconds", "30", "--log-addresses"},
                            problem);
    EXPECT_TRUE(full && full->bindAddress == "127.0.0.1" && full->port == 6000 && full->games == std::vector<std::string>({"noTrace", "Otro"}) && full->maxRooms == 8 &&
                full->maxGuestsPerRoom == 2 && full->maxConnections == 40 && full->maxConnectionsPerAddress == 5 && full->maxRoomsPerAddress == 2 &&
                full->egressBytesPerSecond == 1e6 && full->roomBytesPerSecond == 5e5 && full->roomBurstBytes == 4.0 * 1024 * 1024 && full->monthlyEgressBytes == 5e11 &&
                full->usageFile == "uso.txt" && full->statsSeconds == 30.f && full->logAddresses);
    const std::vector<std::pair<std::vector<std::string_view>, std::string>> bad = {
        {{}, "at least one --game"},
        {{"--port", "70000", "--game", "a"}, "invalid value for --port"},
        {{"--bind", "localhost", "--game", "a"}, "invalid value for --bind"},
        {{"--game", ""}, "invalid value for --game"},
        {{"--game", "a", "--max-guests", "16"}, "invalid value for --max-guests"},
        {{"--game", "a", "--egress-mbit", "0"}, "invalid value for --egress-mbit"},
        {{"--game", "a", "--max-rooms", "2x"}, "invalid value for --max-rooms"},
        {{"--game", "a", "--usage-file"}, "missing value for --usage-file"},
        {{"--game", "a", "--nada", "1"}, "unknown option: --nada"},
        {{"suelto"}, "unknown option: suelto"},
    };
    for (const auto &[arguments, expected] : bad) {
      problem.clear();
      EXPECT_TRUE(!Parse(arguments, problem) && problem.find(expected) != std::string::npos);
      if (problem.find(expected) == std::string::npos) {
        std::printf("  se esperaba \"%s\" y llegó \"%s\"\n", expected.c_str(), problem.c_str());
      }
    }
  }

  // «probe» contra un servidor de verdad en otro hilo: con una sala publicada, sin servidor y con un juego que no sirve.
  void TestProbe() {
    std::printf("probe\n");
    AeRooms::Options options;
    options.bindAddress = "127.0.0.1";
    options.port = 0;
    options.games = {"noTrace"};
    AeRooms::Server server(options);
    EXPECT_TRUE(server.Start());
    const std::uint16_t port = server.Port();
    std::atomic<bool> stop{false};
    std::thread serving([&] {
      while (!stop) {
        server.Update(5); // solo este hilo toca el servidor
      }
    });

    // Un dueño a mano publica una sala; el servidor lo atiende en su hilo.
    std::string error;
    const Net::Handle owner = Net::Connect(Net::Loopback, port, 2000, error);
    EXPECT_TRUE(owner != Net::Invalid);
    HelloMessage hello;
    hello.role = ClientRole::Owner;
    hello.game = {"noTrace", 14};
    PublishMessage publish;
    publish.listing.name = "Sala de prueba";
    publish.listing.capacity = 4;
    publish.listing.level = "Instalación";
    const std::string bytes = Encode(hello) + Encode(publish);
    std::size_t sent = 0;
    for (int i = 0; i < 2000 && sent < bytes.size(); ++i) {
      std::size_t now = 0;
      (void)Net::Send(owner, bytes.data() + sent, bytes.size() - sent, now);
      sent += now;
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    std::string in;
    bool published = false;
    for (int i = 0; i < 3000 && !published; ++i) {
      std::vector<char> chunk(4096);
      std::size_t received = 0;
      if (Net::Receive(owner, chunk.data(), chunk.size(), received) == Net::Io::Done) {
        in.append(chunk.data(), received);
      }
      for (FramePiece piece = CutFrame(in, 4096); piece.cut == FrameCut::Complete; piece = CutFrame(in, 4096)) {
        published = published || piece.type == RoomFrame::Published;
        in.erase(0, piece.size);
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_TRUE(published);

    std::string report;
    EXPECT_TRUE(AeRooms::Probe("127.0.0.1:" + std::to_string(port), {"noTrace", 14}, report) == 0);
    EXPECT_TRUE(report.starts_with("ok: 127.0.0.1:" + std::to_string(port) + " serves noTrace/14: 1 listed room(s), 0 with other versions") &&
                report.find("\"Sala de prueba\"  1/4  waiting  level=\"Instalación\"") != std::string::npos);
    std::printf("%s", report.c_str());
    EXPECT_TRUE(AeRooms::Probe("127.0.0.1:" + std::to_string(port), {"noTrace", 13}, report) == 0 && report.find("0 listed room(s), 1 with other versions") != std::string::npos);
    EXPECT_TRUE(AeRooms::Probe("127.0.0.1:" + std::to_string(port), {"Otro", 1}, report) == 2 && report.find("refused, code 3") != std::string::npos);
    EXPECT_TRUE(AeRooms::Probe("127.0.0.1:" + std::to_string(port) + "x", {"noTrace", 14}, report) == 2);
    Net::Close(owner);
    stop = true;
    serving.join();
    server.Shutdown("fin");
    // Un puerto donde no escucha nadie: falla dentro del plazo, sin colgarse.
    EXPECT_TRUE(AeRooms::Probe("127.0.0.1:" + std::to_string(port), {"noTrace", 14}, report, 1500) == 1 && report.starts_with("error:"));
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
  TestOptions();
  TestProbe();
  return TestSupport::Result();
}
