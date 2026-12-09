#include "Network/RoomDiscovery.h"

#include "NetworkText.h"
#include "Utils/Log.h"

#include <SFML/Network/IpAddress.hpp>
#include <SFML/Network/UdpSocket.hpp>

#include <algorithm>
#include <array>
#include <optional>
#include <random>

namespace Network {
  namespace {
    constexpr std::string_view MAGIC = "AERM"; // marca de los anuncios de sala del motor
    constexpr unsigned char VERSION = 1; // formato del anuncio
    constexpr unsigned char ALIVE = 0; // la sala sigue abierta
    constexpr unsigned char CLOSED = 1; // la sala se cerró: los buscadores la quitan sin esperar
    constexpr std::size_t GAME_BYTES = 32; // nombre de juego más largo
    constexpr std::size_t NAME_BYTES = 64; // nombre de sala más largo
    constexpr std::size_t FIXED_BYTES = 22; // marca, versión, tipo, instancia, protocolo, puerto, jugadores y plazas
    constexpr std::size_t MAX_DATAGRAM = 512; // un anuncio mayor no es de este formato
    constexpr float INTERVAL = 1.f; // segundos entre anuncios
    constexpr float FORGET = 3.f; // segundos sin anuncio tras los que se olvida una sala
    constexpr std::size_t DATAGRAMS_PER_UPDATE = 64; // lecturas por Update: un ruido continuo no lo bloquea

    bool IsLoopback(const sf::IpAddress &address) { return address.isV4() && (address.toInteger() >> 24) == 127; }

    struct Announcement {
      unsigned char kind = ALIVE;
      std::uint64_t instance = 0; // número al azar de cada Start: distingue salas y une los anuncios de una misma
      std::uint32_t protocol = 0;
      std::uint16_t port = 0;
      std::uint8_t players = 0;
      std::uint8_t capacity = 0;
      std::string game;
      std::string name;
    };

    std::string Encode(const Announcement &room) {
      std::string bytes(MAGIC);
      bytes.push_back(static_cast<char>(VERSION));
      bytes.push_back(static_cast<char>(room.kind));
      for (int shift = 56; shift >= 0; shift -= 8) {
        bytes.push_back(static_cast<char>((room.instance >> shift) & 0xFF));
      }
      for (int shift = 24; shift >= 0; shift -= 8) {
        bytes.push_back(static_cast<char>((room.protocol >> shift) & 0xFF));
      }
      bytes.push_back(static_cast<char>(room.port >> 8));
      bytes.push_back(static_cast<char>(room.port & 0xFF));
      bytes.push_back(static_cast<char>(room.players));
      bytes.push_back(static_cast<char>(room.capacity));
      bytes.push_back(static_cast<char>(room.game.size()));
      bytes += room.game;
      bytes.push_back(static_cast<char>(room.name.size()));
      bytes += room.name;
      return bytes;
    }

    // Anuncio de un datagrama; vacío si no es de este formato, está cortado o trae algo de más.
    std::optional<Announcement> Decode(std::string_view bytes) {
      if (bytes.size() < FIXED_BYTES + 2 || bytes.size() > MAX_DATAGRAM || bytes.substr(0, MAGIC.size()) != MAGIC ||
          static_cast<unsigned char>(bytes[4]) != VERSION) {
        return std::nullopt;
      }
      const auto byte = [&bytes](std::size_t at) { return static_cast<unsigned char>(bytes[at]); };
      Announcement room;
      room.kind = byte(5);
      if (room.kind != ALIVE && room.kind != CLOSED) {
        return std::nullopt;
      }
      for (std::size_t i = 6; i < 14; ++i) {
        room.instance = (room.instance << 8) | byte(i);
      }
      for (std::size_t i = 14; i < 18; ++i) {
        room.protocol = (room.protocol << 8) | byte(i);
      }
      room.port = static_cast<std::uint16_t>((byte(18) << 8) | byte(19));
      room.players = byte(20);
      room.capacity = byte(21);
      const std::size_t gameSize = byte(FIXED_BYTES);
      if (gameSize == 0 || gameSize > GAME_BYTES || bytes.size() < FIXED_BYTES + 1 + gameSize + 1) {
        return std::nullopt;
      }
      room.game = std::string(bytes.substr(FIXED_BYTES + 1, gameSize));
      const std::size_t nameAt = FIXED_BYTES + 1 + gameSize;
      const std::size_t nameSize = byte(nameAt);
      if (nameSize > NAME_BYTES || bytes.size() != nameAt + 1 + nameSize) {
        return std::nullopt;
      }
      room.name = std::string(bytes.substr(nameAt + 1, nameSize));
      if (room.port == 0 || !Text::IsPrintableUtf8(room.game) || !Text::IsPrintableUtf8(room.name)) {
        return std::nullopt;
      }
      return room;
    }
  } // namespace

