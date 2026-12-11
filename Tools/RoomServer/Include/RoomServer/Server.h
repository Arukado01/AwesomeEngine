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

// ae-rooms, el punto de encuentro (7C.2): guarda las salas por internet de cada juego y versión y pasa las tramas entre el dueño y sus invitados.
// Un hilo y los sockets del sistema (poll; WSAPoll en Windows), sin SFML ni el motor: nunca ejecuta código de un juego ni abre lo que reenvía.
namespace AeRooms {
  // Topes y plazos; los valores por defecto caben en una VM de 1 GB y 50 Mbit/s (evidencia de 7C.2: diseño, §4, y la medida de carga).
  struct Options {
    std::string bindAddress = "0.0.0.0"; // IPv4 en la que escucha; las pruebas y el uso local, "127.0.0.1"
    std::uint16_t port = Network::RoomServerPort; // 0: uno libre (Port)
    std::vector<std::string> games; // etiquetas de juego que sirve; sin ninguna no arranca

    std::size_t maxRooms = 32; // salas a la vez, listadas o no
    std::size_t maxGuestsPerRoom = 3; // invitados por sala, sin contar al dueño
    std::size_t maxConnections = 256; // conexiones abiertas de todos los papeles
    std::size_t maxPending = 32; // conexiones que aún no saludaron
    std::size_t maxConnectionsPerAddress = 12; // por IPv4; alto por el CGNAT, que pone a muchos jugadores tras una misma
    std::size_t maxPendingPerAddress = 4; // sin saludar, por IPv4
    std::size_t maxRoomsPerAddress = 3; // salas por IPv4

    std::size_t helloFrameBytes = 256; // trama más grande antes de saludar, cabecera incluida
    std::size_t controlFrameBytes = 4 * 1024; // listas, publicaciones y avisos
    std::size_t ownerFrameBytes = 512 * 1024 + 16; // Data del dueño: cabe cualquier mensaje de LanTransport ya empaquetado
    std::size_t guestFrameBytes = 64 * 1024; // Data de un invitado
    std::size_t ownerQueueBytes = 256 * 1024; // pendiente de enviar al dueño; pasarlo cierra la sala
    std::size_t guestQueueBytes = 1024 * 1024; // pendiente de enviar a un invitado; pasarlo lo echa
    std::size_t browserQueueBytes = 64 * 1024; // pendiente de enviar a una lista; pasarlo la cierra
    std::size_t totalQueueBytes = 96 * 1024 * 1024; // todo lo pendiente; pasarlo echa a la conexión con más cola

    double roomBytesPerSecond = 2.0 * 1024 * 1024; // del dueño a sus invitados, por sala: por encima se lee más despacio, sin cerrar
    double roomBurstBytes = 4.0 * 1024 * 1024; // lo que puede adelantarse de golpe
    double guestBytesPerSecond = 32.0 * 1024; // de cada invitado a su dueño
    double guestBurstBytes = 128.0 * 1024;
    double egressBytesPerSecond = 4.5e6; // salida de todo el servidor (36 Mbit/s): por encima no se admiten salas ni invitados nuevos
    double monthlyEgressBytes = 9.0e12; // salida del mes natural (UTC); al llegar no se admiten salas ni invitados nuevos; 0, sin tope
    double listsPerSecond = 1.0; // por conexión de lista
    double listBurst = 5.0;
    double addressListsPerSecond = 5.0; // por IPv4, sumando sus conexiones
    double addressListBurst = 20.0;
    double publishesPerMinute = 6.0; // por IPv4
    double joinsPerMinute = 12.0; // por IPv4, también los fallidos: frena probar códigos
    double connectsPerMinute = 60.0; // conexiones nuevas por IPv4
    double updatesPerSecond = 2.0; // por sala; lo que sobra se descarta y vale el siguiente
    double updateBurst = 10.0;

    float helloSeconds = 5.f; // para saludar tras conectar
    float requestSeconds = 10.f; // para publicar (dueño) o pedir sala (invitado) tras el saludo
    float partialSeconds = 15.f; // para completar una trama empezada
    float browserIdleSeconds = 30.f; // una lista sin peticiones se cierra
    float heartbeatSeconds = 5.f; // sin enviar nada, se manda Ping
    float deadSeconds = 20.f; // sin recibir nada, la conexión se da por perdida
    float lingerSeconds = 1.f; // tras el último aviso, lo que se espera a que el otro cierre antes de cortar

    std::string usageFile; // lo enviado en el mes, para seguir contando tras reiniciar; vacío, solo en memoria
    bool logAddresses = false; // false: el registro lleva una huella de la IPv4 que cambia cada día, nunca la IPv4
    float statsSeconds = 60.f; // cada cuánto escribe la línea de cifras
  };

  // Cifras del servidor: la línea del registro y las pruebas.
  struct Stats {
    std::size_t rooms = 0, listedRooms = 0; // salas abiertas y cuántas salen en la lista
    std::size_t connections = 0, owners = 0, guests = 0, browsers = 0, pending = 0; // conexiones por papel; pending, sin saludar
    std::uint64_t bytesIn = 0, bytesOut = 0, framesIn = 0, framesOut = 0; // desde el arranque
    double inPerSecond = 0.0, outPerSecond = 0.0; // media de los últimos 5 s
    std::uint64_t monthBytesOut = 0; // lo enviado en el mes en curso, contando lo que había en usageFile
    std::size_t queuedBytes = 0; // pendiente de enviar, en total
    std::size_t bufferedBytes = 0; // recibido sin completar trama, en total
    std::uint64_t refused = 0, dropped = 0; // rechazos con aviso y cortes sin él (colas, clientes que no hablan el protocolo)
  };

  class Server {
  public:
    // now: segundos de un reloj que solo avanza; utcNow: segundos Unix, para el mes. Vacíos, los del sistema; las pruebas los adelantan sin esperar.
    explicit Server(Options options, std::function<double()> now = {}, std::function<std::int64_t()> utcNow = {});
    ~Server(); // cierra sin avisar; Shutdown avisa antes
    Server(const Server &) = delete;
    Server &operator=(const Server &) = delete;

    bool Start(); // escucha; false con el motivo en Error (puerto ocupado, opciones que no valen, sin juegos)
    void Update(int waitMilliseconds); // espera como mucho eso a que pase algo y lo atiende todo; 0 no espera
    void Shutdown(std::string_view reason); // avisa a todos con el motivo, vacía lo que pueda en lingerSeconds y cierra
    bool Running() const;
    std::uint16_t Port() const; // el que escucha, también con el puerto 0
    Stats GetStats() const;
    const std::string &Error() const;
    std::vector<std::string> TakeLog(); // líneas del registro desde la última llamada; Main las escribe con su hora en la salida estándar

  private:
    struct State;
    std::unique_ptr<State> state_;
  };

  // Las opciones de la línea de órdenes de ae-rooms; vacío con el problema en problem.
  std::optional<Options> ParseOptions(std::span<const std::string_view> arguments, std::string &problem);
  // Comprueba un punto de encuentro como lo haría la lista de un juego: saluda, pide la primera página y la describe en report. 0 si contestó bien.
  int Probe(std::string_view target, const Network::GameKey &game, std::string &report, int timeoutMilliseconds = 5000);
  // ae-rooms: sin orden sirve hasta SIGTERM o SIGINT; «probe HOST[:PUERTO] --game TAG [--protocol N]» comprueba un punto de encuentro y lista sus salas.
  int Main(int argc, char **argv);
} // namespace AeRooms
