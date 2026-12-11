#include "Network/RoomProtocol.h"

#include "NetworkText.h"

#include <algorithm>

namespace Network {
  namespace {
    constexpr std::string_view ALPHABET = "0123456789ABCDEFGHJKMNPQRSTVWXYZ"; // base 32 de Crockford, el de RoomCode: sin I, L, O ni U
    constexpr std::size_t GROUP = 4; // símbolos entre guiones
    constexpr std::size_t CODE_BYTES = RoomIdBytes + 2; // el identificador y su comprobación de 16 bits
    constexpr std::uint16_t CRC16 = 0x1021; // CRC-16/CCITT: detecta un símbolo mal escrito y dos vecinos cambiados
    constexpr std::uint8_t LIST_WAITING_ONLY = 0x01; // bit de ListQuery::waitingOnly; los demás van a 0
    constexpr std::size_t TEXT_FIELD_BYTES = 255; // lo que cabe en un texto con su longitud en un byte

    // Un cuerpo de mensaje que se va escribiendo, con los enteros en big-endian.
    class Writer {
    public:
      void U8(std::uint8_t value) { bytes_.push_back(static_cast<char>(value)); }

      void U16(std::uint16_t value) {
        U8(static_cast<std::uint8_t>(value >> 8));
        U8(static_cast<std::uint8_t>(value & 0xFF));
      }

      void U32(std::uint32_t value) {
        for (int shift = 24; shift >= 0; shift -= 8) {
          U8(static_cast<std::uint8_t>((value >> shift) & 0xFF));
        }
      }

      void Raw(std::string_view value) { bytes_.append(value); }

      // Texto con su longitud en un byte; lo que pase de limit se corta sin partir caracteres.
      void Str(std::string_view value, std::size_t limit) {
        const std::string cut = value.size() > limit ? Text::TruncateUtf8(value, limit) : std::string(value);
        U8(static_cast<std::uint8_t>(cut.size()));
        Raw(cut);
      }

      template <std::size_t N> void Bytes(const std::array<std::uint8_t, N> &value) { bytes_.append(reinterpret_cast<const char *>(value.data()), N); }

      // La trama completa: longitud (tipo y cuerpo), tipo y cuerpo.
      std::string Frame(RoomFrame type) const {
        std::string frame;
        frame.reserve(RoomHeaderBytes + bytes_.size());
        const std::size_t length = bytes_.size() + 1;
        for (int shift = 24; shift >= 0; shift -= 8) {
          frame.push_back(static_cast<char>((length >> shift) & 0xFF));
        }
        frame.push_back(static_cast<char>(type));
        frame += bytes_;
        return frame;
      }

    private:
      std::string bytes_;
    };

    // Lee un cuerpo de principio a fin; una lectura que no cabe deja el lector en fallo y las siguientes no leen nada.
    class Reader {
    public:
      explicit Reader(std::string_view bytes) : rest_(bytes) {}

      bool U8(std::uint8_t &value) {
        if (!ok_ || rest_.empty()) {
          return Fail();
        }
        value = static_cast<std::uint8_t>(rest_.front());
        rest_.remove_prefix(1);
        return true;
      }

      bool U16(std::uint16_t &value) {
        std::uint8_t high = 0, low = 0;
        if (!U8(high) || !U8(low)) {
          return false;
        }
        value = static_cast<std::uint16_t>((high << 8) | low);
        return true;
      }

      bool U32(std::uint32_t &value) {
        value = 0;
        for (int i = 0; i < 4; ++i) {
          std::uint8_t byte = 0;
          if (!U8(byte)) {
            return false;
          }
          value = (value << 8) | byte;
        }
        return true;
      }

      // Texto con su longitud en un byte; falla si pasa de limit o se acaba el cuerpo.
      bool Str(std::string &value, std::size_t limit) {
        std::uint8_t size = 0;
        if (!U8(size) || size > limit || rest_.size() < size) {
          return Fail();
        }
        value.assign(rest_.substr(0, size));
        rest_.remove_prefix(size);
        return true;
      }

      template <std::size_t N> bool Bytes(std::array<std::uint8_t, N> &value) {
        if (!ok_ || rest_.size() < N) {
          return Fail();
        }
        std::copy_n(reinterpret_cast<const std::uint8_t *>(rest_.data()), N, value.begin());
        rest_.remove_prefix(N);
        return true;
      }

