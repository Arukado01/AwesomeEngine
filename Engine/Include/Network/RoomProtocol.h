#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Protocolo del servidor de salas, sin SFML.
namespace Network {
  inline constexpr std::uint16_t RoomServerPort = 55033; // puerto del servidor de salas
  inline constexpr std::string_view RoomMagic = "AERS"; // distingue al punto de encuentro de cualquier otro servicio TCP
  inline constexpr std::uint8_t RoomProtocolVersion = 1; // versión del protocolo
  inline constexpr std::size_t RoomHeaderBytes = 5; // bytes de la cabecera
  inline constexpr std::size_t DataPeerOffset = RoomHeaderBytes; // posición del byte del participante
  inline constexpr std::size_t RoomIdBytes = 8; // bytes del identificador de sala
  inline constexpr std::size_t RoomIdSymbols = 16; // símbolos del código de sala
  inline constexpr std::size_t RoomSecretBytes = 16; // bytes del secreto del dueño
  inline constexpr std::size_t GameTagBytes = 32; // etiqueta de juego más larga, como en RoomBeacon
  inline constexpr std::size_t RoomNameBytes = 48; // nombre de sala más largo, en bytes UTF-8
  inline constexpr std::size_t RoomTextBytes = 48; // nivel y modo más largos
  inline constexpr std::size_t RoomReasonBytes = 200; // largo máximo de un motivo
  inline constexpr std::size_t RoomPageMax = 16; // salas por página como mucho
  inline constexpr std::uint8_t AllGuests = 0; // destino de todos los invitados
  inline constexpr std::uint8_t OwnerPeer = 1; // número del dueño

  using RoomId = std::array<std::uint8_t, RoomIdBytes>;
  using RoomSecret = std::array<std::uint8_t, RoomSecretBytes>;

  // Dirección del servidor de salas.
  struct RoomServerAddress {
    std::string host; // servidor, vacío sin salas por internet
    std::uint16_t port = RoomServerPort;
  };

  // Juego y versión de su protocolo.
  struct GameKey {
    std::string tag; // nombre del juego
    std::uint32_t protocol = 0; // versión del protocolo del juego
  };

  // Tipo de cada trama.
  enum class RoomFrame : std::uint8_t {
    Hello = 0x01, // saludo del cliente
    Welcome = 0x02, // acepta el saludo
    Refused = 0x03, // rechazo con código y motivo, luego cierra
    Ping = 0x04, // cualquiera, tras un rato sin enviar nada
    Pong = 0x05, // respuesta a Ping, con su número
    List = 0x10, // pide una página
    Rooms = 0x11, // página de salas
    Publish = 0x20, // publica la sala
    Published = 0x21, // sala publicada
    Update = 0x22, // cambia la lista
    Close = 0x23, // cierra la sala
    Kick = 0x24, // echa a un invitado
    PeerJoined = 0x25, // entró un invitado
    PeerLeft = 0x26, // se fue un invitado
    Join = 0x30, // entra en una sala
    Joined = 0x31, // ya está dentro
    Leave = 0x32, // sale de la sala
    RoomClosed = 0x33, // la sala terminó
    Data = 0x40 // datos del juego
  };

  enum class ClientRole : std::uint8_t {
    Browser = 1, // solo lista salas
    Owner = 2, // publica una sala y la sirve
    Guest = 3 // entra en una sala
  };

  // Por qué el servidor rechaza algo.
  enum class RoomRefusal : std::uint8_t {
    BadRequest = 1, // petición no válida
    OtherVersion = 2, // el punto de encuentro habla otra versión de este protocolo
    GameNotServed = 3, // este punto de encuentro no sirve ese juego
    ServerFull = 4, // no caben más conexiones o salas
    AddressBusy = 5, // demasiadas conexiones o salas desde la misma IPv4
    RateLimited = 6, // demasiadas peticiones seguidas
    RoomNotFound = 7, // no hay sala con ese identificador
    RoomFull = 8, // la sala no tiene plazas
    RoomPlaying = 9, // la partida ya empezó
    OtherGameVersion = 10, // la sala es de otra versión del juego
    NotOwner = 11, // orden sin el secreto del dueño
    BadText = 12, // texto no válido
    ServerBusy = 13, // servidor saturado
    Shutdown = 14, // el punto de encuentro se cierra o se reinicia
    TimedOut = 15, // tiempo agotado
    TooLarge = 16, // una trama pasa del tope de su papel
    Slow = 17 // conexión lenta
  };

