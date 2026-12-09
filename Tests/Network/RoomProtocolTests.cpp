// El protocolo del punto de encuentro (7C.2) sin sockets: tramas, cada mensaje de ida y vuelta, textos de sala, códigos y bytes al azar.
#include "Network/RoomProtocol.h"
#include "TestSupport.h"

#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

using namespace Network;

namespace {
  FramePiece Cut(const std::string &frame) { return CutFrame(frame, 1u << 21); }

  // Codifica, separa y decodifica un mensaje: la trama entera, de su tipo y leída sin errores.
  template <typename Message> bool RoundTrip(const Message &message, RoomFrame type, Message &read) {
    const std::string frame = Encode(message);
    const FramePiece piece = Cut(frame);
    return piece.cut == FrameCut::Complete && piece.type == type && piece.size == frame.size() && Decode(piece.body, read);
  }

  std::string Body(const std::string &frame) { return frame.substr(RoomHeaderBytes); }

  RoomListing Listing(std::string name = "Sala de Ana") {
    RoomListing listing;
    listing.name = std::move(name);
    listing.capacity = 4;
    listing.level = "Instalación";
    listing.mode = "Archivo fantasma";
    listing.phase = RoomPhase::Waiting;
    listing.listed = true;
    return listing;
  }

  RoomSecret Secret(std::uint8_t seed) {
    RoomSecret secret{};
    for (std::size_t i = 0; i < secret.size(); ++i) {
      secret[i] = static_cast<std::uint8_t>(seed + i * 7);
    }
    return secret;
  }

  // Separar tramas: faltan bytes, longitud 0, tope por la cabecera sola, el tope justo y dos tramas seguidas.
  void TestFrames() {
    std::printf("frames\n");
    PingMessage ping;
    ping.nonce = 0x01020304;
    const std::string frame = Encode(ping);
    EXPECT_TRUE(frame.size() == RoomHeaderBytes + 4);
    for (std::size_t size = 0; size < frame.size(); ++size) {
      EXPECT_TRUE(CutFrame(std::string_view(frame).substr(0, size), 1024).cut == FrameCut::Incomplete);
    }
    EXPECT_TRUE(CutFrame(std::string("\0\0\0\0\x04", 5), 1024).cut == FrameCut::Empty);
    EXPECT_TRUE(CutFrame(std::string("\0\0\x03\xE8", 4), 100).cut == FrameCut::TooLarge); // anuncia 1000 bytes: no se espera al resto
    EXPECT_TRUE(CutFrame("\xFF\xFF\xFF\xFF", 1u << 30).cut == FrameCut::TooLarge);
    EXPECT_TRUE(CutFrame(frame, frame.size()).cut == FrameCut::Complete && CutFrame(frame, frame.size() - 1).cut == FrameCut::TooLarge);
    PongMessage pong;
    pong.nonce = 9;
    const std::string both = frame + Encode(pong);
    const FramePiece first = CutFrame(both, 1024);
    EXPECT_TRUE(first.cut == FrameCut::Complete && first.type == RoomFrame::Ping && first.size == frame.size());
    const FramePiece second = CutFrame(std::string_view(both).substr(first.size), 1024);
    PongMessage read;
    EXPECT_TRUE(second.cut == FrameCut::Complete && second.type == RoomFrame::Pong && Decode(second.body, read) && read.nonce == 9);
  }

