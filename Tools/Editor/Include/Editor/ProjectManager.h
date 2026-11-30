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
  // Motor que compiló este editor.
  struct EngineInfo {
    std::filesystem::path engineDir; // checkout del motor, el AE_ENGINE_DIR de las raíces
    std::filesystem::path catalogDir; // Tools/ProjectGenerator con catálogo y plantillas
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
    AddedWithErrors, // registrada con descriptores inválidos, se lista y no abre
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

  std::filesystem::path DefaultProjectsFolder(); // Documentos/AwesomeEngine/Projects
  std::filesystem::path NormalizeFolder(const std::filesystem::path &folder); // absoluta y sin «..»

  // Lista de raíces del gestor, siempre a través de ProjectStore.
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

    AddResult AddExisting(const std::filesystem::path &root, bool sample = false); // valida y registra sin tocar la carpeta
    DocumentResult MarkOpened(const std::filesystem::path &root); // la apertura más reciente va primero
    DocumentResult RemoveFromList(const std::filesystem::path &root); // «Quitar de la lista» toca solo projects.json

    // Asistente «Nuevo proyecto», sin raíz crea una en projectsFolder.
    CreateWizard *StartWizard(const std::filesystem::path &existingRoot = {});
    CreateWizard *Wizard() { return wizard_ ? &*wizard_ : nullptr; }
    AddResult Create(); // publica y registra la raíz, StoreFailed si falla
  };
} // namespace AeEditor