      bool End() const { return ok_ && rest_.empty(); } // todo leído y nada de más: un cuerpo con bytes extra es otro mensaje

    private:
      bool Fail() {
        ok_ = false;
        return false;
      }

      std::string_view rest_;
      bool ok_ = true;
    };

    // Código de un carácter UTF-8 que Text::Utf8Sequence ya dio por válido.
    std::uint32_t CodePoint(std::string_view text, std::size_t at, std::size_t length) {
      const auto lead = static_cast<unsigned char>(text[at]);
      std::uint32_t code = length == 1 ? lead : length == 2 ? (lead & 0x1Fu) : length == 3 ? (lead & 0x0Fu) : (lead & 0x07u);
      for (std::size_t i = 1; i < length; ++i) {
        code = (code << 6) | (static_cast<unsigned char>(text[at + i]) & 0x3Fu);
      }
      return code;
    }

    // Lo que un nombre no puede llevar: controles, saltos, marcas de dirección, invisibles, rellenos y no caracteres.
    bool Hidden(std::uint32_t code) {
      return code < 0x20 || (code >= 0x7F && code <= 0x9F) || code == 0xAD || code == 0x115F || code == 0x1160 || code == 0x3164 || code == 0xFFA0 ||
             (code >= 0x200B && code <= 0x200F) || (code >= 0x2028 && code <= 0x202E) || (code >= 0x2060 && code <= 0x206F) || code == 0xFEFF ||
             (code >= 0xFFF0 && code <= 0xFFFF) || (code >= 0xE0000 && code <= 0xE007F);
    }

    bool Space(std::uint32_t code) {
      return code == 0x20 || code == 0xA0 || code == 0x1680 || (code >= 0x2000 && code <= 0x200A) || code == 0x202F || code == 0x205F || code == 0x3000;
    }

    // El texto sin espacios en los extremos; text debe ser UTF-8 válido.
    std::string TrimSpaces(std::string_view text) {
      std::size_t first = text.size(), last = 0;
      for (std::size_t at = 0; at < text.size();) {
        const std::size_t length = Text::Utf8Sequence(text, at);
        if (length == 0) {
          break;
        }
        if (!Space(CodePoint(text, at, length))) {
          first = std::min(first, at);
          last = at + length;
        }
        at += length;
      }
      return first >= last ? std::string() : std::string(text.substr(first, last - first));
    }

    std::uint16_t Crc16(const std::uint8_t *bytes, std::size_t size) {
      std::uint16_t crc = 0xFFFF;
      for (std::size_t i = 0; i < size; ++i) {
        crc = static_cast<std::uint16_t>(crc ^ (bytes[i] << 8));
        for (int bit = 0; bit < 8; ++bit) {
          crc = static_cast<std::uint16_t>((crc & 0x8000) != 0 ? ((crc << 1) ^ CRC16) : (crc << 1));
        }
      }
      return crc;
    }

    // Un motivo que cabe en una trama: como mucho RoomReasonBytes, sin partir caracteres.
    std::string Reason(std::string_view reason) { return Text::TruncateUtf8(reason, RoomReasonBytes); }

    bool Phase(std::uint8_t value, RoomPhase &phase) {
      if (value > static_cast<std::uint8_t>(RoomPhase::Playing)) {
        return false;
      }
      phase = static_cast<RoomPhase>(value);
      return true;
    }

    bool Flag(std::uint8_t value, bool &flag) {
      if (value > 1) {
        return false;
      }
      flag = value == 1;
      return true;
    }

    // Lo común de Publish y Update: los textos y la fase tal como viajan; su validez la mira quien los usa.
    void WriteListing(Writer &writer, const RoomListing &listing, bool capacity) {
      writer.Str(listing.name, TEXT_FIELD_BYTES);
      if (capacity) {
        writer.U8(listing.capacity);
      }
      writer.Str(listing.level, TEXT_FIELD_BYTES);
      writer.Str(listing.mode, TEXT_FIELD_BYTES);
      writer.U8(static_cast<std::uint8_t>(listing.phase));
      writer.U8(listing.listed ? 1 : 0);
    }