  // El saludo: los tres papeles; otra marca, otra versión (antes que el tamaño), campos que no valen y bytes de más.
  void TestHello() {
    std::printf("hello\n");
    for (const ClientRole role : {ClientRole::Browser, ClientRole::Owner, ClientRole::Guest}) {
      HelloMessage hello;
      hello.role = role;
      hello.game = {"noTrace", 14};
      HelloMessage read;
      RoomRefusal refusal = RoomRefusal::ServerFull;
      const std::string frame = Encode(hello); // la trama vive aquí: piece solo la mira
      const FramePiece piece = Cut(frame);
      EXPECT_TRUE(piece.type == RoomFrame::Hello && Decode(piece.body, read, refusal) && read.role == role && read.game.tag == "noTrace" &&
                  read.game.protocol == 14 && read.flags == 0);
    }
    HelloMessage hello;
    hello.role = ClientRole::Owner;
    hello.game = {"noTrace", 14};
    const std::string body = Body(Encode(hello));
    HelloMessage read;
    RoomRefusal refusal = RoomRefusal::ServerFull;
    std::string other = body;
    other[0] = 'X';
    EXPECT_TRUE(!Decode(other, read, refusal) && refusal == RoomRefusal::BadRequest);
    std::string newer = body;
    newer[4] = 2;
    newer += "campos de una versión futura";
    EXPECT_TRUE(!Decode(newer, read, refusal) && refusal == RoomRefusal::OtherVersion);
    for (const char role : {'\0', '\x04'}) {
      std::string bad = body;
      bad[5] = role;
      EXPECT_TRUE(!Decode(bad, read, refusal) && refusal == RoomRefusal::BadRequest);
    }
    std::string flagged = body;
    flagged.back() = 1;
    EXPECT_TRUE(!Decode(flagged, read, refusal));
    EXPECT_TRUE(!Decode(body + "x", read, refusal) && !Decode(body.substr(0, body.size() - 1), read, refusal));
    for (const std::string &tag : {std::string(), std::string(33, 'a'), std::string("\xC3"), std::string("a\x01")}) {
      HelloMessage bad;
      bad.game = {tag, 1};
      std::string raw = "AERS";
      raw.push_back(static_cast<char>(RoomProtocolVersion));
      raw.push_back(1);
      raw.push_back(static_cast<char>(tag.size()));
      raw += tag + std::string("\0\0\0\x01\0", 5);
      EXPECT_TRUE(!Decode(raw, read, refusal) && refusal == RoomRefusal::BadRequest);
    }
  }

