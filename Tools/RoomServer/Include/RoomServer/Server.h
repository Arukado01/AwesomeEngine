#pragma once

#include "Network/RoomProtocol.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Punto de encuentro que guarda salas y reenvía tramas.
namespace AeRooms {
  // Topes y plazos para una VM de 1 GB y 50 Mbit/s.
  struct Options {
    std::string bindAddress = "0.0.0.0"; // IPv4 de escucha, local en pruebas
    std::uint16_t port = Network::RoomServerPort; // 0 elige uno libre
    std::vector<std::string> games; // etiquetas de juego, sin ninguna no arranca

    std::size_t maxRooms = 32; // salas a la vez, listadas o no
    std::size_t maxGuestsPerRoom = 3; // invitados por sala, sin contar al dueño
    std::size_t maxConnections = 256; // conexiones abiertas de todos los papeles
    std::size_t maxPending = 32; // conexiones que aún no saludaron
    std::size_t maxConnectionsPerAddress = 12; // por IPv4, alto por el CGNAT
    std::size_t maxPendingPerAddress = 4; // sin saludar, por IPv4
    std::size_t maxRoomsPerAddress = 3; // salas por IPv4

    std::size_t helloFrameBytes = 256; // trama más grande antes de saludar, cabecera incluida
    std::size_t controlFrameBytes = 4 * 1024; // listas, publicaciones y avisos
    std::size_t ownerFrameBytes = 512 * 1024 + 16; // Data del dueño con cualquier mensaje de LanTransport
    std::size_t guestFrameBytes = 64 * 1024; // Data de un invitado
    std::size_t ownerQueueBytes = 256 * 1024; // cola del dueño, pasarla cierra la sala
    std::size_t guestQueueBytes = 1024 * 1024; // cola de un invitado, pasarla lo echa
    std::size_t browserQueueBytes = 64 * 1024; // cola de una lista, pasarla la cierra
    std::size_t totalQueueBytes = 96 * 1024 * 1024; // total pendiente, pasarlo echa a la mayor cola

    double roomBytesPerSecond = 2.0 * 1024 * 1024; // por sala, del dueño a invitados, más lento por encima
    double roomBurstBytes = 4.0 * 1024 * 1024; // lo que puede adelantarse de golpe
    double guestBytesPerSecond = 32.0 * 1024; // de cada invitado a su dueño
    double guestBurstBytes = 128.0 * 1024;
    double egressBytesPerSecond = 4.5e6; // salida total de 36 Mbit/s, por encima no admite nuevos
    double monthlyEgressBytes = 9.0e12; // salida del mes UTC, 0 sin tope
    double listsPerSecond = 1.0; // por conexión de lista
    double listBurst = 5.0;
    double addressListsPerSecond = 5.0; // por IPv4, sumando sus conexiones
    double addressListBurst = 20.0;
    double publishesPerMinute = 6.0; // por IPv4
    double joinsPerMinute = 12.0; // por IPv4 con fallidos, frena probar códigos
    double connectsPerMinute = 60.0; // conexiones nuevas por IPv4
    double updatesPerSecond = 2.0; // por sala, lo que sobra se descarta
    double updateBurst = 10.0;

    float helloSeconds = 5.f; // para saludar tras conectar
    float requestSeconds = 10.f; // para publicar (dueño) o pedir sala (invitado) tras el saludo
    float partialSeconds = 15.f; // para completar una trama empezada
    float browserIdleSeconds = 30.f; // una lista sin peticiones se cierra
    float heartbeatSeconds = 5.f; // sin enviar nada, se manda Ping
    float deadSeconds = 20.f; // sin recibir nada, la conexión se da por perdida
    float lingerSeconds = 1.f; // espera tras el último aviso antes de cortar

    std::string usageFile; // enviado en el mes tras reiniciar, vacío solo en memoria
    bool logAddresses = false; // false registra una huella diaria, nunca la IPv4
    float statsSeconds = 60.f; // cada cuánto escribe la línea de cifras
  };

  // Cifras del servidor para el registro y las pruebas.
  struct Stats {
    std::size_t rooms = 0, listedRooms = 0; // salas abiertas y cuántas salen en la lista
    std::size_t connections = 0, owners = 0, guests = 0, browsers = 0, pending = 0; // conexiones por papel, pending sin saludar
    std::uint64_t bytesIn = 0, bytesOut = 0, framesIn = 0, framesOut = 0; // desde el arranque
    double inPerSecond = 0.0, outPerSecond = 0.0; // media de los últimos 5 s
    std::uint64_t monthBytesOut = 0; // enviado este mes, contando usageFile
    std::size_t queuedBytes = 0; // pendiente de enviar, en total
    std::size_t bufferedBytes = 0; // recibido sin completar trama, en total
    std::uint64_t refused = 0, dropped = 0; // rechazos con aviso y cortes sin él
  };

  class Server {
  public:
    // Relojes inyectables para que las pruebas avancen sin esperar.
    explicit Server(Options options, std::function<double()> now = {}, std::function<std::int64_t()> utcNow = {});
    ~Server(); // cierra sin avisar, Shutdown sí avisa
    Server(const Server &) = delete;
    Server &operator=(const Server &) = delete;

    bool Start(); // escucha, false con el motivo en Error
    void Update(int waitMilliseconds); // espera como mucho eso y atiende, 0 no espera
    void Shutdown(std::string_view reason); // avisa a todos, vacía en lingerSeconds y cierra
    bool Running() const;
    std::uint16_t Port() const; // el que escucha, también con el puerto 0
    Stats GetStats() const;
    const std::string &Error() const;
    std::vector<std::string> TakeLog(); // líneas del registro desde la última llamada

  private:
    struct State;
    std::unique_ptr<State> state_;
  };

  // Opciones de línea de órdenes, vacío con el problema.
  std::optional<Options> ParseOptions(std::span<const std::string_view> arguments, std::string &problem);
  // Sondea el punto de encuentro como un juego, 0 si responde.
  int Probe(std::string_view target, const Network::GameKey &game, std::string &report, int timeoutMilliseconds = 5000);
  // Sirve hasta SIGTERM o SIGINT, o sondea con probe.
  int Main(int argc, char **argv);
} // namespace AeRooms
