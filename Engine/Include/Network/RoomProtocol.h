#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// El protocolo del punto de encuentro (7C.2): tramas, mensajes, textos e identificadores. Lo comparten el cliente del motor y ae-rooms.
// Solo C++20 y la biblioteca estándar (biblioteca ae_room_protocol): ae-rooms lo compila sin SFML ni el resto del motor.
namespace Network {
  inline constexpr std::uint16_t RoomServerPort = 55033; // TCP del punto de encuentro; 55031 es el de las salas directas y 55032 el de su anuncio
  inline constexpr std::string_view RoomMagic = "AERS"; // distingue al punto de encuentro de cualquier otro servicio TCP
  inline constexpr std::uint8_t RoomProtocolVersion = 1; // formato de estas tramas; otra versión se rechaza con su motivo
  inline constexpr std::size_t RoomHeaderBytes = 5; // longitud de 4 bytes big-endian, que cuenta tipo y cuerpo, y el tipo
  inline constexpr std::size_t DataPeerOffset = RoomHeaderBytes; // byte del participante en una trama Data: lo único que el servidor reescribe
  inline constexpr std::size_t RoomIdBytes = 8; // identificador de sala: 64 bits al azar del sistema; con 12 entradas por minuto e IPv4 no se adivina
  inline constexpr std::size_t RoomIdSymbols = 16; // su código: 64 bits y 16 de comprobación en base 32, «XXXX-XXXX-XXXX-XXXX»
  inline constexpr std::size_t RoomSecretBytes = 16; // llave del dueño: 128 bits al azar, nunca en la lista ni en el registro
  inline constexpr std::size_t GameTagBytes = 32; // etiqueta de juego más larga, como en RoomBeacon
  inline constexpr std::size_t RoomNameBytes = 48; // nombre de sala más largo, en bytes UTF-8
  inline constexpr std::size_t RoomTextBytes = 48; // nivel y modo más largos
  inline constexpr std::size_t RoomReasonBytes = 200; // motivo más largo de un cierre o un rechazo, como en LanTransport
  inline constexpr std::size_t RoomPageMax = 16; // salas por página como mucho
  inline constexpr std::uint8_t AllGuests = 0; // destino de un Data del dueño que va a todos sus invitados
  inline constexpr std::uint8_t OwnerPeer = 1; // el dueño: origen de lo que reciben sus invitados y destino de lo que envían

  using RoomId = std::array<std::uint8_t, RoomIdBytes>;
  using RoomSecret = std::array<std::uint8_t, RoomSecretBytes>;

  // Dónde está el punto de encuentro: un nombre o una IPv4 y su puerto.
  struct RoomServerAddress {
    std::string host; // vacío: las salas por internet están apagadas
    std::uint16_t port = RoomServerPort;
  };

  // Juego y versión de su protocolo: solo se ven y se juntan salas con los dos iguales.
  struct GameKey {
    std::string tag; // de 1 a 32 bytes de texto imprimible, por ejemplo "noTrace"
    std::uint32_t protocol = 0; // versión del protocolo del juego
  };

  // Tipo de cada trama: el byte que sigue a la longitud.
  enum class RoomFrame : std::uint8_t {
    Hello = 0x01, // cliente: marca, versión, papel y juego; siempre la primera
    Welcome = 0x02, // servidor: acepta el saludo y dice sus plazos y topes
    Refused = 0x03, // servidor: código y motivo; después cierra
    Ping = 0x04, // cualquiera, tras un rato sin enviar nada
    Pong = 0x05, // respuesta a Ping, con su número
    List = 0x10, // lista: pide una página
    Rooms = 0x11, // servidor: la página
    Publish = 0x20, // dueño: crea su sala con lo que dirá la lista
    Published = 0x21, // servidor: identificador y secreto de la sala
    Update = 0x22, // dueño: cambia lo que dice la lista; lleva el secreto
    Close = 0x23, // dueño: cierra la sala con un motivo; lleva el secreto
    Kick = 0x24, // dueño: echa a un invitado con un motivo; lleva el secreto
    PeerJoined = 0x25, // servidor al dueño: entró un invitado con ese número
    PeerLeft = 0x26, // servidor al dueño: se fue un invitado, con el motivo
    Join = 0x30, // invitado: entra en una sala por su identificador
    Joined = 0x31, // servidor al invitado: está dentro, con su número
    Leave = 0x32, // invitado: se va, con el motivo que verá el dueño
    RoomClosed = 0x33, // servidor al invitado: la sala terminó, con el motivo; después cierra
    Data = 0x40 // en los dos sentidos: participante y cuerpo de LanTransport tal cual, que el servidor no abre
  };

