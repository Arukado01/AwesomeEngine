#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <thread>

// Abre el puerto del anfitrión en el router por UPnP.
namespace Network {
  // Opciones de la búsqueda del router.
  struct PortMappingOptions {
    std::string ssdpAddress = "239.255.255.250"; // grupo SSDP
    std::uint16_t ssdpPort = 1900;
    float timeoutSeconds = 3.f; // espera de cada paso
    std::string localAddress; // IPv4 local del puerto
  };

  // Habla con el router en su propio hilo.
  class PortMapping {
  public:
    enum class State {
      Idle, // nada abierto ni en curso
      Working, // buscando el router o hablando con él
      Open, // el router reenvía el puerto a este equipo
      Failed // falló, Detail dice por qué
    };
    using Options = PortMappingOptions;

    PortMapping();
    ~PortMapping(); // quita el puerto del router y espera a su hilo
    PortMapping(const PortMapping &) = delete;
    PortMapping &operator=(const PortMapping &) = delete;

    // Busca el router y abre el puerto TCP.
    void Open(std::uint16_t port, std::string description, Options options = {});
    void Close(); // para la búsqueda y cierra el puerto
    State GetState() const;
    std::string ExternalAddress() const; // IP pública del router
    std::string Detail() const; // estado para la interfaz

  private:
    struct Shared;
    std::shared_ptr<Shared> shared_; // estado que comparte con el hilo
    std::thread worker_;
  };

  bool IsPrivateAddress(std::string_view ipv4); // la IPv4 es privada
} // namespace Network