    bool ReadListing(Reader &reader, RoomListing &listing, bool capacity) {
      std::uint8_t phase = 0, listed = 0;
      if (!reader.Str(listing.name, TEXT_FIELD_BYTES) || (capacity && !reader.U8(listing.capacity)) || !reader.Str(listing.level, TEXT_FIELD_BYTES) ||
          !reader.Str(listing.mode, TEXT_FIELD_BYTES) || !reader.U8(phase) || !reader.U8(listed)) {
        return false;
      }
      return Phase(phase, listing.phase) && Flag(listed, listing.listed);
    }

    // Saludo y bienvenida empiezan igual: la marca y la versión.
    bool Greeting(std::string_view body, std::string_view &rest, bool &otherVersion) {
      otherVersion = false;
      if (body.size() < RoomMagic.size() + 1 || body.substr(0, RoomMagic.size()) != RoomMagic) {
        return false;
      }
      if (static_cast<std::uint8_t>(body[RoomMagic.size()]) != RoomProtocolVersion) {
        otherVersion = true; // la versión se mira antes que el tamaño: otra puede traer más campos
        return false;
      }
      rest = body.substr(RoomMagic.size() + 1);
      return true;
    }
  } // namespace

  std::string Encode(const HelloMessage &message) {
    Writer writer;
    writer.Raw(RoomMagic);
    writer.U8(RoomProtocolVersion);
    writer.U8(static_cast<std::uint8_t>(message.role));
    writer.Str(message.game.tag, GameTagBytes);
    writer.U32(message.game.protocol);
    writer.U8(message.flags);
    return writer.Frame(RoomFrame::Hello);
  }

  std::string Encode(const WelcomeMessage &message) {
    Writer writer;
    writer.Raw(RoomMagic);
    writer.U8(RoomProtocolVersion);
    writer.U8(message.terms.heartbeatSeconds);
    writer.U8(message.terms.deadSeconds);
    writer.U8(message.terms.maxGuests);
    writer.U32(message.terms.ownerFrameBytes);
    writer.U32(message.terms.guestFrameBytes);
    return writer.Frame(RoomFrame::Welcome);
  }

  std::string Encode(const RefusedMessage &message) {
    Writer writer;
    writer.U8(static_cast<std::uint8_t>(message.code));
    writer.Str(Reason(message.reason), RoomReasonBytes);
    return writer.Frame(RoomFrame::Refused);
  }

  std::string Encode(const PingMessage &message) {
    Writer writer;
    writer.U32(message.nonce);
    return writer.Frame(RoomFrame::Ping);
  }

  std::string Encode(const PongMessage &message) {
    Writer writer;
    writer.U32(message.nonce);
    return writer.Frame(RoomFrame::Pong);
  }

  std::string Encode(const ListMessage &message) {
    Writer writer;
    writer.U16(message.query.offset);
    writer.U8(message.query.limit);
    writer.U8(message.query.waitingOnly ? LIST_WAITING_ONLY : 0);
    return writer.Frame(RoomFrame::List);
  }

  std::string Encode(const RoomsMessage &message) {
    Writer writer;
    const std::size_t count = std::min(message.page.rooms.size(), RoomPageMax);
    writer.U16(message.page.offset);
    writer.U16(message.page.total);
    writer.U16(message.page.otherVersions);
    writer.U8(static_cast<std::uint8_t>(count));
    for (std::size_t i = 0; i < count; ++i) {
      const RoomSummary &room = message.page.rooms[i];
      writer.Bytes(room.id);
      writer.Str(room.name, RoomNameBytes);
      writer.U8(room.players);
      writer.U8(room.capacity);
      writer.Str(room.level, RoomTextBytes);
      writer.Str(room.mode, RoomTextBytes);
      writer.U8(static_cast<std::uint8_t>(room.phase));
    }
    return writer.Frame(RoomFrame::Rooms);
  }

  std::string Encode(const PublishMessage &message) {
    Writer writer;
    WriteListing(writer, message.listing, true);
    return writer.Frame(RoomFrame::Publish);
  }

  std::string Encode(const PublishedMessage &message) {
    Writer writer;
    writer.Bytes(message.room);
    writer.Bytes(message.secret);
    return writer.Frame(RoomFrame::Published);
  }

  std::string Encode(const UpdateMessage &message) {
    Writer writer;
    writer.Bytes(message.secret);
    WriteListing(writer, message.listing, false);
    return writer.Frame(RoomFrame::Update);
  }

  std::string Encode(const CloseMessage &message) {
    Writer writer;
    writer.Bytes(message.secret);
    writer.Str(Reason(message.reason), RoomReasonBytes);
    return writer.Frame(RoomFrame::Close);
  }

