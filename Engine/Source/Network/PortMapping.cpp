#include "Network/PortMapping.h"

// Las cabeceras de sockets del sistema van antes que cualquier otra que pueda traer windows.h.
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#endif

#include "Network/LanTransport.h"
#include "NetworkText.h"
#include "Utils/Log.h"

#include <SFML/Network/Dns.hpp>
#include <SFML/Network/IpAddress.hpp>
#include <SFML/Network/SocketSelector.hpp>
#include <SFML/Network/TcpSocket.hpp>
#include <SFML/Network/UdpSocket.hpp>
#include <SFML/System/Time.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace Network {
  namespace {
    using Clock = std::chrono::steady_clock;

    constexpr float SLICE_SECONDS = 0.05f; // cada espera se corta en trozos para atender a Close enseguida
    constexpr std::size_t MAX_RESPONSE = 1024 * 1024; // respuesta HTTP más grande que se acepta del router
    constexpr std::size_t MAX_DATAGRAM = 2048; // respuesta SSDP más grande que se lee
    constexpr float DELETE_SECONDS = 2.f; // plazo máximo para quitar el puerto al cerrar
    constexpr float RESEND_SECONDS = 1.f; // si nadie respondió, la búsqueda se repite una vez pasado este tiempo
    constexpr std::string_view USER_AGENT = "AwesomeEngine UPnP/1.1"; // sin datos del equipo ni del usuario
    constexpr std::string_view SEARCH_TARGETS[] = {
        "urn:schemas-upnp-org:device:InternetGatewayDevice:1",
        "urn:schemas-upnp-org:service:WANIPConnection:1",
        "urn:schemas-upnp-org:service:WANPPPConnection:1",
    };

    std::string Lower(std::string_view text) {
      std::string lower(text);
      std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      return lower;
    }

    bool EqualsNoCase(std::string_view left, std::string_view right) { return left.size() == right.size() && Lower(left) == Lower(right); }

    bool StartsNoCase(std::string_view text, std::string_view prefix) { return text.size() >= prefix.size() && EqualsNoCase(text.substr(0, prefix.size()), prefix); }

    std::string_view Trim(std::string_view text) {
      const auto first = text.find_first_not_of(" \t\r\n");
      if (first == std::string_view::npos) {
        return {};
      }
      return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
    }

    // Plazo de una operación con la cancelación de Close: ninguna espera dura más de un trozo.
    struct Budget {
      Clock::time_point end;
      const std::atomic<bool> *cancel = nullptr;

      static Budget Of(float seconds, const std::atomic<bool> *cancel) {
        const auto span = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(std::max(seconds, 0.f)));
        return {Clock::now() + span, cancel};
      }
      bool Cancelled() const { return cancel != nullptr && cancel->load(); }
      bool Over() const { return Cancelled() || Clock::now() >= end; }
      sf::Time Slice() const {
        const float left = std::chrono::duration<float>(end - Clock::now()).count();
        return sf::seconds(std::clamp(left, 0.001f, SLICE_SECONDS));
      }
    };

    // URL http://equipo[:puerto]/ruta; https y otros esquemas no los usa un router UPnP.
    struct Url {
      std::string host;
      std::uint16_t port = 80;
      std::string path = "/";

      std::string Authority() const { return host + ":" + std::to_string(port); }
      std::string Text() const { return "http://" + Authority() + path; }
    };

    std::optional<Url> ParseUrl(std::string_view text) {
      text = Trim(text);
      constexpr std::string_view SCHEME = "http://";
      if (!StartsNoCase(text, SCHEME)) {
        return std::nullopt;
      }
      text.remove_prefix(SCHEME.size());
      const std::size_t slash = text.find('/');
      const std::string_view authority = text.substr(0, slash);
      Url url;
      url.path = slash == std::string_view::npos ? "/" : std::string(text.substr(slash));
      const std::size_t colon = authority.rfind(':');
      url.host = std::string(authority.substr(0, colon));
      if (colon != std::string_view::npos) {
        const std::string_view digits = authority.substr(colon + 1);
        unsigned long port = 0;
        if (digits.empty() || digits.size() > 5 || !std::ranges::all_of(digits, [](char c) { return c >= '0' && c <= '9'; }) ||
            (port = std::stoul(std::string(digits))) == 0 || port > 65535) {
          return std::nullopt;
        }
        url.port = static_cast<std::uint16_t>(port);
      }
      if (url.host.empty()) {
        return std::nullopt;
      }
      return url;
    }

    // controlURL absoluta, desde la raíz del equipo o relativa a la carpeta de la base (URLBase o la de la descripción).
    std::optional<Url> ResolveUrl(const Url &base, std::string_view reference) {
      reference = Trim(reference);
      if (StartsNoCase(reference, "http://")) {
        return ParseUrl(reference);
      }
      if (reference.empty()) {
        return std::nullopt;
      }
      Url url = base;
      if (reference.front() == '/') {
        url.path = std::string(reference);
      } else {
        url.path = base.path.substr(0, base.path.rfind('/') + 1) + std::string(reference);
      }
      return url;
    }

    std::string EscapeXml(std::string_view text) {
      std::string escaped;
      for (const char c : text) {
        switch (c) {
        case '&':
          escaped += "&amp;";
          break;
        case '<':
          escaped += "&lt;";
          break;
        case '>':
          escaped += "&gt;";
          break;
        case '"':
          escaped += "&quot;";
          break;
        case '\'':
          escaped += "&apos;";
          break;
        default:
          escaped += c;
        }
      }
      return escaped;
    }

    std::string UnescapeXml(std::string_view text) {
      static const std::pair<std::string_view, char> ENTITIES[] = {{"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&apos;", '\''}};
      std::string plain;
      for (std::size_t at = 0; at < text.size();) {
        bool replaced = false;
        if (text[at] == '&') {
          for (const auto &[entity, character] : ENTITIES) {
            if (text.substr(at, entity.size()) == entity) {
              plain += character;
              at += entity.size();
              replaced = true;
              break;
            }
          }
        }
        if (!replaced) {
          plain += text[at++];
        }
      }
      return plain;
    }

    // Nombre local de una etiqueta: sin prefijo de espacio de nombres.
    std::string_view LocalName(std::string_view tag) {
      const std::size_t colon = tag.rfind(':');
      return colon == std::string_view::npos ? tag : tag.substr(colon + 1);
    }

    // Contenido de cada elemento name (sin distinguir mayúsculas ni prefijo); los elementos con ese nombre no se anidan en UPnP.
    std::vector<std::string_view> Elements(std::string_view xml, std::string_view name) {
      std::vector<std::string_view> found;
      std::size_t at = 0;
      while ((at = xml.find('<', at)) != std::string_view::npos) {
        const std::size_t nameStart = at + 1;
        if (nameStart >= xml.size() || xml[nameStart] == '/' || xml[nameStart] == '?' || xml[nameStart] == '!') {
          at = nameStart;
          continue;
        }
        const std::size_t nameEnd = xml.find_first_of(" \t\r\n/>", nameStart);
        if (nameEnd == std::string_view::npos) {
          break;
        }
        const std::size_t close = xml.find('>', nameEnd);
        if (close == std::string_view::npos) {
          break;
        }
        if (!EqualsNoCase(LocalName(xml.substr(nameStart, nameEnd - nameStart)), name)) {
          at = nameEnd;
          continue;
        }
        if (xml[close - 1] == '/') {
          found.emplace_back(); // <name/>: vacío
          at = close + 1;
          continue;
        }
        const std::size_t contentStart = close + 1;
        std::size_t search = contentStart;
        bool closed = false;
        while (!closed) {
          const std::size_t end = xml.find("</", search);
          if (end == std::string_view::npos) {
            return found; // sin cierre: el resto no es XML bien formado
          }
          const std::size_t endName = end + 2;
          const std::size_t endNameEnd = xml.find_first_of(" \t\r\n>", endName);
          if (endNameEnd == std::string_view::npos) {
            return found;
          }
          if (EqualsNoCase(LocalName(xml.substr(endName, endNameEnd - endName)), name)) {
            found.push_back(xml.substr(contentStart, end - contentStart));
            at = endNameEnd;
            closed = true;
          } else {
            search = endName;
          }
        }
      }
      return found;
    }

    std::optional<std::string> ChildText(std::string_view xml, std::string_view name) {
      const auto elements = Elements(xml, name);
      if (elements.empty()) {
        return std::nullopt;
      }
      return UnescapeXml(Trim(elements.front()));
    }

    struct HttpResponse {
      int status = 0;
      std::map<std::string, std::string> headers; // nombres en minúsculas
      std::string body;
    };

    enum class Parsed { Incomplete, Done, Invalid };

    // Cuerpo troceado (chunked): tamaños en hexadecimal y el trozo vacío al final.
    Parsed Dechunk(std::string_view body, std::string &out) {
      std::size_t at = 0;
      while (true) {
        const std::size_t lineEnd = body.find('\n', at);
        if (lineEnd == std::string_view::npos) {
          return Parsed::Incomplete;
        }
        std::string_view sizeText = Trim(body.substr(at, lineEnd - at));
        sizeText = Trim(sizeText.substr(0, sizeText.find(';'))); // las extensiones del trozo no interesan
        if (sizeText.empty() || sizeText.size() > 8 || !std::ranges::all_of(sizeText, [](unsigned char c) { return std::isxdigit(c) != 0; })) {
          return Parsed::Invalid;
        }
        const std::size_t size = std::stoul(std::string(sizeText), nullptr, 16);
        at = lineEnd + 1;
        if (size == 0) {
          return Parsed::Done; // los trailers que puedan seguir no interesan
        }
        if (size > MAX_RESPONSE || out.size() + size > MAX_RESPONSE) {
          return Parsed::Invalid;
        }
        if (body.size() < at + size + 1) {
          return Parsed::Incomplete;
        }
        out.append(body.substr(at, size));
        at += size;
        if (body.substr(at, 2) == "\r\n") {
          at += 2;
        } else if (body[at] == '\n') {
          at += 1;
        } else if (body.size() - at < 2) {
          return Parsed::Incomplete;
        } else {
          return Parsed::Invalid;
        }
      }
    }

    // Respuesta HTTP/1.x; closed: el router ya cerró, así que lo recibido es todo lo que hay.
    Parsed ParseHttp(std::string_view raw, bool closed, HttpResponse &out) {
      std::size_t headEnd = raw.find("\r\n\r\n");
      std::size_t bodyStart = headEnd == std::string_view::npos ? std::string_view::npos : headEnd + 4;
      if (headEnd == std::string_view::npos && (headEnd = raw.find("\n\n")) != std::string_view::npos) {
        bodyStart = headEnd + 2;
      }
      if (headEnd == std::string_view::npos) {
        return closed ? Parsed::Invalid : Parsed::Incomplete;
      }
      const std::string_view head = raw.substr(0, headEnd);
      const std::size_t firstLineEnd = head.find('\n');
      const std::string_view statusLine = Trim(head.substr(0, firstLineEnd));
      if (!StartsNoCase(statusLine, "HTTP/") || statusLine.find(' ') == std::string_view::npos) {
        return Parsed::Invalid;
      }
      const std::string_view code = Trim(statusLine.substr(statusLine.find(' ') + 1)).substr(0, 3);
      if (code.size() != 3 || !std::ranges::all_of(code, [](char c) { return c >= '0' && c <= '9'; })) {
        return Parsed::Invalid;
      }
      HttpResponse response;
      response.status = std::stoi(std::string(code));
      std::size_t at = firstLineEnd == std::string_view::npos ? head.size() : firstLineEnd + 1;
      while (at < head.size()) {
        const std::size_t lineEnd = std::min(head.find('\n', at), head.size());
        const std::string_view line = head.substr(at, lineEnd - at);
        const std::size_t colon = line.find(':');
        if (colon != std::string_view::npos) {
          response.headers[Lower(Trim(line.substr(0, colon)))] = std::string(Trim(line.substr(colon + 1)));
        }
        at = lineEnd + 1;
      }
      const std::string_view body = raw.substr(bodyStart);
      const auto header = [&response](const std::string &name) {
        const auto found = response.headers.find(name);
        return found == response.headers.end() ? std::string() : Lower(found->second);
      };
      if (header("transfer-encoding").find("chunked") != std::string::npos) {
        const Parsed parsed = Dechunk(body, response.body);
        if (parsed != Parsed::Done) {
          return parsed == Parsed::Incomplete && closed ? Parsed::Invalid : parsed;
        }
      } else if (const std::string length = header("content-length"); !length.empty()) {
        if (length.size() > 9 || !std::ranges::all_of(length, [](char c) { return c >= '0' && c <= '9'; })) {
          return Parsed::Invalid;
        }
        const std::size_t size = std::stoul(length);
        if (body.size() < size) {
          return closed ? Parsed::Invalid : Parsed::Incomplete;
        }
        response.body = std::string(body.substr(0, size));
      } else if (!closed) {
        return Parsed::Incomplete; // sin longitud, el cuerpo acaba cuando el router cierra
      } else {
        response.body = std::string(body);
      }
      out = std::move(response);
      return Parsed::Done;
    }

    std::optional<sf::IpAddress> Resolve(const std::string &host) {
      if (const auto address = sf::IpAddress::fromString(host); address && address->isV4()) {
        return address;
      }
      if (const auto addresses = sf::Dns::resolve(sf::String(host))) {
        for (const sf::IpAddress &address : *addresses) {
          if (address.isV4()) {
            return address;
          }
        }
      }
      return std::nullopt;
    }

    // Una petición HTTP completa: conecta, envía y lee hasta tener la respuesta entera, sin pasar del plazo.
    std::optional<HttpResponse> Exchange(const Url &url, std::string_view request, const Budget &budget) {
      const auto address = Resolve(url.host);
      if (!address || budget.Over()) {
        return std::nullopt;
      }
      sf::TcpSocket socket;
      socket.setBlocking(false);
      sf::SocketSelector selector;
      auto result = socket.connect(*address, url.port);
      if (result == sf::Socket::Status::NotReady) {
        if (!selector.add(socket, sf::SocketSelector::Send)) {
          return std::nullopt;
        }
        while (!(selector.wait(budget.Slice()) && selector.isReady(socket, sf::SocketSelector::Send))) {
          if (budget.Over()) {
            return std::nullopt;
          }
        }
        if (!socket.getRemoteAddress()) {
          return std::nullopt; // nadie escucha en ese puerto
        }
        selector.clear();
      } else if (result != sf::Socket::Status::Done) {
        return std::nullopt;
      }
      if (!selector.add(socket, sf::SocketSelector::Send | sf::SocketSelector::Receive)) {
        return std::nullopt;
      }
      std::size_t written = 0;
      while (written < request.size()) {
        std::size_t sent = 0;
        result = socket.send(request.data() + written, request.size() - written, sent);
        written += sent;
        if (result == sf::Socket::Status::Done) {
          break;
        }
        if (result != sf::Socket::Status::Partial && result != sf::Socket::Status::NotReady) {
          return std::nullopt;
        }
        (void)selector.wait(budget.Slice()); // espera a que el sistema admita más
        if (budget.Over()) {
          return std::nullopt;
        }
      }
      std::string raw;
      std::array<char, 16 * 1024> chunk{};
      HttpResponse response;
      while (true) {
        std::size_t received = 0;
        result = socket.receive(chunk.data(), chunk.size(), received);
        if (result == sf::Socket::Status::Done) {
          raw.append(chunk.data(), received);
          if (raw.size() > MAX_RESPONSE) {
            return std::nullopt;
          }
          const Parsed parsed = ParseHttp(raw, false, response);
          if (parsed == Parsed::Done) {
            return response;
          }
          if (parsed == Parsed::Invalid) {
            return std::nullopt;
          }
          continue;
        }
        if (result == sf::Socket::Status::Disconnected) {
          return ParseHttp(raw, true, response) == Parsed::Done ? std::optional<HttpResponse>(std::move(response)) : std::nullopt;
        }
        if (result != sf::Socket::Status::NotReady && result != sf::Socket::Status::Partial) {
          return std::nullopt;
        }
        (void)selector.wait(budget.Slice());
        if (budget.Over()) {
          return std::nullopt;
        }
      }
    }

    std::string Request(std::string_view method, const Url &url, std::string_view extraHeaders, std::string_view body) {
      std::string text = std::string(method) + " " + url.path + " HTTP/1.1\r\n";
      text += "Host: " + url.Authority() + "\r\n";
      text += "User-Agent: " + std::string(USER_AGENT) + "\r\n";
      text += std::string(extraHeaders);
      if (!body.empty()) {
        text += "Content-Length: " + std::to_string(body.size()) + "\r\n";
      }
      text += "Connection: close\r\n\r\n";
      text += body;
      return text;
    }

    // Servicio del router que reenvía puertos y su dirección de control.
    struct Gateway {
      std::string service; // tipo exacto, por ejemplo urn:schemas-upnp-org:service:WANIPConnection:1
      Url control;
    };

    // Resultado de una orden SOAP: correcta, rechazada por el router con su código o sin respuesta.
    struct SoapResult {
      bool ok = false;
      bool answered = false; // el router respondió (aunque fuera con un error)
      int code = 0; // errorCode de UPnP
      std::string description; // errorDescription de UPnP
      std::string body;
    };

    SoapResult Soap(const Gateway &gateway, std::string_view action, std::string_view arguments, const Budget &budget) {
      const std::string body = "<?xml version=\"1.0\"?>\r\n"
                               "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">"
                               "<s:Body><u:" + std::string(action) + " xmlns:u=\"" + gateway.service + "\">" + std::string(arguments) +
                               "</u:" + std::string(action) + "></s:Body></s:Envelope>\r\n";
      const std::string headers = "Content-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"" + gateway.service + "#" + std::string(action) + "\"\r\n";
      SoapResult result;
      const auto response = Exchange(gateway.control, Request("POST", gateway.control, headers, body), budget);
      if (!response) {
        return result;
      }
      result.answered = true;
      result.body = response->body;
      result.ok = response->status == 200;
      if (!result.ok) {
        const auto code = ChildText(response->body, "errorCode");
        result.code = code && !code->empty() && code->size() < 6 && std::ranges::all_of(*code, [](char c) { return c >= '0' && c <= '9'; }) ? std::stoi(*code) : response->status;
        result.description = ChildText(response->body, "errorDescription").value_or("");
      }
      return result;
    }

    std::string MappingArguments(std::uint16_t port) {
      return "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + std::to_string(port) + "</NewExternalPort><NewProtocol>TCP</NewProtocol>";
    }

    // Por qué el router no abrió el puerto, en palabras del jugador.
    std::string Refusal(std::uint16_t port, const SoapResult &result) {
      std::string why;
      switch (result.code) {
      case 718:
        why = "ya está asignado a otro equipo de la red";
        break;
      case 606:
      case 401:
        why = "el router no lo permite (revisa su opción UPnP)";
        break;
      case 725:
        why = "el router solo admite reglas permanentes";
        break;
      case 728:
        why = "el router no admite más puertos abiertos";
        break;
      default:
        why = result.description.empty() ? "el router lo rechazó" : "el router lo rechazó (" + result.description + ")";
      }
      return "El router no abrió el puerto " + std::to_string(port) + ": " + why + " [UPnP " + std::to_string(result.code) + "]";
    }

    // Respuesta SSDP a la búsqueda: la LOCATION de la descripción del equipo.
    std::optional<std::string> LocationOf(std::string_view datagram) {
      const std::size_t firstLineEnd = datagram.find('\n');
      const std::string_view statusLine = Trim(datagram.substr(0, firstLineEnd));
      if (!StartsNoCase(statusLine, "HTTP/1.") || statusLine.find(" 200") == std::string_view::npos || firstLineEnd == std::string_view::npos) {
        return std::nullopt;
      }
      std::size_t at = firstLineEnd + 1;
      while (at < datagram.size()) {
        const std::size_t lineEnd = std::min(datagram.find('\n', at), datagram.size());
        const std::string_view line = datagram.substr(at, lineEnd - at);
        const std::size_t colon = line.find(':');
        if (colon != std::string_view::npos && EqualsNoCase(Trim(line.substr(0, colon)), "location")) {
          return std::string(Trim(line.substr(colon + 1)));
        }
        at = lineEnd + 1;
      }
      return std::nullopt;
    }

    // Socket UDP de la búsqueda: SFML 3 protege el descriptor del sistema y aquí hace falta para elegir la tarjeta.
    class SearchSocket : public sf::UdpSocket {
    public:
      using sf::UdpSocket::getNativeHandle;
    };

    // Envía los avisos de multidifusión por la tarjeta de la red local, no por la que elija el sistema (VPN, máquinas virtuales).
    void UseInterface(SearchSocket &socket, const std::array<std::uint8_t, 4> &local) {
      in_addr address{};
      address.s_addr = htonl((std::uint32_t(local[0]) << 24) | (std::uint32_t(local[1]) << 16) | (std::uint32_t(local[2]) << 8) | local[3]);
      (void)setsockopt(socket.getNativeHandle(), IPPROTO_IP, IP_MULTICAST_IF, reinterpret_cast<const char *>(&address), sizeof address);
    }

    // Estado que comparten PortMapping y su hilo; todo se lee y se escribe con el cerrojo, salvo cancel, que es atómico.
    struct Mapping {
      mutable std::mutex mutex;
      PortMapping::State state = PortMapping::State::Idle;
      std::string external;
      std::string detail;
      std::atomic<bool> cancel{false};
      std::optional<Gateway> mapped; // dónde quitar el puerto: solo si el router confirmó que lo abrió
      std::uint16_t port = 0;
      float timeout = 3.f;

      void Set(PortMapping::State next, std::string text) {
        const std::lock_guard guard(mutex);
        state = next;
        detail = std::move(text);
      }
    };

    struct Attempt {
      bool done = false; // el puerto quedó abierto
      std::string problem; // por qué falló este router
    };

    // Un router encontrado: su descripción, el servicio de conexión, el puerto y la IP pública.
    Attempt TryGateway(Mapping &shared, const std::string &location, std::uint16_t port, const std::string &description, const std::string &local,
                       const PortMappingOptions &options) {
      Attempt attempt;
      const auto where = ParseUrl(location);
      if (!where) {
        attempt.problem = "El router anunció una dirección que no se entiende";
        return attempt;
      }
      const auto page = Exchange(*where, Request("GET", *where, "", ""), Budget::Of(options.timeoutSeconds, &shared.cancel));
      if (!page || page->status != 200) {
        attempt.problem = "El router no envió su descripción";
        return attempt;
      }
      Url base = *where;
      if (const auto declared = ChildText(page->body, "URLBase"); declared && !declared->empty()) {
        if (const auto parsed = ParseUrl(*declared)) {
          base = *parsed; // UPnP 1.0: las direcciones relativas cuelgan de URLBase
        }
      }
      std::optional<Gateway> gateway;
      for (const std::string_view service : Elements(page->body, "service")) {
        const std::string type = ChildText(service, "serviceType").value_or("");
        const std::string control = ChildText(service, "controlURL").value_or("");
        const std::string lower = Lower(type);
        const bool ip = lower.find("service:wanipconnection:") != std::string::npos;
        const bool ppp = lower.find("service:wanpppconnection:") != std::string::npos;
        if (!ip && !ppp) {
          continue;
        }
        const auto url = ResolveUrl(base, control);
        if (!url) {
          continue;
        }
        if (!gateway || (ip && Lower(gateway->service).find("wanpppconnection") != std::string::npos)) {
          gateway = Gateway{type, *url}; // se prefiere WANIPConnection si hay los dos
        }
      }
      if (!gateway) {
        attempt.problem = "El router responde pero no permite abrir puertos por UPnP";
        return attempt;
      }
      shared.Set(PortMapping::State::Working, "Abriendo el puerto " + std::to_string(port) + " en el router…");
      const std::string arguments = MappingArguments(port) + "<NewInternalPort>" + std::to_string(port) + "</NewInternalPort><NewInternalClient>" + local +
                                    "</NewInternalClient><NewEnabled>1</NewEnabled><NewPortMappingDescription>" + EscapeXml(description) +
                                    "</NewPortMappingDescription><NewLeaseDuration>0</NewLeaseDuration>";
      const SoapResult added = Soap(*gateway, "AddPortMapping", arguments, Budget::Of(options.timeoutSeconds, &shared.cancel));
      if (!added.ok) {
        attempt.problem = added.answered ? Refusal(port, added) : "El router no respondió a tiempo";
        return attempt;
      }
      {
        const std::lock_guard guard(shared.mutex);
        shared.mapped = gateway; // desde aquí Close sabe que hay que quitarlo
      }
      const SoapResult address = Soap(*gateway, "GetExternalIPAddress", "", Budget::Of(options.timeoutSeconds, &shared.cancel));
      std::string external = address.ok ? ChildText(address.body, "NewExternalIPAddress").value_or("") : "";
      if (!Text::ParseIpv4(external)) {
        external.clear();
      }
      std::string detail = "Puerto " + std::to_string(port) + " abierto en el router";
      if (external.empty()) {
        detail += "; el router no dio su dirección pública";
      } else if (IsPrivateAddress(external)) {
        detail += ", pero su dirección (" + external + ") no es pública: hay otro router o CGNAT delante y por internet no se podrá entrar";
      } else {
        detail += " (dirección pública " + external + ")";
      }
      {
        const std::lock_guard guard(shared.mutex);
        shared.external = external;
        shared.state = PortMapping::State::Open;
        shared.detail = detail;
      }
      LOG_INFO("UPnP: port {} mapped to {} via {}", port, local, gateway->control.Text());
      attempt.done = true;
      return attempt;
    }

    // Hilo de Open: busca routers por SSDP y prueba cada uno hasta abrir el puerto, sin pasar de los plazos.
    void Run(Mapping &shared, std::uint16_t port, std::string description, PortMappingOptions options) {
      const auto localBytes = Text::ParseIpv4(options.localAddress.empty() ? LocalAddress() : options.localAddress);
      if (!localBytes) {
        shared.Set(PortMapping::State::Failed, "Este equipo no tiene una red local con la que abrir el puerto");
        return;
      }
      const std::string local = Text::FormatIpv4(*localBytes); // escrita como la espera el router, sin ceros a la izquierda
      const auto ssdp = sf::IpAddress::fromString(options.ssdpAddress);
      if (!ssdp || !ssdp->isV4() || options.ssdpPort == 0) {
        shared.Set(PortMapping::State::Failed, "La dirección de búsqueda del router no es válida");
        return;
      }
      SearchSocket socket;
      socket.setBlocking(false);
      if (socket.bind(sf::Socket::AnyPort, sf::IpAddress((*localBytes)[0], (*localBytes)[1], (*localBytes)[2], (*localBytes)[3])) != sf::Socket::Status::Done) {
        shared.Set(PortMapping::State::Failed, "No se pudo buscar el router desde " + local);
        return;
      }
      if ((ssdp->toInteger() >> 28) == 0xE) {
        UseInterface(socket, *localBytes); // 224.0.0.0/4: multidifusión
      }
      const auto search = [&] {
        for (const std::string_view target : SEARCH_TARGETS) {
          const std::string message = "M-SEARCH * HTTP/1.1\r\nHOST: " + options.ssdpAddress + ":" + std::to_string(options.ssdpPort) +
                                      "\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\nST: " + std::string(target) + "\r\n\r\n";
          (void)socket.send(message.data(), message.size(), *ssdp, options.ssdpPort);
        }
      };
      search();
      sf::SocketSelector selector;
      (void)selector.add(socket, sf::SocketSelector::Receive);
      const Budget discovery = Budget::Of(options.timeoutSeconds, &shared.cancel);
      const auto started = Clock::now();
      bool resent = false;
      bool answered = false; // algún router respondió a la búsqueda
      std::string problem;
      std::set<std::string> tried;
      std::array<char, MAX_DATAGRAM> buffer{};
      while (!discovery.Over()) {
        if (!answered && !resent && std::chrono::duration<float>(Clock::now() - started).count() >= RESEND_SECONDS) {
          search(); // UDP puede perderse: una segunda búsqueda antes de rendirse
          resent = true;
        }
        if (!selector.wait(discovery.Slice())) {
          continue;
        }
        std::size_t received = 0;
        std::optional<sf::IpAddress> sender;
        unsigned short senderPort = 0;
        if (socket.receive(buffer.data(), buffer.size(), received, sender, senderPort) != sf::Socket::Status::Done) {
          continue; // en Windows un puerto cerrado devuelve un error suelto (ICMP): se sigue esperando
        }
        const auto location = LocationOf(std::string_view(buffer.data(), received));
        if (!location || !tried.insert(*location).second) {
          continue;
        }
        answered = true;
        const Attempt attempt = TryGateway(shared, *location, port, description, local, options);
        if (attempt.done) {
          return;
        }
        problem = attempt.problem;
      }
      if (shared.cancel.load()) {
        return; // lo pidió Close: no es un fallo
      }
      if (problem.empty()) {
        problem = "No se encontró un router con UPnP. Actívalo en el router o abre a mano el puerto " + std::to_string(port) + " (TCP) hacia " + local;
      }
      LOG_WARNING("UPnP: port {} not mapped ({})", port, problem);
      shared.Set(PortMapping::State::Failed, problem);
    }
  } // namespace

  // El estado compartido es el de Mapping: así las funciones del hilo, fuera de la clase, lo usan sin nombrar un tipo privado.
  struct PortMapping::Shared : Mapping {};

  PortMapping::PortMapping() : shared_(std::make_shared<Shared>()) {}

  PortMapping::~PortMapping() { Close(); }

  void PortMapping::Open(std::uint16_t port, std::string description, Options options) {
    Close();
    if (port == 0) {
      shared_->Set(State::Failed, "Falta el puerto que hay que abrir");
      return;
    }
    {
      const std::lock_guard guard(shared_->mutex);
      shared_->state = State::Working;
      shared_->detail = "Buscando el router…";
      shared_->external.clear();
      shared_->port = port;
      shared_->timeout = options.timeoutSeconds;
    }
    worker_ = std::thread([shared = shared_, port, description = std::move(description), options = std::move(options)]() mutable {
      Run(*shared, port, std::move(description), std::move(options));
    });
  }

  void PortMapping::Close() {
    shared_->cancel = true; // el hilo lo mira en cada trozo de espera
    if (worker_.joinable()) {
      worker_.join();
    }
    std::optional<Gateway> mapped;
    std::uint16_t port = 0;
    float timeout = 0.f;
    {
      const std::lock_guard guard(shared_->mutex);
      mapped = std::exchange(shared_->mapped, std::nullopt);
      port = shared_->port;
      timeout = shared_->timeout;
    }
    if (mapped) {
      const SoapResult removed = Soap(*mapped, "DeletePortMapping", MappingArguments(port), Budget::Of(std::min(timeout, DELETE_SECONDS), nullptr));
      LOG_INFO("UPnP: port {} {}", port, removed.ok ? "removed" : "could not be removed");
    }
    {
      const std::lock_guard guard(shared_->mutex);
      shared_->state = State::Idle;
      shared_->external.clear();
      shared_->detail.clear();
    }
    shared_->cancel = false;
  }

  PortMapping::State PortMapping::GetState() const {
    const std::lock_guard guard(shared_->mutex);
    return shared_->state;
  }

  std::string PortMapping::ExternalAddress() const {
    const std::lock_guard guard(shared_->mutex);
    return shared_->external;
  }

  std::string PortMapping::Detail() const {
    const std::lock_guard guard(shared_->mutex);
    return shared_->detail;
  }

  bool IsPrivateAddress(std::string_view ipv4) {
    const auto bytes = Text::ParseIpv4(ipv4);
    if (!bytes) {
      return false;
    }
    const unsigned a = (*bytes)[0];
    const unsigned b = (*bytes)[1];
    return a == 10 || (a == 172 && b >= 16 && b <= 31) || (a == 192 && b == 168) || (a == 100 && b >= 64 && b <= 127) || a == 127 ||
           (a == 169 && b == 254);
  }
} // namespace Network