  // Cada mensaje de ida y vuelta, y los que no se aceptan aunque tengan la forma.
  void TestMessages() {
    std::printf("messages\n");
    WelcomeMessage welcome, welcomeRead;
    welcome.terms = {5, 20, 3, 524304, 65536};
    EXPECT_TRUE(RoundTrip(welcome, RoomFrame::Welcome, welcomeRead) && welcomeRead.terms.heartbeatSeconds == 5 && welcomeRead.terms.deadSeconds == 20 &&
                welcomeRead.terms.maxGuests == 3 && welcomeRead.terms.ownerFrameBytes == 524304 && welcomeRead.terms.guestFrameBytes == 65536);
    for (const ServerTerms bad : {ServerTerms{0, 20, 3, 1000, 1000}, ServerTerms{5, 5, 3, 1000, 1000}, ServerTerms{5, 20, 0, 1000, 1000}, ServerTerms{5, 20, 3, 6, 1000}}) {
      WelcomeMessage message;
      message.terms = bad;
      EXPECT_TRUE(!Decode(Body(Encode(message)), welcomeRead));
    }

    RefusedMessage refused, refusedRead;
    refused.code = RoomRefusal::RoomFull;
    refused.reason = "La sala está llena";
    EXPECT_TRUE(RoundTrip(refused, RoomFrame::Refused, refusedRead) && refusedRead.code == RoomRefusal::RoomFull && refusedRead.reason == refused.reason);
    EXPECT_TRUE(!Decode(std::string("\0\0", 2), refusedRead)); // código 0: no existe
    refused.reason.clear();
    for (int i = 0; i < 150; ++i) {
      refused.reason += "ñ"; // 300 bytes: se corta en 200 sin partir ningún carácter
    }
    EXPECT_TRUE(RoundTrip(refused, RoomFrame::Refused, refusedRead) && refusedRead.reason.size() == RoomReasonBytes && IsRoomText(refusedRead.reason, 200, false));

    ListMessage list, listRead;
    list.query = {300, 7, true};
    EXPECT_TRUE(RoundTrip(list, RoomFrame::List, listRead) && listRead.query.offset == 300 && listRead.query.limit == 7 && listRead.query.waitingOnly);
    EXPECT_TRUE(!Decode(std::string("\0\0\0\0", 4), listRead) && !Decode(std::string("\0\0\x11\0", 4), listRead) && !Decode(std::string("\0\0\x05\x02", 4), listRead));

    RoomsMessage rooms, roomsRead;
    rooms.page.offset = 4;
    rooms.page.total = 30;
    rooms.page.otherVersions = 2;
    for (std::uint8_t i = 0; i < 20; ++i) {
      RoomSummary summary;
      summary.id = RoomId{i, 1, 2, 3, 4, 5, 6, 7};
      summary.name = "Sala " + std::to_string(i);
      summary.level = i % 2 ? "Base" : "";
      summary.mode = "Contrato";
      summary.players = static_cast<std::uint8_t>(1 + i % 4);
      summary.capacity = 4;
      summary.phase = i % 3 ? RoomPhase::Waiting : RoomPhase::Playing;
      rooms.page.rooms.push_back(summary);
    }
    EXPECT_TRUE(RoundTrip(rooms, RoomFrame::Rooms, roomsRead) && roomsRead.page.rooms.size() == RoomPageMax && roomsRead.page.total == 30 &&
                roomsRead.page.otherVersions == 2 && roomsRead.page.offset == 4);
    bool same = roomsRead.page.rooms.size() == RoomPageMax;
    for (std::size_t i = 0; same && i < RoomPageMax; ++i) {
      const RoomSummary &a = rooms.page.rooms[i], &b = roomsRead.page.rooms[i];
      same = a.id == b.id && a.name == b.name && a.level == b.level && a.mode == b.mode && a.players == b.players && a.capacity == b.capacity && a.phase == b.phase;
    }
    EXPECT_TRUE(same);
    RoomsMessage bad;
    bad.page.rooms.push_back(rooms.page.rooms[1]);
    bad.page.rooms[0].name = "Sala\x01";
    EXPECT_TRUE(!Decode(Body(Encode(bad)), roomsRead)); // la lista se enseña tal cual: un nombre con controles no se acepta
    bad.page.rooms[0].name = "Sala";
    bad.page.rooms[0].players = 5;
    EXPECT_TRUE(!Decode(Body(Encode(bad)), roomsRead));
    bad.page.rooms[0].players = 1;
    EXPECT_TRUE(Decode(Body(Encode(bad)), roomsRead) && !Decode(Body(Encode(bad)) + "x", roomsRead));

    PublishMessage publish, publishRead;
    publish.listing = Listing();
    publish.listing.listed = false;
    EXPECT_TRUE(RoundTrip(publish, RoomFrame::Publish, publishRead) && publishRead.listing.name == "Sala de Ana" && publishRead.listing.capacity == 4 &&
                publishRead.listing.level == "Instalación" && publishRead.listing.mode == "Archivo fantasma" && !publishRead.listing.listed);
    std::string badPhase = Body(Encode(publish));
    badPhase[badPhase.size() - 2] = 2;
    std::string badListed = Body(Encode(publish));
    badListed.back() = 2;
    EXPECT_TRUE(!Decode(badPhase, publishRead) && !Decode(badListed, publishRead));

    PublishedMessage published, publishedRead;
    published.room = RoomId{9, 8, 7, 6, 5, 4, 3, 2};
    published.secret = Secret(3);
    EXPECT_TRUE(RoundTrip(published, RoomFrame::Published, publishedRead) && publishedRead.room == published.room && publishedRead.secret == published.secret);

    UpdateMessage update, updateRead;
    update.secret = Secret(5);
    update.listing = Listing("Otra sala");
    update.listing.phase = RoomPhase::Playing;
    update.listing.capacity = 2; // no viaja: Update no cambia las plazas
    EXPECT_TRUE(RoundTrip(update, RoomFrame::Update, updateRead) && updateRead.secret == update.secret && updateRead.listing.name == "Otra sala" &&
                updateRead.listing.phase == RoomPhase::Playing && updateRead.listing.capacity == 4);

    CloseMessage close, closeRead;
    close.secret = Secret(7);
    close.reason = "Hasta luego";
    EXPECT_TRUE(RoundTrip(close, RoomFrame::Close, closeRead) && closeRead.secret == close.secret && closeRead.reason == "Hasta luego");

    KickMessage kick, kickRead;
    kick.secret = Secret(11);
    kick.peer = 3;
    kick.reason = "Fuera";
    EXPECT_TRUE(RoundTrip(kick, RoomFrame::Kick, kickRead) && kickRead.secret == kick.secret && kickRead.peer == 3 && kickRead.reason == "Fuera");

    PeerJoinedMessage joinedPeer, joinedPeerRead;
    joinedPeer.peer = 4;
    EXPECT_TRUE(RoundTrip(joinedPeer, RoomFrame::PeerJoined, joinedPeerRead) && joinedPeerRead.peer == 4);
    PeerLeftMessage left, leftRead;
    left.peer = 2;
    left.reason = "El jugador salió de la sala";
    EXPECT_TRUE(RoundTrip(left, RoomFrame::PeerLeft, leftRead) && leftRead.peer == 2 && leftRead.reason == left.reason);
    JoinMessage join, joinRead;
    join.room = RoomId{1, 2, 3, 4, 5, 6, 7, 8};
    EXPECT_TRUE(RoundTrip(join, RoomFrame::Join, joinRead) && joinRead.room == join.room);
    JoinedMessage joined, joinedRead;
    joined.peer = 3;
    EXPECT_TRUE(RoundTrip(joined, RoomFrame::Joined, joinedRead) && joinedRead.peer == 3);
    LeaveMessage leave, leaveRead;
    leave.reason = "Me voy";
    EXPECT_TRUE(RoundTrip(leave, RoomFrame::Leave, leaveRead) && leaveRead.reason == "Me voy");
    RoomClosedMessage closed, closedRead;
    closed.reason = "El anfitrión cerró la sala";
    EXPECT_TRUE(RoundTrip(closed, RoomFrame::RoomClosed, closedRead) && closedRead.reason == closed.reason);
    PingMessage ping, pingRead;
    ping.nonce = 77;
    EXPECT_TRUE(RoundTrip(ping, RoomFrame::Ping, pingRead) && pingRead.nonce == 77);
  }

