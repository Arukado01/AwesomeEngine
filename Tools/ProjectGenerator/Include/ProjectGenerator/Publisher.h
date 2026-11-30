#pragma once

#include "ProjectGenerator/Descriptor.h"
#include "ProjectGenerator/Diagnostics.h"
#include "ProjectGenerator/Resolver.h"
#include "ProjectGenerator/Templates.h"

#include <chrono>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace AeProject {
  struct Catalog;

  // Aviso tras cada paso, para simular cortes en pruebas.
  using StepHook = std::function<void(int step, std::string_view what)>;

  constexpr std::chrono::milliseconds DEFAULT_LOCK_WAIT{15000}; // espera máxima a que otro autor termine

  // Petición de create con raíz, descriptor y opciones.
  struct CreateRequest {
    std::filesystem::path root; // carpeta del proyecto externo (--root)
    Descriptor descriptor; // descriptor completo que se publicará
    Options options; // opciones de CMake contra las que se resuelve
    std::string projectName = {}; // proyecto CMake de una raíz nueva, vacío usa el ID
  };

  // El nombre sirve de target y de ejecutable.
  void ValidateProjectName(std::string_view name, std::vector<Problem> &problems);

  // Petición del autor, que CLI y asistente convierten igual.
  struct AuthorRequest {
    std::string id; // --id
    std::string profile; // --profile, por ejemplo "minimal@1"
    std::vector<std::string> enable; // --enable, en cualquier orden
    std::vector<std::string> disable; // --disable
    std::vector<std::string> parts; // --part
    bool hidden = false; // --hidden registra sin botón en el menú
    std::optional<int> order; // --order
    std::optional<std::string> title; // --title, sin valor el botón muestra el ID
    std::optional<std::string> controls; // --controls, sin valor la ayuda de la plantilla
  };

  // Descriptor de create con listas ordenadas y sin repetidos.
  Descriptor DescriptorFromRequest(const AuthorRequest &request, const Catalog &catalog);

  // Estado de cada destino antes de publicar.
  enum class FileStatus {
    New, // no existe, se publicará
    Kept, // archivo existente, se respeta byte a byte
    Published, // de un intento cortado con la huella del diario
    Unchanged, // descriptor idéntico ya publicado
    Conflict, // datos ajenos o editados, no se toca nada
  };

  struct FilePlan {
    PlannedFile file; // ruta, bytes y papel
    FileStatus status; // qué hará la publicación con él
  };
  std::string FileStatusLabel(FileStatus status); // palabra que imprime plan para cada estado

  // Simulación de create que plan muestra y create repite.
  struct CreatePlan {
    Resolution resolution; // capacidades con su motivo
    std::string descriptorBytes; // descriptor canónico que se publicaría
    std::vector<FilePlan> files; // en orden de publicación, el descriptor al final
    bool recovering = false; // diario de un intento anterior igual
    bool complete = false; // ya publicado, create no cambiará nada
    std::vector<Problem> conflicts; // motivos por los que create devolvería conflicto
  };

  enum class Outcome {
    Created, // publicación completa en este intento
    Recovered, // se completó la publicación de un intento interrumpido
    Unchanged, // ya publicado, no se escribió nada
  };

  struct PublishReport {
    Outcome outcome = Outcome::Unchanged; // resultado global
    std::vector<std::string> published; // rutas escritas en este intento
    std::vector<std::string> kept; // rutas existentes que se respetaron
    std::string trash; // carpeta de .ae-trash con los archivos del juego
  };

  CreatePlan PlanCreate(const Catalog &catalog, const CreateRequest &request); // no escribe, lanza Failure(Invalid)
  PublishReport Create(const Catalog &catalog, const CreateRequest &request, const StepHook &hook = {},
                       std::chrono::milliseconds wait = DEFAULT_LOCK_WAIT);

  // Añadir parte en dos tiempos, con la huella comprobada.
  struct PreparedPart {
    std::filesystem::path root; // raíz del proyecto
    std::string id; // proyecto que recibe el par
    std::string part; // nombre del par, por ejemplo "Rules"
    std::string baseSha256; // huella de todos los bytes del descriptor al preparar
    std::string descriptorBytes; // descriptor resultante, igual si ya estaba el par
    bool declared = false; // el par ya figuraba en parts
    std::vector<PlannedFile> files; // cabecera y fuente del par
  };

  PreparedPart PrepareAddPart(const Catalog &catalog, const std::filesystem::path &root, std::string_view id,
                              std::string_view part);
  PublishReport CommitAddPart(const PreparedPart &prepared, const StepHook &hook = {},
                              std::chrono::milliseconds wait = DEFAULT_LOCK_WAIT);
  PublishReport AddPart(const Catalog &catalog, const std::filesystem::path &root, std::string_view id,
                        std::string_view part, const StepHook &hook = {},
                        std::chrono::milliseconds wait = DEFAULT_LOCK_WAIT);

  // Edición preparada fuera del bloqueo y publicada si nadie cambió.
  struct PreparedEdit {
    std::filesystem::path root; // raíz del proyecto
    std::string id; // proyecto cuyo descriptor cambia
    std::string baseSha256; // huella de todos los bytes del descriptor al prepararla
    std::string descriptorBytes; // descriptor resultante, ya validado
    bool changed = false; // false si no hay nada que escribir
  };
  using DescriptorEditor = std::function<std::string(std::string_view bytes)>; // recibe el descriptor y devuelve el nuevo
  PreparedEdit PrepareDescriptorEdit(const Catalog &catalog, const std::filesystem::path &root, std::string_view id,
                                     const DescriptorEditor &edit); // lanza Failure(Invalid) si el resultado no es válido
  PublishReport CommitDescriptorEdit(const PreparedEdit &prepared, std::chrono::milliseconds wait = DEFAULT_LOCK_WAIT); // Conflict si cambió
} // namespace AeProject