  struct RoomBeacon::State {
    sf::UdpSocket socket;
    Announcement room;
    std::vector<sf::IpAddress> targets; // destino pedido y, si no es local, también 127.0.0.1
    std::uint16_t discoveryPort = DiscoveryPort;
    float elapsed = 0.f; // segundos desde el último anuncio
    bool running = false;
    bool dirty = false; // cambió algo que se anuncia: se manda ya, sin esperar al segundo

    void Announce() {
      const std::string bytes = Encode(room);
      for (const sf::IpAddress &target : targets) {
        (void)socket.send(bytes.data(), bytes.size(), target, discoveryPort); // UDP: un anuncio perdido lo repone el siguiente
      }
      elapsed = 0.f;
      dirty = false;
    }
  };

  RoomBeacon::RoomBeacon() : state_(std::make_unique<State>()) {}

  RoomBeacon::~RoomBeacon() { Stop(); }

  bool RoomBeacon::Start(std::string game, std::uint32_t protocol, std::string name, std::uint16_t port, std::uint16_t discoveryPort,
                         std::string_view target) {
    Stop();
    State &state = *state_;
    const auto address = sf::IpAddress::fromString(target);
    if (game.empty() || game.size() > GAME_BYTES || !Text::IsPrintableUtf8(game) || !Text::IsPrintableUtf8(name) || port == 0 ||
        discoveryPort == 0 || !address || !address->isV4()) {
      return false;
    }
    // Con destino local el socket solo existe en 127.0.0.1: no se expone a la red ni despierta al cortafuegos.
    const sf::IpAddress local = IsLoopback(*address) ? sf::IpAddress::LocalHostV4 : sf::IpAddress::AnyV4;
    state.socket.setBlocking(false);
    if (state.socket.bind(sf::Socket::AnyPort, local) != sf::Socket::Status::Done) {
      return false;
    }
    std::random_device entropy;
    state.room = Announcement{};
    state.room.instance = (std::uint64_t(entropy()) << 32) ^ entropy();
    state.room.protocol = protocol;
    state.room.port = port;
    state.room.game = std::move(game);
    state.room.name = Text::TruncateUtf8(name, NAME_BYTES);
    state.targets = {*address};
    if (!IsLoopback(*address)) {
      state.targets.push_back(sf::IpAddress::LocalHostV4);
    }
    state.discoveryPort = discoveryPort;
    state.running = true;
    state.Announce();
    LOG_INFO("LAN room '{}' announced to {}:{}", state.room.name, address->toString(), discoveryPort);
    return true;
  }

  void RoomBeacon::SetPlayers(std::uint8_t players, std::uint8_t capacity) {
    State &state = *state_;
    if (state.room.players != players || state.room.capacity != capacity) {
      state.room.players = players;
      state.room.capacity = capacity;
      state.dirty = true;
    }
  }

  void RoomBeacon::Update(float seconds) {
    State &state = *state_;
    if (!state.running) {
      return;
    }
    state.elapsed += std::max(seconds, 0.f);
    if (state.dirty || state.elapsed >= INTERVAL) {
      state.Announce();
    }
  }