  // Data: el participante en su byte fijo y el cuerpo de LanTransport intacto; sin cuerpo no hay mensaje.
  void TestData() {
    std::printf("data\n");
    const std::string packed("\x01\0\0\x10\0corrupto\xFF", 14);
    const std::string frame = EncodeData(2, packed);
    EXPECT_TRUE(static_cast<unsigned char>(frame[DataPeerOffset]) == 2 && frame.substr(DataPeerOffset + 1) == packed);
    const FramePiece piece = Cut(frame);
    const auto data = DecodeData(piece.body);
    EXPECT_TRUE(piece.type == RoomFrame::Data && data && data->first == 2 && data->second == packed);
    EXPECT_TRUE(!DecodeData(std::string(1, '\x02')).has_value() && !DecodeData("").has_value());
  }

  // Textos de sala: lo que se enseña, lo que no y cómo se arregla un nombre antes de publicarlo.
  void TestTexts() {
    std::printf("texts\n");
    EXPECT_TRUE(IsRoomText("Sala de Ana", 48, false) && IsRoomText("Ñandú ★ 🙂", 48, false) && IsRoomText(std::string(48, 'a'), 48, false));
    EXPECT_TRUE(!IsRoomText(std::string(49, 'a'), 48, false) && !IsRoomText("", 48, false) && IsRoomText("", 48, true));
    for (const std::string &bad : {std::string(" Sala"), std::string("Sala "), std::string("\xC2\xA0Sala"), std::string("Sala\x01"), std::string("Sala\x7F"),
                                  std::string("Sala\xC2\x85"), std::string("Sala\xE2\x80\xAE"), std::string("Sala\xE2\x80\x8B"), std::string("Sala\xEF\xBB\xBF"),
                                  std::string("Sala\xE2\x80\xA8"), std::string("Sala\xE2\x81\xA6"), std::string("\xC3"), std::string("\xC0\xAF"),
                                  std::string("Sala\xE3\x85\xA4")}) {
      EXPECT_TRUE(!IsRoomText(bad, 48, false));
    }
    EXPECT_TRUE(CleanRoomText("  Sala\x01 de\xE2\x80\xAE Ana  ", 48) == "Sala de Ana");
    std::string many;
    for (int i = 0; i < 30; ++i) {
      many += "ñ";
    }
    const std::string cut = CleanRoomText(many, 48);
    EXPECT_TRUE(cut.size() == 48 && IsRoomText(cut, 48, false));
    EXPECT_TRUE(CleanRoomText(std::string(47, 'a') + " b", 48) == std::string(47, 'a')); // el corte deja un espacio al final, que se quita
    EXPECT_TRUE(CleanRoomText("\xFF\xFESala\xC3", 48) == "Sala" && CleanRoomText("\x01\x02 ", 48).empty());
    EXPECT_TRUE(IsGameTag("noTrace") && !IsGameTag("") && !IsGameTag(std::string(33, 'a')) && !IsGameTag("a\x01"));
    RoomListing listing = Listing();
    EXPECT_TRUE(IsValidListing(listing, 3));
    listing.capacity = 5;
    EXPECT_TRUE(!IsValidListing(listing, 3) && IsValidListing(listing, 4));
    listing.capacity = 1;
    EXPECT_TRUE(!IsValidListing(listing, 3));
    listing = Listing(" Sala");
    EXPECT_TRUE(!IsValidListing(listing, 3));
    listing = Listing();
    listing.level.clear();
    listing.mode.clear();
    EXPECT_TRUE(IsValidListing(listing, 3));
    EXPECT_TRUE(ReasonText("Hola", "x") == "Hola" && ReasonText("", "x") == "x" && ReasonText(std::string(201, 'a'), "x") == "x" && ReasonText("a\x01", "x") == "x");
  }

