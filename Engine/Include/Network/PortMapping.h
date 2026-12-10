#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <thread>

// Abre el puerto del anfitrión en el router (UPnP IGD) para que los invitados por internet lleguen a él (AE_ENABLE_LAN).
namespace Network {
  // Dónde se busca el router y cuánto se le espera; fuera de la clase para poder usarse como argumento por defecto.
  struct PortMappingOptions {
    std::string ssdpAddress = "239.255.255.250"; // grupo SSDP; las pruebas apuntan a 127.0.0.1
    std::uint16_t ssdpPort = 1900;
    float timeoutSeconds = 3.f; // espera de cada paso: búsqueda del router, su descripción y cada orden
    std::string localAddress; // IPv4 de este equipo a la que se dirige el puerto; vacía: LocalAddress()
  };

  // Todo el diálogo con el router ocurre en un hilo propio: la ventana nunca espera; los getters se pueden leer desde cualquier hilo.
  class PortMapping {
  public:
    enum class State {
      Idle, // nada abierto ni en curso
      Working, // buscando el router o hablando con él
      Open, // el router reenvía el puerto a este equipo
      Failed // no se pudo; Detail dice por qué
    };
    using Options = PortMappingOptions;

    PortMapping();
    ~PortMapping(); // quita el puerto del router y espera a su hilo
    PortMapping(const PortMapping &) = delete;
    PortMapping &operator=(const PortMapping &) = delete;

    // Busca el router (SSDP), lee su descripción, encuentra WANIPConnection o WANPPPConnection, pide el puerto TCP (externo = interno = port) y su IP pública.
    void Open(std::uint16_t port, std::string description, Options options = {});
    void Close(); // detiene la búsqueda y, si el puerto quedó abierto, lo quita del router con una espera acotada
    State GetState() const;
    std::string ExternalAddress() const; // IP pública que dio el router ("" si no la dio)
    std::string Detail() const; // en español para la interfaz: qué pasa o por qué falló

  private:
    struct Shared;
    std::shared_ptr<Shared> shared_; // estado que comparte con el hilo
    std::thread worker_;
  };

  bool IsPrivateAddress(std::string_view ipv4); // 10/8, 172.16/12, 192.168/16, 100.64/10 (CGNAT), 127/8 y 169.254/16; false si no es una IPv4
} // namespace Network