  std::string Encode(const KickMessage &message) {
    Writer writer;
    writer.Bytes(message.secret);
    writer.U8(message.peer);
    writer.Str(Reason(message.reason), RoomReasonBytes);
    return writer.Frame(RoomFrame::Kick);
  }

  std::string Encode(const PeerJoinedMessage &message) {
    Writer writer;
    writer.U8(message.peer);
    return writer.Frame(RoomFrame::PeerJoined);
  }

  std::string Encode(const PeerLeftMessage &message) {
    Writer writer;
    writer.U8(message.peer);
    writer.Str(Reason(message.reason), RoomReasonBytes);
    return writer.Frame(RoomFrame::PeerLeft);
  }

  std::string Encode(const JoinMessage &message) {
    Writer writer;
    writer.Bytes(message.room);
    return writer.Frame(RoomFrame::Join);
  }

  std::string Encode(const JoinedMessage &message) {
    Writer writer;
    writer.U8(message.peer);
    return writer.Frame(RoomFrame::Joined);
  }

  std::string Encode(const LeaveMessage &message) {
    Writer writer;
    writer.Str(Reason(message.reason), RoomReasonBytes);
    return writer.Frame(RoomFrame::Leave);
  }

  std::string Encode(const RoomClosedMessage &message) {
    Writer writer;
    writer.Str(Reason(message.reason), RoomReasonBytes);
    return writer.Frame(RoomFrame::RoomClosed);
  }

  bool Decode(std::string_view body, HelloMessage &message, RoomRefusal &refusal) {
    refusal = RoomRefusal::BadRequest;
    std::string_view rest;
    bool otherVersion = false;
    if (!Greeting(body, rest, otherVersion)) {
      refusal = otherVersion ? RoomRefusal::OtherVersion : RoomRefusal::BadRequest;
      return false;
    }
    Reader reader(rest);
    HelloMessage read;
    std::uint8_t role = 0;
    if (!reader.U8(role) || !reader.Str(read.game.tag, GameTagBytes) || !reader.U32(read.game.protocol) || !reader.U8(read.flags) || !reader.End()) {
      return false;
    }
    if (role < static_cast<std::uint8_t>(ClientRole::Browser) || role > static_cast<std::uint8_t>(ClientRole::Guest) || read.flags != 0 || !IsGameTag(read.game.tag)) {
      return false;
    }
    read.role = static_cast<ClientRole>(role);
    message = std::move(read);
    return true;
  }

  bool Decode(std::string_view body, WelcomeMessage &message) {
    std::string_view rest;
    bool otherVersion = false;
    if (!Greeting(body, rest, otherVersion)) {
      return false;
    }
    Reader reader(rest);
    ServerTerms terms;
    if (!reader.U8(terms.heartbeatSeconds) || !reader.U8(terms.deadSeconds) || !reader.U8(terms.maxGuests) || !reader.U32(terms.ownerFrameBytes) ||
        !reader.U32(terms.guestFrameBytes) || !reader.End()) {
      return false;
    }
    if (terms.heartbeatSeconds == 0 || terms.deadSeconds <= terms.heartbeatSeconds || terms.maxGuests == 0 || terms.ownerFrameBytes <= RoomHeaderBytes + 1 ||
        terms.guestFrameBytes <= RoomHeaderBytes + 1) {
      return false;
    }
    message.terms = terms;
    return true;
  }

  bool Decode(std::string_view body, RefusedMessage &message) {
    Reader reader(body);
    std::uint8_t code = 0;
    RefusedMessage read;
    if (!reader.U8(code) || code == 0 || !reader.Str(read.reason, RoomReasonBytes) || !reader.End()) {
      return false;
    }
    read.code = static_cast<RoomRefusal>(code); // un código que el cliente no conoce se enseña con el motivo que trae
    message = std::move(read);
    return true;
  }

  bool Decode(std::string_view body, PingMessage &message) {
    Reader reader(body);
    return reader.U32(message.nonce) && reader.End();
  }

  bool Decode(std::string_view body, PongMessage &message) {
    Reader reader(body);
    return reader.U32(message.nonce) && reader.End();
  }