  // Códigos de sala: forma, ida y vuelta, mayúsculas, guiones e I/L/O; un símbolo mal o dos cambiados no valen.
  void TestRoomIds() {
    std::printf("room ids\n");
    std::mt19937 random(7);
    for (int round = 0; round < 300; ++round) {
      RoomId id{};
      for (std::uint8_t &byte : id) {
        byte = static_cast<std::uint8_t>(random() & 0xFF);
      }
      const std::string text = RoomIdText(id);
      bool shape = text.size() == RoomIdSymbols + 3;
      for (std::size_t i = 0; shape && i < text.size(); ++i) {
        shape = (i % 5 == 4) ? text[i] == '-' : std::string_view("0123456789ABCDEFGHJKMNPQRSTVWXYZ").find(text[i]) != std::string_view::npos;
      }
      EXPECT_TRUE(shape);
      const auto read = RoomIdFromText(text);
      EXPECT_TRUE(read && *read == id);
      std::string loose;
      for (const char c : text) {
        if (c == '-') {
          loose += ' ';
        } else if (c == '1') {
          loose += 'l';
        } else if (c == '0') {
          loose += 'O';
        } else {
          loose += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        }
      }
      EXPECT_TRUE(RoomIdFromText(loose) == read);
      std::string compact;
      for (const char c : text) {
        if (c != '-') {
          compact += c;
        }
      }
      for (std::size_t i = 0; i < compact.size(); ++i) {
        std::string typo = compact;
        typo[i] = typo[i] == 'A' ? 'B' : 'A';
        EXPECT_TRUE(!RoomIdFromText(typo).has_value());
        if (i + 1 < compact.size() && compact[i] != compact[i + 1]) {
          std::string swapped = compact;
          std::swap(swapped[i], swapped[i + 1]);
          EXPECT_TRUE(!RoomIdFromText(swapped).has_value());
        }
      }
    }
    EXPECT_TRUE(!RoomIdFromText("ABCD-EFGH-JKMN").has_value() && !RoomIdFromText("ABCD-EFGH-JKMN-PQR").has_value() &&
                !RoomIdFromText("ABCD-EFGH-JKMN-PQRST").has_value() && !RoomIdFromText("ABCD-EFGH-JKMN-PQRU").has_value() && !RoomIdFromText("").has_value());
  }

