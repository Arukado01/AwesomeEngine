#include "RoomServer/Sockets.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <chrono>
#include <climits>
#include <cstring>
#include <thread>

namespace AeRooms::Net {
  namespace {
#if defined(_WIN32)
    using Native = SOCKET;
    using Length = int;
    using PollEntry = WSAPOLLFD;
    constexpr int NO_SIGNAL = 0; // Windows no envía señales por escribir en una conexión cerrada

    Native Raw(Handle socket) { return static_cast<SOCKET>(socket); }
    Handle Wrap(Native socket) { return socket == INVALID_SOCKET ? Invalid : static_cast<Handle>(socket); }
    int LastError() { return WSAGetLastError(); }
    bool Again(int error) { return error == WSAEWOULDBLOCK || error == WSAEINTR; }
    bool InProgress(int error) { return error == WSAEWOULDBLOCK || error == WSAEINPROGRESS; }
    int CloseNative(Native socket) { return closesocket(socket); }
    int SystemPoll(PollEntry *entries, std::size_t count, int timeout) { return WSAPoll(entries, static_cast<ULONG>(count), timeout); }

    bool NonBlocking(Native socket) {
      u_long mode = 1;
      return ioctlsocket(socket, FIONBIO, &mode) == 0;
    }
#else
    using Native = int;
    using Length = socklen_t;
    using PollEntry = pollfd;
#ifdef MSG_NOSIGNAL
    constexpr int NO_SIGNAL = MSG_NOSIGNAL; // escribir en una conexión cerrada no mata el proceso con SIGPIPE
#else
    constexpr int NO_SIGNAL = 0;
#endif

    Native Raw(Handle socket) { return static_cast<int>(socket); }
    Handle Wrap(Native socket) { return socket < 0 ? Invalid : static_cast<Handle>(socket); }
    int LastError() { return errno; }
    bool Again(int error) { return error == EAGAIN || error == EWOULDBLOCK || error == EINTR; }
    bool InProgress(int error) { return error == EINPROGRESS || error == EINTR; }
    int CloseNative(Native socket) { return ::close(socket); }
    int SystemPoll(PollEntry *entries, std::size_t count, int timeout) { return ::poll(entries, static_cast<nfds_t>(count), timeout); }

    // No bloqueante y sin pasar a los procesos hijos.
    bool NonBlocking(Native socket) {
      const int flags = fcntl(socket, F_GETFL, 0);
      if (flags < 0 || fcntl(socket, F_SETFL, flags | O_NONBLOCK) < 0) {
        return false;
      }
      return fcntl(socket, F_SETFD, FD_CLOEXEC) == 0;
    }
#endif

    sockaddr_in Endpoint(std::uint32_t address, std::uint16_t port) {
      sockaddr_in endpoint;
      std::memset(&endpoint, 0, sizeof endpoint);
      endpoint.sin_family = AF_INET;
      endpoint.sin_port = htons(port);
      endpoint.sin_addr.s_addr = htonl(address);
      return endpoint;
    }

    void Option(Native socket, int level, int name, int value) {
      (void)setsockopt(socket, level, name, reinterpret_cast<const char *>(&value), sizeof value); // mejor esfuerzo: un sistema sin la opción sigue igual
    }

    // Espera a que termine una conexión saliente: select en Windows (WSAPoll no avisa de un rechazo) y poll en POSIX.
    bool WaitConnected(Native socket, int timeoutMilliseconds) {
#if defined(_WIN32)
      fd_set writable, failed;
      FD_ZERO(&writable);
      FD_ZERO(&failed);
      FD_SET(socket, &writable);
      FD_SET(socket, &failed);
      timeval timeout;
      timeout.tv_sec = timeoutMilliseconds / 1000;
      timeout.tv_usec = (timeoutMilliseconds % 1000) * 1000;
      if (select(0, nullptr, &writable, &failed, &timeout) <= 0 || FD_ISSET(socket, &failed)) {
        return false;
      }
#else
      pollfd entry;
      entry.fd = socket;
      entry.events = POLLOUT;
      entry.revents = 0;
      if (::poll(&entry, 1, timeoutMilliseconds) <= 0) {
        return false;
      }
#endif
      int error = 0;
      Length size = sizeof error;
      return getsockopt(socket, SOL_SOCKET, SO_ERROR, reinterpret_cast<char *>(&error), &size) == 0 && error == 0;
    }
  } // namespace

  bool Startup() {
    static const bool ready = [] {
#if defined(_WIN32)
      WSADATA data;
      return WSAStartup(MAKEWORD(2, 2), &data) == 0;
#else
      std::signal(SIGPIPE, SIG_IGN); // una conexión cerrada se ve como error de envío, no como señal
      return true;
#endif
    }();
    return ready;
  }