  bool Decode(std::string_view body, ListMessage &message) {
    Reader reader(body);
    ListQuery query;
    std::uint8_t flags = 0;
    if (!reader.U16(query.offset) || !reader.U8(query.limit) || !reader.U8(flags) || !reader.End()) {
      return false;
    }
    if (query.limit == 0 || query.limit > RoomPageMax || (flags & ~LIST_WAITING_ONLY) != 0) {
      return false;
    }
    query.waitingOnly = (flags & LIST_WAITING_ONLY) != 0;
    message.query = query;
    return true;
  }

  bool Decode(std::string_view body, RoomsMessage &message) {
    Reader reader(body);
    ListPage page;
    std::uint8_t count = 0;
    if (!reader.U16(page.offset) || !reader.U16(page.total) || !reader.U16(page.otherVersions) || !reader.U8(count) || count > RoomPageMax) {
      return false;
    }
    for (std::uint8_t i = 0; i < count; ++i) {
      RoomSummary room;
      std::uint8_t phase = 0;
      if (!reader.Bytes(room.id) || !reader.Str(room.name, RoomNameBytes) || !reader.U8(room.players) || !reader.U8(room.capacity) ||
          !reader.Str(room.level, RoomTextBytes) || !reader.Str(room.mode, RoomTextBytes) || !reader.U8(phase) || !Phase(phase, room.phase)) {
        return false;
      }
      if (!IsRoomText(room.name, RoomNameBytes, false) || !IsRoomText(room.level, RoomTextBytes, true) || !IsRoomText(room.mode, RoomTextBytes, true) ||
          room.capacity == 0 || room.players > room.capacity) {
        return false;
      }
      page.rooms.push_back(std::move(room));
    }
    if (!reader.End()) {
      return false;
    }
    message.page = std::move(page);
    return true;
  }

  bool Decode(std::string_view body, PublishMessage &message) {
    Reader reader(body);
    RoomListing listing;
    if (!ReadListing(reader, listing, true) || !reader.End()) {
      return false;
    }
    message.listing = std::move(listing);
    return true;
  }

  bool Decode(std::string_view body, PublishedMessage &message) {
    Reader reader(body);
    PublishedMessage read;
    if (!reader.Bytes(read.room) || !reader.Bytes(read.secret) || !reader.End()) {
      return false;
    }
    message = read;
    return true;
  }

  bool Decode(std::string_view body, UpdateMessage &message) {
    Reader reader(body);
    UpdateMessage read;
    if (!reader.Bytes(read.secret) || !ReadListing(reader, read.listing, false) || !reader.End()) {
      return false;
    }
    message = std::move(read);
    return true;
  }

  bool Decode(std::string_view body, CloseMessage &message) {
    Reader reader(body);
    CloseMessage read;
    if (!reader.Bytes(read.secret) || !reader.Str(read.reason, RoomReasonBytes) || !reader.End()) {
      return false;
    }
    message = std::move(read);
    return true;
  }

  bool Decode(std::string_view body, KickMessage &message) {
    Reader reader(body);
    KickMessage read;
    if (!reader.Bytes(read.secret) || !reader.U8(read.peer) || !reader.Str(read.reason, RoomReasonBytes) || !reader.End()) {
      return false;
    }
    message = std::move(read);
    return true;
  }

  bool Decode(std::string_view body, PeerJoinedMessage &message) {
    Reader reader(body);
    return reader.U8(message.peer) && reader.End();
  }

  bool Decode(std::string_view body, PeerLeftMessage &message) {
    Reader reader(body);
    PeerLeftMessage read;
    if (!reader.U8(read.peer) || !reader.Str(read.reason, RoomReasonBytes) || !reader.End()) {
      return false;
    }
    message = std::move(read);
    return true;
  }

  bool Decode(std::string_view body, JoinMessage &message) {
    Reader reader(body);
    JoinMessage read;
    if (!reader.Bytes(read.room) || !reader.End()) {
      return false;
    }
    message = read;
    return true;
  }

  bool Decode(std::string_view body, JoinedMessage &message) {
    Reader reader(body);
    return reader.U8(message.peer) && reader.End();
  }

  bool Decode(std::string_view body, LeaveMessage &message) {
    Reader reader(body);
    LeaveMessage read;
    if (!reader.Str(read.reason, RoomReasonBytes) || !reader.End()) {
      return false;
    }
    message = std::move(read);
    return true;
  }

  bool Decode(std::string_view body, RoomClosedMessage &message) {
    Reader reader(body);
    RoomClosedMessage read;
    if (!reader.Str(read.reason, RoomReasonBytes) || !reader.End()) {
      return false;
    }
    message = std::move(read);
    return true;
  }

