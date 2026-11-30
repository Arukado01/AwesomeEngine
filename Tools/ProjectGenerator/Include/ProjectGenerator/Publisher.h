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

  // Se llama al terminar cada paso de publicación; las pruebas lo usan para simular una interrupción.
  using StepHook = std::function<void(int step, std::string_view what)>;

  constexpr std::chrono::milliseconds DEFAULT_LOCK_WAIT{15000}; // espera máxima a que otro autor termine

  // Lo que pide create: raíz del proyecto, descriptor ya construido y opciones del build.
  struct CreateRequest {
    std::filesystem::path root; // carpeta del proyecto externo (--root)
    Descriptor descriptor; // descriptor completo que se publicará
    Options options; // opciones de CMake contra las que se resuelve
    std::string projectName = {}; // proyecto CMake y ejecutable si la raíz es nueva (--project); vacío: el ID
  };

  // Un nombre de proyecto sirve de target de CMake y de nombre del ejecutable.
  void ValidateProjectName(std::string_view name, std::vector<Problem> &problems);

  // Lo que pide el autor al crear un juego, sin ninguna regla aplicada: la línea de órdenes y el asistente del editor
  // lo convierten en el mismo descriptor con DescriptorFromRequest, así que los dos publican los mismos bytes.
  struct AuthorRequest {
    std::string id; // --id
    std::string profile; // --profile, por ejemplo "minimal@1"
    std::vector<std::string> enable; // --enable, en cualquier orden
    std::vector<std::string> disable; // --disable
    std::vector<std::string> parts; // --part
    bool hidden = false; // --hidden: se registra sin botón en el menú
    std::optional<int> order; // --order
    std::optional<std::string> title; // --title; sin valor, el botón muestra el ID
    std::optional<std::string> controls; // --controls; sin valor, la ayuda de la plantilla del perfil
  };

  // Descriptor que publicaría create. Ordena las listas; una lista con un valor repetido lanza Failure(Invalid).
  Descriptor DescriptorFromRequest(const AuthorRequest &request, const Catalog &catalog);

  // Estado de cada destino antes de publicar.
  enum class FileStatus {
    New, // no existe: se publicará
    Kept, // archivo de raíz o del autor que ya existe: se respeta byte a byte
    Published, // lo dejó un intento interrumpido con la huella que anotó su diario
    Unchanged, // descriptor idéntico ya publicado
    Conflict, // datos ajenos o editados: no se toca nada
  };

  struct FilePlan {
    PlannedFile file; // ruta, bytes y papel
    FileStatus status; // qué hará la publicación con él
  };
  std::string FileStatusLabel(FileStatus status); // la palabra que imprime plan: new, kept, published, unchanged o CONFLICT

  // Simulación completa de create: el comando plan la muestra y create la repite bajo el bloqueo.
  struct CreatePlan {
    Resolution resolution; // capacidades con su motivo
    std::string descriptorBytes; // descriptor canónico que se publicaría
    std::vector<FilePlan> files; // en orden de publicación; el descriptor va el último
    bool recovering = false; // hay un diario de un intento anterior con las mismas opciones
    bool complete = false; // el mismo descriptor ya está publicado: create no cambiará nada
    std::vector<Problem> conflicts; // motivos por los que create devolvería conflicto
  };

  enum class Outcome {
    Created, // publicación completa en este intento
    Recovered, // se completó la publicación de un intento interrumpido
    Unchanged, // ya estaba publicado: no se escribió nada
  };

  struct PublishReport {
    Outcome outcome = Outcome::Unchanged; // resultado global
    std::vector<std::string> published; // rutas escritas en este intento
    std::vector<std::string> kept; // rutas existentes que se respetaron
    std::string trash; // remove y restore: la carpeta de Games/Projects/.ae-trash/ con los archivos del juego
  };

  CreatePlan PlanCreate(const Catalog &catalog, const CreateRequest &request); // no escribe; lanza Failure(Invalid)
  PublishReport Create(const Catalog &catalog, const CreateRequest &request, const StepHook &hook = {},
                       std::chrono::milliseconds wait = DEFAULT_LOCK_WAIT);

  // add-part en dos tiempos: preparar fuera del bloqueo y publicar bajo él, comprobando la huella leída.
  struct PreparedPart {
    std::filesystem::path root; // raíz del proyecto
    std::string id; // proyecto que recibe el par
    std::string part; // nombre del par, por ejemplo "Rules"
    std::string baseSha256; // huella de todos los bytes del descriptor al preparar
    std::string descriptorBytes; // descriptor resultante; igual al actual si el par ya estaba declarado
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

  // Edición de un descriptor publicado (05 §6), como asignar assets o cambiar el menú desde el editor: se prepara fuera del
  // bloqueo con la huella de lo leído y se publica bajo el bloqueo de autoría solo si nadie lo cambió entre medias.
  struct PreparedEdit {
    std::filesystem::path root; // raíz del proyecto
    std::string id; // proyecto cuyo descriptor cambia
    std::string baseSha256; // huella de todos los bytes del descriptor al prepararla
    std::string descriptorBytes; // descriptor resultante, ya validado
    bool changed = false; // false: el resultado es igual a lo publicado y no hay nada que escribir
  };
  using DescriptorEditor = std::function<std::string(std::string_view bytes)>; // recibe el descriptor y devuelve el nuevo
  PreparedEdit PrepareDescriptorEdit(const Catalog &catalog, const std::filesystem::path &root, std::string_view id,
                                     const DescriptorEditor &edit); // lanza Failure(Invalid) si el resultado no es válido
  PublishReport CommitDescriptorEdit(const PreparedEdit &prepared, std::chrono::milliseconds wait = DEFAULT_LOCK_WAIT); // Conflict si cambió
} // namespace AeProject