  enum class RoomPhase : std::uint8_t {
    Waiting = 0, // busca jugadores, se puede entrar
    Playing = 1 // en partida, ya no entra nadie
  };

  // Lo que el dueño publica de su sala.
  struct RoomListing {
    std::string name; // nombre de la sala
    std::uint8_t capacity = 4; // plazas con el dueño
    std::string level; // nivel o mapa
    std::string mode; // modo de juego
    RoomPhase phase = RoomPhase::Waiting;
    bool listed = true; // sale en la lista
  };

  // Sala tal como la enseña la lista.
  struct RoomSummary {
    RoomId id{};
    std::string name, level, mode;
    std::uint8_t players = 0; // jugadores conectados
    std::uint8_t capacity = 0;
    RoomPhase phase = RoomPhase::Waiting;
  };

  struct ListQuery {
    std::uint16_t offset = 0; // primera sala de la página
    std::uint8_t limit = RoomPageMax; // de 1 a RoomPageMax
    bool waitingOnly = false; // solo las que esperan y tienen plaza
  };

  struct ListPage {
    std::vector<RoomSummary> rooms; // salas en el orden de la lista
    std::uint16_t offset = 0;
    std::uint16_t total = 0; // salas que cumplen el filtro, en todas las páginas
    std::uint16_t otherVersions = 0; // salas de otra versión
  };

  // Plazos y topes que el servidor anuncia en Welcome.
  struct ServerTerms {
    std::uint8_t heartbeatSeconds = 5; // tras este rato sin enviar nada, cada lado manda Ping
    std::uint8_t deadSeconds = 20; // segundos sin datos para darla por perdida
    std::uint8_t maxGuests = 3; // invitados por sala
    std::uint32_t ownerFrameBytes = 0; // trama Data más grande que acepta del dueño, cabecera incluida
    std::uint32_t guestFrameBytes = 0; // y de un invitado
  };

  // Mensajes del protocolo, uno por tipo de trama.
  struct HelloMessage {
    ClientRole role = ClientRole::Browser;
    GameKey game;
    std::uint8_t flags = 0; // reservado
  };
  struct WelcomeMessage {
    ServerTerms terms;
  };
  struct RefusedMessage {
    RoomRefusal code = RoomRefusal::BadRequest;
    std::string reason; // en español, para un código que el cliente no conozca
  };
  struct PingMessage {
    std::uint32_t nonce = 0;
  };
  struct PongMessage {
    std::uint32_t nonce = 0; // el número del Ping que contesta
  };
  struct ListMessage {
    ListQuery query;
  };
  struct RoomsMessage {
    ListPage page;
  };
  struct PublishMessage {
    RoomListing listing; // lo que dirá la lista
  };
  struct PublishedMessage {
    RoomId room{};
    RoomSecret secret{};
  };
  struct UpdateMessage {
    RoomSecret secret{};
    RoomListing listing; // lo que dice la lista
  };
  struct CloseMessage {
    RoomSecret secret{};
    std::string reason;
  };
  struct KickMessage {
    RoomSecret secret{};
    std::uint8_t peer = 0;
    std::string reason;
  };
  struct PeerJoinedMessage {
    std::uint8_t peer = 0;
  };
  struct PeerLeftMessage {
    std::uint8_t peer = 0;
    std::string reason;
  };
  struct JoinMessage {
    RoomId room{};
  };
  struct JoinedMessage {
    std::uint8_t peer = 0;
  };
  struct LeaveMessage {
    std::string reason;
  };
  struct RoomClosedMessage {
    std::string reason;
  };