  std::optional<std::uint32_t> ParseIpv4(std::string_view text) {
    std::uint32_t address = 0;
    std::size_t at = 0;
    for (int part = 0; part < 4; ++part) {
      if (part > 0) {
        if (at >= text.size() || text[at] != '.') {
          return std::nullopt;
        }
        ++at;
      }
      unsigned int value = 0;
      std::size_t digits = 0;
      while (at < text.size() && text[at] >= '0' && text[at] <= '9' && digits < 4) {
        value = value * 10 + static_cast<unsigned int>(text[at] - '0');
        ++at;
        ++digits;
      }
      if (digits == 0 || digits > 3 || value > 255) {
        return std::nullopt;
      }
      address = (address << 8) | value;
    }
    if (at != text.size()) {
      return std::nullopt;
    }
    return address;
  }

  std::string FormatIpv4(std::uint32_t address) {
    return std::to_string((address >> 24) & 0xFF) + "." + std::to_string((address >> 16) & 0xFF) + "." + std::to_string((address >> 8) & 0xFF) + "." +
           std::to_string(address & 0xFF);
  }

  std::optional<std::uint32_t> Resolve(std::string_view host) {
    if (const auto address = ParseIpv4(host)) {
      return address;
    }
    if (host.empty() || host.size() > 253 || !Startup()) {
      return std::nullopt;
    }
    addrinfo hints;
    std::memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo *found = nullptr;
    const std::string name(host);
    if (getaddrinfo(name.c_str(), nullptr, &hints, &found) != 0 || found == nullptr) {
      return std::nullopt;
    }
    std::optional<std::uint32_t> address;
    for (const addrinfo *entry = found; entry != nullptr; entry = entry->ai_next) {
      if (entry->ai_family == AF_INET && entry->ai_addr != nullptr) {
        sockaddr_in endpoint;
        std::memcpy(&endpoint, entry->ai_addr, sizeof endpoint);
        address = ntohl(endpoint.sin_addr.s_addr);
        break;
      }
    }
    freeaddrinfo(found);
    return address;
  }

  Handle Listen(std::uint32_t address, std::uint16_t port, int backlog, std::string &error) {
    if (!Startup()) {
      error = "the system network could not start";
      return Invalid;
    }
    const Native socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (Wrap(socket) == Invalid) {
      error = "socket() failed (" + std::to_string(LastError()) + ")";
      return Invalid;
    }
#if defined(_WIN32)
    Option(socket, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, 1); // en Windows, SO_REUSEADDR dejaría que otro programa robase el puerto
#else
    Option(socket, SOL_SOCKET, SO_REUSEADDR, 1); // un reinicio rápido no espera a que caduquen las conexiones viejas
#endif
    const sockaddr_in endpoint = Endpoint(address, port);
    if (bind(socket, reinterpret_cast<const sockaddr *>(&endpoint), sizeof endpoint) != 0) {
      error = "cannot bind " + FormatIpv4(address) + ":" + std::to_string(port) + " (" + std::to_string(LastError()) + "): is another program using it?";
      CloseNative(socket);
      return Invalid;
    }
    if (::listen(socket, backlog) != 0 || !NonBlocking(socket)) {
      error = "listen() failed (" + std::to_string(LastError()) + ")";
      CloseNative(socket);
      return Invalid;
    }
    return Wrap(socket);
  }

  std::uint16_t LocalPort(Handle socket) {
    sockaddr_in endpoint;
    std::memset(&endpoint, 0, sizeof endpoint);
    Length size = sizeof endpoint;
    if (getsockname(Raw(socket), reinterpret_cast<sockaddr *>(&endpoint), &size) != 0) {
      return 0;
    }
    return ntohs(endpoint.sin_port);
  }

  Handle Accept(Handle listener, std::uint32_t &address) {
    sockaddr_in endpoint;
    std::memset(&endpoint, 0, sizeof endpoint);
    Length size = sizeof endpoint;
    const Native socket = ::accept(Raw(listener), reinterpret_cast<sockaddr *>(&endpoint), &size);
    if (Wrap(socket) == Invalid) {
      return Invalid;
    }
    if (!NonBlocking(socket)) {
      CloseNative(socket);
      return Invalid;
    }
    address = ntohl(endpoint.sin_addr.s_addr);
    return Wrap(socket);
  }