  enum class ClientRole : std::uint8_t {
    Browser = 1, // solo lista salas
    Owner = 2, // publica una sala y la sirve
    Guest = 3 // entra en una sala
  };

  // Por qué el servidor no admite algo; el cliente enseña su propio texto (RefusalText) y el del servidor solo si no conoce el código.
  enum class RoomRefusal : std::uint8_t {
    BadRequest = 1, // trama de otro formato, fuera de orden o con campos que no valen
    OtherVersion = 2, // el punto de encuentro habla otra versión de este protocolo
    GameNotServed = 3, // este punto de encuentro no sirve ese juego
    ServerFull = 4, // no caben más conexiones o salas
    AddressBusy = 5, // demasiadas conexiones o salas desde la misma IPv4
    RateLimited = 6, // demasiadas peticiones seguidas
    RoomNotFound = 7, // no hay sala con ese identificador
    RoomFull = 8, // la sala no tiene plazas
    RoomPlaying = 9, // la partida ya empezó
    OtherGameVersion = 10, // la sala es de otra versión del juego
    NotOwner = 11, // una orden del dueño sin su secreto o fuera de su conexión
    BadText = 12, // un nombre o un texto con caracteres o longitud que no valen
    ServerBusy = 13, // el punto de encuentro va al tope de su ancho de banda o de su cupo del mes
    Shutdown = 14, // el punto de encuentro se cierra o se reinicia
    TimedOut = 15, // no llegó a tiempo el saludo, la petición o el resto de una trama
    TooLarge = 16, // una trama pasa del tope de su papel
    Slow = 17 // la conexión no recibe a tiempo lo que se le envía
  };

  enum class RoomPhase : std::uint8_t {
    Waiting = 0, // busca compañeros: se puede entrar si hay plaza
    Playing = 1 // en partida: el servidor no deja entrar a nadie
  };

  // Lo que el dueño publica de su sala.
  struct RoomListing {
    std::string name; // de 1 a 48 bytes; el juego pone el del agente si el jugador no escribe otro
    std::uint8_t capacity = 4; // plazas contando al dueño: de 2 a 1 + los invitados que admite el servidor; no cambia tras publicar
    std::string level; // nivel o mapa, hasta 48 bytes; puede ir vacío
    std::string mode; // contrato, modo o reglas, hasta 48 bytes; puede ir vacío
    RoomPhase phase = RoomPhase::Waiting;
    bool listed = true; // false: no sale en la lista y solo se entra con su código
  };

  // Una sala como la enseña la lista: sin direcciones, puertos, secretos ni nombres de jugadores.
  struct RoomSummary {
    RoomId id{};
    std::string name, level, mode;
    std::uint8_t players = 0; // la cuenta el servidor: el dueño y sus invitados conectados
    std::uint8_t capacity = 0;
    RoomPhase phase = RoomPhase::Waiting;
  };

  struct ListQuery {
    std::uint16_t offset = 0; // primera sala de la página, en el orden de la lista
    std::uint8_t limit = RoomPageMax; // de 1 a RoomPageMax
    bool waitingOnly = false; // solo las que esperan y tienen plaza
  };

  struct ListPage {
    std::vector<RoomSummary> rooms; // primero las que esperan con plaza, luego las de más jugadores, luego las más antiguas
    std::uint16_t offset = 0;
    std::uint16_t total = 0; // salas que cumplen el filtro, en todas las páginas
    std::uint16_t otherVersions = 0; // salas listadas del mismo juego con otra versión: para decir «actualiza el juego»
  };

  // Plazos y topes que el servidor anuncia en Welcome.
  struct ServerTerms {
    std::uint8_t heartbeatSeconds = 5; // tras este rato sin enviar nada, cada lado manda Ping
    std::uint8_t deadSeconds = 20; // tras este rato sin recibir nada, la conexión se da por perdida
    std::uint8_t maxGuests = 3; // invitados por sala
    std::uint32_t ownerFrameBytes = 0; // trama Data más grande que acepta del dueño, cabecera incluida
    std::uint32_t guestFrameBytes = 0; // y de un invitado
  };