  std::string EncodeData(std::uint8_t peer, std::string_view packed) {
    std::string frame;
    frame.reserve(RoomHeaderBytes + 1 + packed.size());
    const std::size_t length = packed.size() + 2;
    for (int shift = 24; shift >= 0; shift -= 8) {
      frame.push_back(static_cast<char>((length >> shift) & 0xFF));
    }
    frame.push_back(static_cast<char>(RoomFrame::Data));
    frame.push_back(static_cast<char>(peer));
    frame.append(packed);
    return frame;
  }

  std::optional<std::pair<std::uint8_t, std::string_view>> DecodeData(std::string_view body) {
    if (body.size() < 2) {
      return std::nullopt; // sin cuerpo de LanTransport no es un mensaje
    }
    return std::pair<std::uint8_t, std::string_view>(static_cast<std::uint8_t>(body.front()), body.substr(1));
  }

  FramePiece CutFrame(std::string_view bytes, std::size_t limit) {
    FramePiece piece;
    if (bytes.size() < 4) {
      return piece;
    }
    std::size_t length = 0;
    for (std::size_t i = 0; i < 4; ++i) {
      length = (length << 8) | static_cast<unsigned char>(bytes[i]);
    }
    if (length == 0) {
      piece.cut = FrameCut::Empty;
      return piece;
    }
    if (length > limit || 4 + length > limit) {
      piece.cut = FrameCut::TooLarge; // con la cabecera basta: no se espera al resto ni se reserva nada
      return piece;
    }
    if (bytes.size() < 4 + length) {
      return piece;
    }
    piece.cut = FrameCut::Complete;
    piece.type = static_cast<RoomFrame>(static_cast<unsigned char>(bytes[4]));
    piece.body = bytes.substr(RoomHeaderBytes, length - 1);
    piece.size = 4 + length;
    return piece;
  }

  bool IsGameTag(std::string_view tag) { return !tag.empty() && tag.size() <= GameTagBytes && Text::IsPrintableUtf8(tag); }

  bool IsRoomText(std::string_view text, std::size_t bytes, bool allowEmpty) {
    if (text.size() > bytes) {
      return false;
    }
    if (text.empty()) {
      return allowEmpty;
    }
    std::uint32_t first = 0, last = 0;
    for (std::size_t at = 0; at < text.size();) {
      const std::size_t length = Text::Utf8Sequence(text, at);
      if (length == 0) {
        return false;
      }
      const std::uint32_t code = CodePoint(text, at, length);
      if (Hidden(code)) {
        return false;
      }
      if (at == 0) {
        first = code;
      }
      last = code;
      at += length;
    }
    return !Space(first) && !Space(last);
  }

  std::string CleanRoomText(std::string_view text, std::size_t bytes) {
    std::string kept;
    kept.reserve(text.size());
    for (std::size_t at = 0; at < text.size();) {
      const std::size_t length = Text::Utf8Sequence(text, at);
      if (length == 0) {
        ++at; // un byte que no forma un carácter: fuera
        continue;
      }
      if (!Hidden(CodePoint(text, at, length))) {
        kept.append(text.substr(at, length));
      }
      at += length;
    }
    return TrimSpaces(Text::TruncateUtf8(TrimSpaces(kept), bytes));
  }

  bool IsValidListing(const RoomListing &listing, std::uint8_t maxGuests) {
    return IsRoomText(listing.name, RoomNameBytes, false) && IsRoomText(listing.level, RoomTextBytes, true) && IsRoomText(listing.mode, RoomTextBytes, true) &&
           listing.capacity >= 2 && listing.capacity <= 1 + maxGuests && listing.phase <= RoomPhase::Playing;
  }

  std::string ReasonText(std::string_view reason, std::string_view fallback) {
    if (reason.empty() || reason.size() > RoomReasonBytes || !Text::IsPrintableUtf8(reason)) {
      return std::string(fallback);
    }
    return std::string(reason);
  }