  Handle Connect(std::uint32_t address, std::uint16_t port, int timeoutMilliseconds, std::string &error, std::uint32_t from) {
    if (!Startup()) {
      error = "the system network could not start";
      return Invalid;
    }
    const Native socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (Wrap(socket) == Invalid) {
      error = "socket() failed (" + std::to_string(LastError()) + ")";
      return Invalid;
    }
    if (from != 0) {
      const sockaddr_in local = Endpoint(from, 0);
      if (bind(socket, reinterpret_cast<const sockaddr *>(&local), sizeof local) != 0) {
        error = "cannot bind the local address " + FormatIpv4(from) + " (" + std::to_string(LastError()) + ")";
        CloseNative(socket);
        return Invalid;
      }
    }
    if (!NonBlocking(socket)) {
      error = "cannot make the socket non-blocking";
      CloseNative(socket);
      return Invalid;
    }
    const sockaddr_in endpoint = Endpoint(address, port);
    if (::connect(socket, reinterpret_cast<const sockaddr *>(&endpoint), sizeof endpoint) != 0) {
      if (!InProgress(LastError()) || !WaitConnected(socket, timeoutMilliseconds)) {
        error = "cannot connect to " + FormatIpv4(address) + ":" + std::to_string(port);
        CloseNative(socket);
        return Invalid;
      }
    }
    Option(socket, IPPROTO_TCP, TCP_NODELAY, 1); // las órdenes y las instantáneas salen en cuanto se escriben
    return Wrap(socket);
  }

  void Tune(Handle socket, int sendBuffer) {
    const Native native = Raw(socket);
    Option(native, IPPROTO_TCP, TCP_NODELAY, 1);
    Option(native, SOL_SOCKET, SO_KEEPALIVE, 1);
#if defined(__linux__)
    Option(native, IPPROTO_TCP, TCP_KEEPIDLE, 30); // tras 30 s callada, el núcleo pregunta si sigue ahí
    Option(native, IPPROTO_TCP, TCP_KEEPINTVL, 10);
    Option(native, IPPROTO_TCP, TCP_KEEPCNT, 3);
    Option(native, IPPROTO_TCP, TCP_USER_TIMEOUT, 30000); // datos sin confirmar 30 s: la conexión está medio abierta y se corta
#endif
    if (sendBuffer > 0) {
      Option(native, SOL_SOCKET, SO_SNDBUF, sendBuffer); // acota lo que el núcleo guarda para un invitado lento
    }
  }

  Io Receive(Handle socket, char *buffer, std::size_t size, std::size_t &received) {
    received = 0;
    const int wanted = static_cast<int>(std::min<std::size_t>(size, INT_MAX));
    const auto result = ::recv(Raw(socket), buffer, wanted, 0);
    if (result > 0) {
      received = static_cast<std::size_t>(result);
      return Io::Done;
    }
    if (result == 0) {
      return Io::Closed;
    }
    return Again(LastError()) ? Io::WouldBlock : Io::Failed;
  }

  Io Send(Handle socket, const char *data, std::size_t size, std::size_t &sent) {
    sent = 0;
    const int wanted = static_cast<int>(std::min<std::size_t>(size, INT_MAX));
    const auto result = ::send(Raw(socket), data, wanted, NO_SIGNAL);
    if (result >= 0) {
      sent = static_cast<std::size_t>(result);
      return sent > 0 || size == 0 ? Io::Done : Io::WouldBlock;
    }
    return Again(LastError()) ? Io::WouldBlock : Io::Failed;
  }

  void ShutdownWrite(Handle socket) {
#if defined(_WIN32)
    (void)::shutdown(Raw(socket), SD_SEND);
#else
    (void)::shutdown(Raw(socket), SHUT_WR);
#endif
  }

  void Close(Handle socket) {
    if (socket != Invalid) {
      (void)CloseNative(Raw(socket));
    }
  }

  int Poll(std::vector<Watch> &watches, int timeoutMilliseconds) {
    std::vector<PollEntry> entries;
    std::vector<std::size_t> owners;
    entries.reserve(watches.size());
    for (std::size_t i = 0; i < watches.size(); ++i) {
      Watch &watch = watches[i];
      watch.readable = watch.writable = watch.broken = false;
      if (watch.socket == Invalid || (!watch.read && !watch.write)) {
        continue; // WSAPoll no admite una entrada sin nada que esperar
      }
      PollEntry entry;
      std::memset(&entry, 0, sizeof entry);
      entry.fd = Raw(watch.socket);
      entry.events = static_cast<short>((watch.read ? POLLIN : 0) | (watch.write ? POLLOUT : 0));
      entries.push_back(entry);
      owners.push_back(i);
    }
    if (entries.empty()) {
      if (timeoutMilliseconds > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(timeoutMilliseconds)); // nada que vigilar: solo pasa el tiempo
      }
      return 0;
    }
    const int ready = SystemPoll(entries.data(), entries.size(), timeoutMilliseconds);
    if (ready <= 0) {
      return ready;
    }
    for (std::size_t i = 0; i < entries.size(); ++i) {
      Watch &watch = watches[owners[i]];
      const short events = entries[i].revents;
      watch.readable = (events & (POLLIN | POLLHUP)) != 0; // un cuelgue se lee como el final de la conexión
      watch.writable = (events & POLLOUT) != 0;
      watch.broken = (events & (POLLERR | POLLNVAL)) != 0;
    }
    return ready;
  }
} // namespace AeRooms::Net
