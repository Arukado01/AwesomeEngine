#pragma once

#include "Editor/CreateWizard.h"
#include "Editor/Document.h"
#include "Editor/ProjectStore.h"
#include "Editor/RootStatus.h"
#include "ProjectGenerator/Catalog.h"
#include "ProjectGenerator/Resolver.h"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace AeEditor {
  // El motor contra el que trabaja el gestor: el que compiló este editor (Docs 12 §8 y §10).
  struct EngineInfo {
    std::filesystem::path engineDir; // checkout del motor: el AE_ENGINE_DIR con que se configuran las raíces
    std::filesystem::path catalogDir; // Tools/ProjectGenerator de ese motor: catálogo y plantillas
    std::vector<std::string> buildOptions; // opciones de CMake, como "AE_ENABLE_LAN=OFF"
    static EngineInfo FromBuild(); // lo que fijó el CMake de este build
  };

  struct ManagedRoot {
    RootEntry entry; // lo registrado en projects.json
    RootReport report; // su estado, calculado al mirarla
  };

  // Resultado de añadir una raíz a la lista.
  enum class AddOutcome {
    Added, // registrada y válida
    AddedWithErrors, // registrada, pero algún descriptor no es válido: se lista con su primer diagnóstico y no se abre
    Empty, // no se eligió carpeta
    Missing, // la carpeta no existe
    NotARoot, // no tiene descriptores en Games/Projects
    AlreadyListed, // ya estaba en la lista
    StoreFailed, // projects.json no se pudo escribir
  };

  struct AddResult {
    AddOutcome outcome = AddOutcome::Empty;
    std::filesystem::path root; // la carpeta, normalizada
    std::string detail; // diagnóstico con archivo y campo, o la causa del fallo
    bool Listed() const { return outcome == AddOutcome::Added || outcome == AddOutcome::AddedWithErrors; }
  };

  std::filesystem::path DefaultProjectsFolder(); // Documentos/AwesomeEngine/Projects (Docs 12 §12)
  std::filesystem::path NormalizeFolder(const std::filesystem::path &folder); // absoluta y sin «..»

  // Modelo del gestor de proyectos, sin interfaz: la lista de raíces con su estado, el alta de una raíz existente y la
  // creación con el asistente. Cada cambio de la lista pasa por ProjectStore: el disco de una raíz nunca se modifica aquí.
  class ProjectManager {
  private:
    ProjectStore store_;
    EngineInfo engine_;
    std::optional<AeProject::Catalog> catalog_;
    std::string catalogError_; // por qué no se cargó el catálogo
    AeProject::Options options_;
    std::vector<ManagedRoot> roots_; // la última abierta primero
    std::vector<std::string> notes_; // avisos al leer projects.json
    std::optional<CreateWizard> wizard_;

  public:
    ProjectManager(std::filesystem::path home, EngineInfo engine);

    bool Ready() const { return catalog_.has_value(); } // sin catálogo no se puede validar ni crear nada
    const std::string &CatalogError() const { return catalogError_; }
    const AeProject::Catalog *Catalog() const { return catalog_ ? &*catalog_ : nullptr; }
    const EngineInfo &Engine() const { return engine_; }
    const AeProject::Options &BuildOptions() const { return options_; }

    DocumentResult Refresh(); // vuelve a leer projects.json y mira cada raíz
    const std::vector<ManagedRoot> &Roots() const { return roots_; }
    const ManagedRoot *Find(const std::filesystem::path &root) const;
    const std::vector<std::string> &Notes() const { return notes_; }

    AddResult AddExisting(const std::filesystem::path &root, bool sample = false); // valida y registra; la carpeta no se toca
    DocumentResult MarkOpened(const std::filesystem::path &root); // la apertura más reciente va primero
    DocumentResult RemoveFromList(const std::filesystem::path &root); // «Quitar de la lista»: solo projects.json

    // Asistente «Nuevo proyecto». existingRoot vacío: raíz nueva dentro de projectsFolder.
    CreateWizard *StartWizard(const std::filesystem::path &existingRoot = {});
    CreateWizard *Wizard() { return wizard_ ? &*wizard_ : nullptr; }
    AddResult Create(); // publica con el asistente y registra la raíz; outcome StoreFailed si no se pudo crear
  };
} // namespace AeEditor