  // Un mensaje por tipo de trama: Encode da la trama completa y Decode lee el cuerpo de una trama de su tipo (false si no es exactamente ese mensaje).
  struct HelloMessage {
    ClientRole role = ClientRole::Browser;
    GameKey game;
    std::uint8_t flags = 0; // 0 en la versión 1; reservado para TLS y para reanudar una sala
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
    RoomListing listing; // Decode comprueba la forma; los textos y las plazas, IsValidListing
  };
  struct PublishedMessage {
    RoomId room{};
    RoomSecret secret{};
  };
  struct UpdateMessage {
    RoomSecret secret{};
    RoomListing listing; // capacity no viaja: no cambia tras publicar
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

  // El saludo de un cliente; refusal dice por qué no vale: OtherVersion si la marca es la nuestra y la versión no, BadRequest si es otra cosa.
  bool Decode(std::string_view body, HelloMessage &message, RoomRefusal &refusal);
  bool Decode(std::string_view body, WelcomeMessage &message);
  bool Decode(std::string_view body, RefusedMessage &message);
  bool Decode(std::string_view body, PingMessage &message);
  bool Decode(std::string_view body, PongMessage &message);
  bool Decode(std::string_view body, ListMessage &message);
  bool Decode(std::string_view body, RoomsMessage &message); // también exige textos válidos: la lista se enseña tal cual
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

  // Trama Data con el cuerpo de LanTransport (lo que da PackMessage) sin tocar; peer: destino o 0 desde el dueño, OwnerPeer hacia el dueño.
  std::string EncodeData(std::uint8_t peer, std::string_view packed);
  // El participante y el cuerpo de una trama Data, sin copiarlo; vacío si no hay cuerpo.
  std::optional<std::pair<std::uint8_t, std::string_view>> DecodeData(std::string_view body);

  // Cómo empieza un búfer de entrada.
  enum class FrameCut {
    Incomplete, // faltan bytes
    Complete, // hay una trama entera al principio
    TooLarge, // la cabecera ya anuncia más que limit: se cierra sin esperar al resto ni reservar nada
    Empty // longitud 0: ninguna trama la tiene
  };

  struct FramePiece {
    FrameCut cut = FrameCut::Incomplete;
    RoomFrame type = RoomFrame::Hello; // solo con Complete; un tipo desconocido lo rechaza quien lee
    std::string_view body; // el cuerpo, sin longitud ni tipo
    std::size_t size = 0; // bytes de la trama entera
  };

  FramePiece CutFrame(std::string_view bytes, std::size_t limit); // limit: tope de la trama entera, cabecera incluida

  bool IsGameTag(std::string_view tag); // de 1 a 32 bytes de texto imprimible
  // Texto de sala que se puede enseñar: UTF-8 válido, sin controles, saltos de línea, marcas de dirección ni invisibles, sin espacios en los extremos, hasta bytes.
  bool IsRoomText(std::string_view text, std::size_t bytes, bool allowEmpty);
  // El mismo texto arreglado para publicarlo: quita lo que no vale, recorta los extremos y corta en bytes sin partir caracteres.
  std::string CleanRoomText(std::string_view text, std::size_t bytes);
  bool IsValidListing(const RoomListing &listing, std::uint8_t maxGuests); // nombre y textos válidos, plazas de 2 a 1 + maxGuests y fase conocida
  // El motivo que llega de la red si se puede enseñar (UTF-8 imprimible, de 1 a 200 bytes); si no, fallback.
  std::string ReasonText(std::string_view reason, std::string_view fallback);

  std::string RoomIdText(const RoomId &room); // «XXXX-XXXX-XXXX-XXXX» en base 32 sin letras confundibles, el alfabeto de RoomCode
  std::optional<RoomId> RoomIdFromText(std::string_view text); // en mayúsculas o minúsculas, con o sin guiones; I y L valen 1 y O vale 0
  bool SameSecret(const RoomSecret &a, const RoomSecret &b); // en tiempo constante: no deja medir cuántos bytes acertó alguien
  std::string_view RefusalText(RoomRefusal code); // el motivo en español que ve el jugador
} // namespace Network