  std::string RoomIdText(const RoomId &room) {
    std::array<std::uint8_t, CODE_BYTES> bytes{};
    std::copy(room.begin(), room.end(), bytes.begin());
    const std::uint16_t check = Crc16(room.data(), room.size());
    bytes[RoomIdBytes] = static_cast<std::uint8_t>(check >> 8);
    bytes[RoomIdBytes + 1] = static_cast<std::uint8_t>(check & 0xFF);
    std::string code;
    std::uint32_t buffer = 0;
    int bits = 0;
    std::size_t produced = 0;
    for (const std::uint8_t byte : bytes) {
      buffer = (buffer << 8) | byte;
      bits += 8;
      while (bits >= 5) {
        bits -= 5;
        if (produced > 0 && produced % GROUP == 0) {
          code.push_back('-');
        }
        code.push_back(ALPHABET[(buffer >> bits) & 0x1F]);
        ++produced;
      }
      buffer &= (1u << bits) - 1u; // solo quedan los bits aún sin escribir
    }
    return code;
  }

  std::optional<RoomId> RoomIdFromText(std::string_view text) {
    std::array<std::uint8_t, CODE_BYTES> bytes{};
    std::size_t count = 0, filled = 0;
    std::uint32_t buffer = 0;
    int bits = 0;
    for (const char raw : text) {
      if (raw == '-' || raw == ' ' || raw == '\t') {
        continue;
      }
      char symbol = raw >= 'a' && raw <= 'z' ? static_cast<char>(raw - 'a' + 'A') : raw;
      if (symbol == 'I' || symbol == 'L') {
        symbol = '1'; // se confunden al leer o al dictar, como en RoomCode
      } else if (symbol == 'O') {
        symbol = '0';
      }
      const std::size_t value = ALPHABET.find(symbol);
      if (value == std::string_view::npos || ++count > RoomIdSymbols) {
        return std::nullopt;
      }
      buffer = (buffer << 5) | static_cast<std::uint32_t>(value);
      bits += 5;
      if (bits >= 8) {
        bits -= 8;
        bytes[filled++] = static_cast<std::uint8_t>((buffer >> bits) & 0xFF);
        buffer &= (1u << bits) - 1u;
      }
    }
    if (count != RoomIdSymbols) {
      return std::nullopt;
    }
    RoomId room{};
    std::copy_n(bytes.begin(), RoomIdBytes, room.begin());
    const std::uint16_t check = static_cast<std::uint16_t>((bytes[RoomIdBytes] << 8) | bytes[RoomIdBytes + 1]);
    if (Crc16(room.data(), room.size()) != check) {
      return std::nullopt;
    }
    return room;
  }

  bool SameSecret(const RoomSecret &a, const RoomSecret &b) {
    std::uint8_t difference = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
      difference = static_cast<std::uint8_t>(difference | (a[i] ^ b[i]));
    }
    return difference == 0;
  }

  std::string_view RefusalText(RoomRefusal code) {
    switch (code) {
      case RoomRefusal::BadRequest:
        return "El punto de encuentro no entendió la petición";
      case RoomRefusal::OtherVersion:
        return "El punto de encuentro usa otra versión: actualiza el juego";
      case RoomRefusal::GameNotServed:
        return "Este punto de encuentro no sirve este juego";
      case RoomRefusal::ServerFull:
        return "El punto de encuentro está lleno: prueba en un rato";
      case RoomRefusal::AddressBusy:
        return "Demasiadas conexiones o salas desde tu red";
      case RoomRefusal::RateLimited:
        return "Demasiadas peticiones seguidas: espera un momento";
      case RoomRefusal::RoomNotFound:
        return "No hay ninguna sala con ese código, o ya se cerró";
      case RoomRefusal::RoomFull:
        return "La sala está llena";
      case RoomRefusal::RoomPlaying:
        return "La partida ya empezó";
      case RoomRefusal::OtherGameVersion:
        return "La sala es de otra versión del juego";
      case RoomRefusal::NotOwner:
        return "Solo el dueño puede cambiar la sala";
      case RoomRefusal::BadText:
        return "El nombre de la sala no es válido";
      case RoomRefusal::ServerBusy:
        return "El punto de encuentro va al límite: prueba en un rato";
      case RoomRefusal::Shutdown:
        return "El punto de encuentro se está reiniciando";
      case RoomRefusal::TimedOut:
        return "Se agotó el plazo con el punto de encuentro";
      case RoomRefusal::TooLarge:
        return "Llegó un mensaje dañado o fuera de los límites";
      case RoomRefusal::Slow:
        return "La conexión no recibe los mensajes a tiempo";
    }
    return "El punto de encuentro rechazó la petición";
  }
} // namespace Network