  void TestSecretsAndTexts() {
    std::printf("secrets and refusal texts\n");
    const RoomSecret a = Secret(1);
    RoomSecret b = a;
    EXPECT_TRUE(SameSecret(a, b));
    b.back() ^= 1;
    EXPECT_TRUE(!SameSecret(a, b));
    b = a;
    b.front() ^= 0x80;
    EXPECT_TRUE(!SameSecret(a, b));
    const std::string_view fallback = RefusalText(static_cast<RoomRefusal>(200));
    for (int code = 1; code <= 17; ++code) {
      const std::string_view text = RefusalText(static_cast<RoomRefusal>(code));
      EXPECT_TRUE(!text.empty() && text != fallback && IsRoomText(text, RoomReasonBytes, false));
    }
    EXPECT_TRUE(RefusalText(RoomRefusal::RoomFull) == "La sala está llena" && RefusalText(RoomRefusal::Slow) == "La conexión no recibe los mensajes a tiempo" &&
                RefusalText(RoomRefusal::TooLarge) == "Llegó un mensaje dañado o fuera de los límites");
  }

  // Cuerpos al azar y tramas buenas estropeadas: nada rompe, y lo que se acepta cumple sus reglas.
  void TestFuzz() {
    std::printf("fuzz\n");
    std::mt19937 random(2026);
    std::vector<std::string> samples;
    HelloMessage hello;
    hello.game = {"noTrace", 14};
    samples.push_back(Encode(hello));
    WelcomeMessage welcome;
    welcome.terms = {5, 20, 3, 600000, 65536};
    samples.push_back(Encode(welcome));
    RoomsMessage rooms;
    RoomSummary summary;
    summary.name = "Sala";
    summary.capacity = 4;
    summary.players = 2;
    rooms.page.rooms = {summary, summary};
    samples.push_back(Encode(rooms));
    PublishMessage publish;
    publish.listing = Listing();
    samples.push_back(Encode(publish));
    UpdateMessage update;
    update.listing = Listing();
    samples.push_back(Encode(update));
    KickMessage kick;
    kick.reason = "Fuera";
    samples.push_back(Encode(kick));
    samples.push_back(EncodeData(0, "\x01xyz"));
    std::size_t accepted = 0;
    for (int round = 0; round < 100000; ++round) {
      std::string bytes;
      if (round % 2 == 0) {
        bytes.resize(random() % 300);
        for (char &byte : bytes) {
          byte = static_cast<char>(random() & 0xFF);
        }
      } else {
        bytes = samples[random() % samples.size()];
        const int changes = 1 + static_cast<int>(random() % 4);
        for (int i = 0; i < changes && !bytes.empty(); ++i) {
          bytes[random() % bytes.size()] = static_cast<char>(random() & 0xFF);
        }
        if (random() % 4 == 0) {
          bytes.resize(random() % (bytes.size() + 1));
        }
      }
      const FramePiece piece = CutFrame(bytes, 1024);
      if (piece.cut != FrameCut::Complete) {
        continue;
      }
      const std::string_view body = piece.body;
      HelloMessage helloRead;
      RoomRefusal refusal = RoomRefusal::BadRequest;
      if (Decode(body, helloRead, refusal)) {
        ++accepted;
        EXPECT_TRUE(IsGameTag(helloRead.game.tag) && helloRead.flags == 0);
      }
      RoomsMessage roomsRead;
      if (Decode(body, roomsRead)) {
        ++accepted;
        for (const RoomSummary &room : roomsRead.page.rooms) {
          EXPECT_TRUE(IsRoomText(room.name, RoomNameBytes, false) && room.players <= room.capacity);
        }
      }
      WelcomeMessage welcomeRead;
      PublishMessage publishRead;
      UpdateMessage updateRead;
      KickMessage kickRead;
      ListMessage listRead;
      RefusedMessage refusedRead;
      accepted += Decode(body, welcomeRead) + Decode(body, publishRead) + Decode(body, updateRead) + Decode(body, kickRead) + Decode(body, listRead) +
                  Decode(body, refusedRead) + DecodeData(body).has_value();
    }
    std::printf("  %zu cuerpos aceptados de 100000 intentos\n", accepted);
    EXPECT_TRUE(accepted > 0); // las tramas estropeadas a veces siguen siendo válidas: el bucle recorrió también ese camino
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false); // la prueba negativa comprueba que un fallo se ve
  }
  TestFrames();
  TestHello();
  TestMessages();
  TestData();
  TestTexts();
  TestRoomIds();
  TestSecretsAndTexts();
  TestFuzz();
  return TestSupport::Result();
}
