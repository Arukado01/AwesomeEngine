// Apertura del puerto en el router (7B) contra un router UPnP de mentira en este proceso: SSDP, descripción y SOAP, todo en 127.0.0.1.
// También un router que rechaza, uno sin servicio de conexión y ningún router.
#include "Network/PortMapping.h"
#include "TestSupport.h"

#include <SFML/Network/IpAddress.hpp>
#include <SFML/Network/TcpListener.hpp>
#include <SFML/Network/TcpSocket.hpp>
#include <SFML/Network/UdpSocket.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace {
  using Clock = std::chrono::steady_clock;
  using State = Network::PortMapping::State;

  float Since(Clock::time_point start) { return std::chrono::duration<float>(Clock::now() - start).count(); }

  std::string Lower(std::string text) {
    std::ranges::transform(text, text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
  }

  // Espera a que el hilo de la apertura termine (deja de estar en Working).
  bool Settle(const Network::PortMapping &mapping, float seconds = 10.f) {
    const auto start = Clock::now();
    while (mapping.GetState() == State::Working) {
      if (Since(start) >= seconds) {
        return false;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return true;
  }

  bool Has(const std::string &text, std::string_view part) {
    const bool found = text.find(part) != std::string::npos;
    if (!found) {
      std::fprintf(stderr, "  falta '%.*s' en: %s\n", static_cast<int>(part.size()), part.data(), text.c_str());
    }
    return found;
  }

  std::string Envelope(std::string_view inner) {
    return "<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
           "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body>" +
           std::string(inner) + "</s:Body></s:Envelope>\r\n";
  }

  // Router UPnP de mentira en 127.0.0.1: responde a la búsqueda SSDP y sirve su descripción y las órdenes SOAP.
  class FakeRouter {
  public:
    struct Setup {
      bool urlBase = false; // declara URLBase con carpeta y la controlURL es relativa a ella
      bool chunked = false; // la descripción llega troceada (Transfer-Encoding: chunked)
      bool mixedCase = false; // cabeceras con otras mayúsculas («Location», «content-type»)
      bool ppp = false; // el servicio es WANPPPConnection con una controlURL absoluta
      bool noService = false; // ningún servicio de conexión WAN
      int addError = 0; // código UPnP con el que rechaza AddPortMapping (0: lo acepta)
      std::string external = "203.0.113.7"; // dirección pública que dice tener (TEST-NET-3: nunca se contacta)
    };

    explicit FakeRouter(Setup setup) : setup_(std::move(setup)) {
      ssdp_.setBlocking(false);
      EXPECT_TRUE(ssdp_.bind(sf::Socket::AnyPort, sf::IpAddress::LocalHostV4) == sf::Socket::Status::Done);
      http_.setBlocking(false);
      EXPECT_TRUE(http_.listen(0, sf::IpAddress::LocalHostV4) == sf::Socket::Status::Done);
      thread_ = std::thread([this] { Run(); });
    }

    ~FakeRouter() {
      stop_ = true;
      thread_.join();
    }

    FakeRouter(const FakeRouter &) = delete;
    FakeRouter &operator=(const FakeRouter &) = delete;

    std::uint16_t SsdpPort() const { return ssdp_.getLocalPort(); }

    // "POST <ruta> <acción>" o "GET <ruta>", en orden de llegada.
    std::vector<std::string> Requests() const {
      const std::lock_guard guard(mutex_);
      return requests_;
    }

    bool Saw(std::string_view request) const {
      const auto requests = Requests();
      return std::ranges::find(requests, request) != requests.end();
    }

    std::string Body(std::string_view action) const {
      const std::lock_guard guard(mutex_);
      const auto found = bodies_.find(std::string(action));
      return found == bodies_.end() ? std::string() : found->second;
    }

    std::string FirstSearch() const {
      const std::lock_guard guard(mutex_);
      return firstSearch_;
    }

  private:
    void Run() {
      std::array<char, 2048> buffer{};
      while (!stop_) {
        std::size_t received = 0;
        std::optional<sf::IpAddress> sender;
        unsigned short senderPort = 0;
        if (ssdp_.receive(buffer.data(), buffer.size(), received, sender, senderPort) == sf::Socket::Status::Done && sender) {
          const std::string datagram(buffer.data(), received);
          if (datagram.starts_with("M-SEARCH")) {
            {
              const std::lock_guard guard(mutex_);
              if (firstSearch_.empty()) {
                firstSearch_ = datagram;
              }
            }
            const std::string location = std::string(setup_.mixedCase ? "Location" : "LOCATION") + ": http://127.0.0.1:" + std::to_string(http_.getLocalPort()) + "/desc.xml";
            const std::string reply = "HTTP/1.1 200 OK\r\nCACHE-CONTROL: max-age=120\r\nST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\n"
                                      "USN: uuid:fake-router::urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\nEXT:\r\n" +
                                      location + "\r\n\r\n";
            (void)ssdp_.send(reply.data(), reply.size(), *sender, senderPort);
          }
        }
        sf::TcpSocket client;
        if (http_.accept(client) == sf::Socket::Status::Done) {
          Serve(client);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
    }

    void Serve(sf::TcpSocket &client) {
      client.setBlocking(false);
      std::string raw;
      std::size_t headerEnd = std::string::npos;
      std::size_t length = 0;
      const auto start = Clock::now();
      while (Since(start) < 2.f) {
        std::array<char, 4096> chunk{};
        std::size_t received = 0;
        const auto status = client.receive(chunk.data(), chunk.size(), received);
        if (status == sf::Socket::Status::Done) {
          raw.append(chunk.data(), received);
        } else if (status != sf::Socket::Status::NotReady && status != sf::Socket::Status::Partial) {
          break;
        }
        if (headerEnd == std::string::npos && (headerEnd = raw.find("\r\n\r\n")) != std::string::npos) {
          const std::string head = Lower(raw.substr(0, headerEnd));
          const std::size_t at = head.find("content-length:");
          length = at == std::string::npos ? 0 : std::stoul(head.substr(at + 15));
        }
        if (headerEnd != std::string::npos && raw.size() >= headerEnd + 4 + length) {
          break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
      if (headerEnd == std::string::npos) {
        return;
      }
      const std::string head = raw.substr(0, headerEnd);
      const std::string method = head.substr(0, head.find(' '));
      const std::size_t pathStart = head.find(' ') + 1;
      const std::string path = head.substr(pathStart, head.find(' ', pathStart) - pathStart);
      const std::string body = raw.substr(headerEnd + 4, length);
      std::string response;
      if (method == "GET" && path == "/desc.xml") {
        Record("GET " + path, "", "");
        response = Reply(200, Description(), setup_.chunked);
      } else if (method == "POST") {
        const std::string lowerHead = Lower(head);
        const std::size_t at = lowerHead.find("soapaction:");
        const std::string header = at == std::string::npos ? "" : head.substr(at, head.find("\r\n", at) - at);
        const std::size_t hash = header.find('#');
        std::string action = hash == std::string::npos ? "" : header.substr(hash + 1);
        action.erase(std::ranges::remove(action, '"').begin(), action.end());
        Record("POST " + path + " " + action, action, body);
        response = Soap(action);
      } else {
        response = Reply(404, "", false);
      }
      std::size_t done = 0;
      while (done < response.size() && Since(start) < 4.f) {
        std::size_t sent = 0;
        const auto status = client.send(response.data() + done, response.size() - done, sent);
        done += sent;
        if (status != sf::Socket::Status::Done && status != sf::Socket::Status::Partial && status != sf::Socket::Status::NotReady) {
          break;
        }
        if (status != sf::Socket::Status::Done) {
          std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
      }
      client.disconnect();
    }

    // Las órdenes con puerto se anotan con él: «POST /ctl/IPConn AddPortMapping 40123».
    void Record(const std::string &request, const std::string &action, const std::string &body) {
      const std::lock_guard guard(mutex_);
      const std::size_t at = body.find("<NewExternalPort>");
      const std::size_t end = at == std::string::npos ? std::string::npos : body.find('<', at + 17);
      requests_.push_back(end == std::string::npos ? request : request + " " + body.substr(at + 17, end - at - 17));
      if (!action.empty()) {
        bodies_[action] = body;
      }
    }

    std::string Soap(const std::string &action) const {
      const std::string service = setup_.ppp ? "urn:schemas-upnp-org:service:WANPPPConnection:1" : "urn:schemas-upnp-org:service:WANIPConnection:1";
      if (action == "AddPortMapping" && setup_.addError != 0) {
        return Reply(500, Envelope("<s:Fault><faultcode>s:Client</faultcode><faultstring>UPnPError</faultstring><detail>"
                                   "<UPnPError xmlns=\"urn:schemas-upnp-org:control-1-0\"><errorCode>" +
                                   std::to_string(setup_.addError) + "</errorCode><errorDescription>ConflictInMappingEntry</errorDescription></UPnPError>"
                                   "</detail></s:Fault>"),
                     false);
      }
      if (action == "GetExternalIPAddress") {
        return Reply(200, Envelope("<u:GetExternalIPAddressResponse xmlns:u=\"" + service + "\"><NewExternalIPAddress>" + setup_.external +
                                   "</NewExternalIPAddress></u:GetExternalIPAddressResponse>"),
                     false);
      }
      if (action == "AddPortMapping" || action == "DeletePortMapping") {
        return Reply(200, Envelope("<u:" + action + "Response xmlns:u=\"" + service + "\"></u:" + action + "Response>"), false);
      }
      return Reply(500, Envelope("<s:Fault><detail><UPnPError><errorCode>401</errorCode><errorDescription>Invalid Action</errorDescription></UPnPError></detail></s:Fault>"), false);
    }

    std::string Description() const {
      const std::string port = std::to_string(http_.getLocalPort());
      std::string wan;
      if (setup_.ppp) {
        wan = "<service><serviceType>urn:schemas-upnp-org:service:WANPPPConnection:1</serviceType><serviceId>urn:upnp-org:serviceId:WANPPPConn1</serviceId>"
              "<controlURL>http://127.0.0.1:" + port + "/ppp/control</controlURL><eventSubURL>/evt</eventSubURL><SCPDURL>/ppp.xml</SCPDURL></service>";
      } else if (!setup_.noService) {
        wan = std::string("<service>\n  <serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType>\n") +
              "  <serviceId>urn:upnp-org:serviceId:WANIPConn1</serviceId>\n  <controlURL> " + (setup_.urlBase ? "ctl/IPConn" : "/ctl/IPConn") +
              " </controlURL>\n  <eventSubURL>/evt/IPConn</eventSubURL>\n  <SCPDURL>/WANIPCn.xml</SCPDURL>\n</service>";
      }
      return "<?xml version=\"1.0\"?>\n<root xmlns=\"urn:schemas-upnp-org:device-1-0\">\n<specVersion><major>1</major><minor>0</minor></specVersion>\n" +
             (setup_.urlBase ? "<URLBase>http://127.0.0.1:" + port + "/igd/</URLBase>\n" : std::string()) +
             "<device><deviceType>urn:schemas-upnp-org:device:InternetGatewayDevice:1</deviceType><friendlyName>Router &amp; prueba</friendlyName>\n"
             "<serviceList><service><serviceType>urn:schemas-upnp-org:service:Layer3Forwarding:1</serviceType><controlURL>/ctl/L3F</controlURL></service></serviceList>\n"
             "<deviceList><device><deviceType>urn:schemas-upnp-org:device:WANDevice:1</deviceType><deviceList><device>"
             "<deviceType>urn:schemas-upnp-org:device:WANConnectionDevice:1</deviceType>\n<serviceList>" +
             wan + "</serviceList></device></deviceList></device></deviceList></device></root>\n";
    }

    std::string Reply(int status, const std::string &body, bool chunked) const {
      const std::string line = status == 200 ? "200 OK" : status == 500 ? "500 Internal Server Error" : "404 Not Found";
      std::string text = "HTTP/1.1 " + line + "\r\n" + (setup_.mixedCase ? "content-type" : "Content-Type") + ": text/xml; charset=\"utf-8\"\r\n";
      if (!chunked) {
        return text + (setup_.mixedCase ? "CONTENT-LENGTH: " : "Content-Length: ") + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
      }
      text += "Transfer-Encoding: chunked\r\nConnection: close\r\n\r\n";
      for (std::size_t at = 0; at < body.size(); at += 200) {
        const std::string part = body.substr(at, 200);
        char size[16];
        std::snprintf(size, sizeof size, "%zx", part.size());
        text += std::string(size) + (at == 0 ? ";trozo=1" : "") + "\r\n" + part + "\r\n";
      }
      return text + "0\r\n\r\n";
    }

    Setup setup_;
    sf::UdpSocket ssdp_;
    sf::TcpListener http_;
    std::atomic<bool> stop_{false};
    mutable std::mutex mutex_;
    std::vector<std::string> requests_;
    std::map<std::string, std::string> bodies_;
    std::string firstSearch_;
    std::thread thread_; // el último: arranca con todo lo anterior construido
  };

  Network::PortMappingOptions Towards(const FakeRouter &router, float timeout = 2.f) {
    Network::PortMappingOptions options;
    options.ssdpAddress = "127.0.0.1";
    options.ssdpPort = router.SsdpPort();
    options.timeoutSeconds = timeout;
    options.localAddress = "127.0.0.1";
    return options;
  }

  // Un puerto UDP de 127.0.0.1 en el que nadie escucha.
  std::uint16_t SilentUdpPort() {
    sf::UdpSocket probe;
    EXPECT_TRUE(probe.bind(sf::Socket::AnyPort, sf::IpAddress::LocalHostV4) == sf::Socket::Status::Done);
    const std::uint16_t port = probe.getLocalPort();
    probe.unbind();
    return port;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }

  // 1. Router normal: busca, lee la descripción, abre el puerto con la descripción escapada, da la IP pública y al cerrar lo quita.
  {
    FakeRouter router({});
    Network::PortMapping mapping;
    EXPECT_TRUE(mapping.GetState() == State::Idle);
    mapping.Open(40123, "Prueba <AE> & co", Towards(router));
    EXPECT_TRUE(Settle(mapping));
    EXPECT_TRUE(mapping.GetState() == State::Open && mapping.ExternalAddress() == "203.0.113.7");
    EXPECT_TRUE(Has(mapping.Detail(), "40123") && Has(mapping.Detail(), "203.0.113.7"));
    EXPECT_TRUE(Has(router.FirstSearch(), "MAN: \"ssdp:discover\"") && Has(router.FirstSearch(), "ST: urn:schemas-upnp-org:device:InternetGatewayDevice:1"));
    EXPECT_TRUE(router.Saw("GET /desc.xml") && router.Saw("POST /ctl/IPConn AddPortMapping 40123") && router.Saw("POST /ctl/IPConn GetExternalIPAddress"));
    EXPECT_FALSE(router.Saw("POST /ctl/L3F AddPortMapping 40123")); // el servicio que no es de conexión no se usa
    const std::string added = router.Body("AddPortMapping");
    for (const char *part : {"<NewExternalPort>40123</NewExternalPort>", "<NewProtocol>TCP</NewProtocol>", "<NewInternalPort>40123</NewInternalPort>",
                             "<NewInternalClient>127.0.0.1</NewInternalClient>", "<NewEnabled>1</NewEnabled>",
                             "<NewPortMappingDescription>Prueba &lt;AE&gt; &amp; co</NewPortMappingDescription>"}) {
      EXPECT_TRUE(Has(added, part));
    }
    EXPECT_FALSE(router.Saw("POST /ctl/IPConn DeletePortMapping 40123"));
    mapping.Close();
    EXPECT_TRUE(router.Saw("POST /ctl/IPConn DeletePortMapping 40123") && Has(router.Body("DeletePortMapping"), "<NewProtocol>TCP</NewProtocol>"));
    EXPECT_TRUE(mapping.GetState() == State::Idle && mapping.ExternalAddress().empty() && mapping.Detail().empty());

    // Abrir otro puerto con el primero abierto: se quita el anterior antes de pedir el nuevo.
    mapping.Open(40124, "Prueba", Towards(router));
    EXPECT_TRUE(Settle(mapping) && mapping.GetState() == State::Open);
    mapping.Open(40125, "Prueba", Towards(router));
    EXPECT_TRUE(Settle(mapping) && mapping.GetState() == State::Open);
    const auto requests = router.Requests();
    const auto removed = std::ranges::find(requests, std::string("POST /ctl/IPConn DeletePortMapping 40124"));
    const auto added25 = std::ranges::find(requests, std::string("POST /ctl/IPConn AddPortMapping 40125"));
    EXPECT_TRUE(removed != requests.end() && added25 != requests.end() && removed < added25);
  } // el destructor de mapping quita 40125 antes de que caiga el router

  // 2. URLBase con carpeta y controlURL relativa sin barra, descripción troceada y cabeceras con otras mayúsculas.
  {
    FakeRouter::Setup setup;
    setup.urlBase = true;
    setup.chunked = true;
    setup.mixedCase = true;
    FakeRouter router(setup);
    Network::PortMapping mapping;
    mapping.Open(40130, "Base relativa", Towards(router));
    EXPECT_TRUE(Settle(mapping) && mapping.GetState() == State::Open && mapping.ExternalAddress() == "203.0.113.7");
    EXPECT_TRUE(router.Saw("POST /igd/ctl/IPConn AddPortMapping 40130"));
  }

  // 3. WANPPPConnection con controlURL absoluta y una IP «pública» que es de CGNAT: abre, pero avisa de que por internet no se entra.
  {
    FakeRouter::Setup setup;
    setup.ppp = true;
    setup.external = "100.64.0.9";
    FakeRouter router(setup);
    Network::PortMapping mapping;
    mapping.Open(40140, "PPP", Towards(router));
    EXPECT_TRUE(Settle(mapping) && mapping.GetState() == State::Open && mapping.ExternalAddress() == "100.64.0.9");
    EXPECT_TRUE(Has(mapping.Detail(), "no es pública"));
    EXPECT_TRUE(router.Saw("POST /ppp/control AddPortMapping 40140"));
  }

  // 4. Router que rechaza: Failed con el motivo y su código; como nunca abrió, al cerrar no se le pide quitar nada.
  {
    FakeRouter::Setup setup;
    setup.addError = 718;
    FakeRouter router(setup);
    Network::PortMapping mapping;
    mapping.Open(40150, "Rechazo", Towards(router, 0.5f));
    EXPECT_TRUE(Settle(mapping) && mapping.GetState() == State::Failed);
    EXPECT_TRUE(Has(mapping.Detail(), "718") && Has(mapping.Detail(), "otro equipo") && mapping.ExternalAddress().empty());
    mapping.Close();
    EXPECT_FALSE(router.Saw("POST /ctl/IPConn DeletePortMapping 40150"));
  }

  // 5. Router sin servicio de conexión WAN.
  {
    FakeRouter::Setup setup;
    setup.noService = true;
    FakeRouter router(setup);
    Network::PortMapping mapping;
    mapping.Open(40160, "Sin servicio", Towards(router, 0.5f));
    EXPECT_TRUE(Settle(mapping) && mapping.GetState() == State::Failed && Has(mapping.Detail(), "no permite abrir puertos"));
  }

  // 6. Ningún router: Failed al pasar el plazo, con qué hacer a mano.
  {
    Network::PortMappingOptions options;
    options.ssdpAddress = "127.0.0.1";
    options.ssdpPort = SilentUdpPort();
    options.timeoutSeconds = 0.5f;
    options.localAddress = "127.0.0.1";
    Network::PortMapping mapping;
    const auto start = Clock::now();
    mapping.Open(40170, "Nadie", options);
    EXPECT_TRUE(mapping.GetState() == State::Working); // Open no espera: el hilo hace el trabajo
    EXPECT_TRUE(Settle(mapping) && mapping.GetState() == State::Failed);
    EXPECT_TRUE(Since(start) < 3.f);
    EXPECT_TRUE(Has(mapping.Detail(), "No se encontró un router") && Has(mapping.Detail(), "40170"));
  }

  // 7. Cerrar en plena búsqueda no espera al plazo: el hilo atiende a Close en cuanto acaba su trozo de espera.
  {
    Network::PortMappingOptions options;
    options.ssdpAddress = "127.0.0.1";
    options.ssdpPort = SilentUdpPort();
    options.timeoutSeconds = 5.f;
    options.localAddress = "127.0.0.1";
    const auto start = Clock::now();
    {
      Network::PortMapping mapping;
      mapping.Open(40180, "Corte", options);
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    EXPECT_TRUE(Since(start) < 1.5f);
  }

  // 8. Entradas que no llegan a buscar: puerto 0, este equipo sin IPv4 y una dirección de búsqueda inválida.
  {
    Network::PortMapping mapping;
    mapping.Open(0, "Sin puerto");
    EXPECT_TRUE(mapping.GetState() == State::Failed && !mapping.Detail().empty());
    Network::PortMappingOptions options;
    options.localAddress = "no-es-ip";
    mapping.Open(40190, "Sin red", options);
    EXPECT_TRUE(Settle(mapping) && mapping.GetState() == State::Failed && Has(mapping.Detail(), "red local"));
    options.localAddress = "127.0.0.1";
    options.ssdpAddress = "no-es-ip";
    mapping.Open(40190, "Sin búsqueda", options);
    EXPECT_TRUE(Settle(mapping) && mapping.GetState() == State::Failed);
  }

  // 9. Direcciones privadas: los rangos de la red local, CGNAT, local y de enlace; las demás, no.
  {
    for (const char *privateAddress : {"10.0.0.1", "10.255.255.255", "172.16.0.1", "172.31.255.255", "192.168.1.1", "100.64.0.1", "100.127.255.255",
                                       "127.0.0.1", "169.254.10.20"}) {
      EXPECT_TRUE(Network::IsPrivateAddress(privateAddress));
    }
    for (const char *other : {"172.15.255.255", "172.32.0.1", "192.169.0.1", "100.63.255.255", "100.128.0.1", "8.8.8.8", "203.0.113.7", "169.253.1.1", "",
                              "1.2.3", "256.1.1.1", "router.local"}) {
      EXPECT_FALSE(Network::IsPrivateAddress(other));
    }
  }

  return TestSupport::Result();
}