  void RoomBeacon::Stop() {
    State &state = *state_;
    if (!state.running) {
      return;
    }
    state.room.kind = CLOSED;
    state.Announce();
    state.socket.unbind();
    state.running = false;
  }

  bool RoomBeacon::Running() const { return state_->running; }

  struct RoomFinder::State {
    // Una sala con la instancia que la identifica.
    struct Entry {
      Room room;
      std::uint64_t instance = 0;
    };

    sf::UdpSocket socket;
    std::string game;
    std::vector<Entry> entries;
    std::vector<Room> rooms; // copia pública de entries
    bool running = false;

    void Refresh() {
      rooms.clear();
      for (const Entry &entry : entries) {
        rooms.push_back(entry.room);
      }
    }

    void Take(const Announcement &announcement, const sf::IpAddress &sender) {
      const auto found = std::ranges::find(entries, announcement.instance, &Entry::instance);
      if (announcement.kind == CLOSED) {
        if (found != entries.end()) {
          entries.erase(found);
        }
        return;
      }
      Entry *entry = nullptr;
      if (found == entries.end()) {
        entries.push_back({{}, announcement.instance});
        entry = &entries.back();
        entry->room.address = sender.toString();
      } else {
        entry = &*found;
        if (IsLoopback(sender)) {
          entry->room.address = sender.toString(); // la misma sala por difusión y por 127.0.0.1: está en este equipo
        }
      }
      entry->room.game = announcement.game;
      entry->room.protocol = announcement.protocol;
      entry->room.name = announcement.name;
      entry->room.port = announcement.port;
      entry->room.players = announcement.players;
      entry->room.capacity = announcement.capacity;
      entry->room.age = 0.f;
    }
  };

  RoomFinder::RoomFinder() : state_(std::make_unique<State>()) {}

  RoomFinder::~RoomFinder() = default;

  bool RoomFinder::Start(std::string game, std::uint16_t discoveryPort, std::string_view bindAddress) {
    Stop();
    State &state = *state_;
    const auto address = sf::IpAddress::fromString(bindAddress);
    if (game.empty() || discoveryPort == 0 || !address || !address->isV4()) {
      return false;
    }
    state.socket.setBlocking(false);
    if (state.socket.bind(discoveryPort, *address) != sf::Socket::Status::Done) {
      LOG_WARNING("LAN room finder could not listen on {}:{}", address->toString(), discoveryPort);
      return false;
    }
    state.game = std::move(game);
    state.running = true;
    return true;
  }

  void RoomFinder::Update(float seconds) {
    State &state = *state_;
    if (!state.running) {
      return;
    }
    for (State::Entry &entry : state.entries) {
      entry.room.age += std::max(seconds, 0.f);
    }
    std::array<char, MAX_DATAGRAM + 1> buffer{}; // un byte de más: lo que lo llena es demasiado grande
    for (std::size_t i = 0; i < DATAGRAMS_PER_UPDATE; ++i) {
      std::size_t received = 0;
      std::optional<sf::IpAddress> sender;
      unsigned short senderPort = 0;
      const auto result = state.socket.receive(buffer.data(), buffer.size(), received, sender, senderPort);
      if (result == sf::Socket::Status::NotReady) {
        break;
      }
      if (result != sf::Socket::Status::Done || !sender || !sender->isV4() || received > MAX_DATAGRAM) {
        continue; // datagrama de otro formato, demasiado grande o un error suelto: se ignora
      }
      const auto announcement = Decode(std::string_view(buffer.data(), received));
      if (announcement && announcement->game == state.game) {
        state.Take(*announcement, *sender);
      }
    }
    std::erase_if(state.entries, [](const State::Entry &entry) { return entry.room.age >= FORGET; });
    state.Refresh();
  }

  const std::vector<Room> &RoomFinder::Rooms() const { return state_->rooms; }

  void RoomFinder::Stop() {
    State &state = *state_;
    state.socket.unbind();
    state.entries.clear();
    state.rooms.clear();
    state.running = false;
  }

  bool RoomFinder::Running() const { return state_->running; }
} // namespace Network