  std::string Encode(const HelloMessage &message);
  std::string Encode(const WelcomeMessage &message);
  std::string Encode(const RefusedMessage &message);
  std::string Encode(const PingMessage &message);
  std::string Encode(const PongMessage &message);
  std::string Encode(const ListMessage &message);
  std::string Encode(const RoomsMessage &message);
  std::string Encode(const PublishMessage &message);
  std::string Encode(const PublishedMessage &message);
  std::string Encode(const UpdateMessage &message);
  std::string Encode(const CloseMessage &message);
  std::string Encode(const KickMessage &message);
  std::string Encode(const PeerJoinedMessage &message);
  std::string Encode(const PeerLeftMessage &message);
  std::string Encode(const JoinMessage &message);
  std::string Encode(const JoinedMessage &message);
  std::string Encode(const LeaveMessage &message);
  std::string Encode(const RoomClosedMessage &message);

  // Lee el saludo de un cliente.
  bool Decode(std::string_view body, HelloMessage &message, RoomRefusal &refusal);
  bool Decode(std::string_view body, WelcomeMessage &message);
  bool Decode(std::string_view body, RefusedMessage &message);
  bool Decode(std::string_view body, PingMessage &message);
  bool Decode(std::string_view body, PongMessage &message);
  bool Decode(std::string_view body, ListMessage &message);
  bool Decode(std::string_view body, RoomsMessage &message); // lee una página de salas
  bool Decode(std::string_view body, PublishMessage &message);
  bool Decode(std::string_view body, PublishedMessage &message);
  bool Decode(std::string_view body, UpdateMessage &message);
  bool Decode(std::string_view body, CloseMessage &message);
  bool Decode(std::string_view body, KickMessage &message);
  bool Decode(std::string_view body, PeerJoinedMessage &message);
  bool Decode(std::string_view body, PeerLeftMessage &message);
  bool Decode(std::string_view body, JoinMessage &message);
  bool Decode(std::string_view body, JoinedMessage &message);
  bool Decode(std::string_view body, LeaveMessage &message);
  bool Decode(std::string_view body, RoomClosedMessage &message);

  // Trama Data con el mensaje del juego.
  std::string EncodeData(std::uint8_t peer, std::string_view packed);
  // Participante y cuerpo de una trama Data.
  std::optional<std::pair<std::uint8_t, std::string_view>> DecodeData(std::string_view body);

  // Cómo empieza un búfer de entrada.
  enum class FrameCut {
    Incomplete, // faltan bytes
    Complete, // hay una trama entera al principio
    TooLarge, // trama demasiado grande
    Empty // longitud 0, ninguna trama la tiene
  };

  struct FramePiece {
    FrameCut cut = FrameCut::Incomplete;
    RoomFrame type = RoomFrame::Hello; // tipo de trama
    std::string_view body; // el cuerpo, sin longitud ni tipo
    std::size_t size = 0; // bytes de la trama entera
  };

  FramePiece CutFrame(std::string_view bytes, std::size_t limit); // corta una trama

  bool IsGameTag(std::string_view tag); // de 1 a 32 bytes de texto imprimible
  // Texto de sala que se puede enseñar.
  bool IsRoomText(std::string_view text, std::size_t bytes, bool allowEmpty);
  // Limpia un texto para publicarlo.
  std::string CleanRoomText(std::string_view text, std::size_t bytes);
  bool IsValidListing(const RoomListing &listing, std::uint8_t maxGuests); // la lista es válida
  // Motivo de la red si se puede enseñar.
  std::string ReasonText(std::string_view reason, std::string_view fallback);

  std::string RoomIdText(const RoomId &room); // identificador de sala en texto
  std::optional<RoomId> RoomIdFromText(std::string_view text); // lee un identificador de sala
  bool SameSecret(const RoomSecret &a, const RoomSecret &b); // compara en tiempo constante
  std::string_view RefusalText(RoomRefusal code); // el motivo en español que ve el jugador
} // namespace Network
