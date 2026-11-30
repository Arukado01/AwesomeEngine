#pragma once

#include "ProjectGenerator/Diagnostics.h"
#include "ProjectGenerator/Publisher.h"
#include "ProjectGenerator/Resolver.h"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace AeProject {
  struct Catalog;
}

namespace AeEditor {
  // Los seis pasos del asistente «Nuevo proyecto» (Docs 12 §8).
  enum class WizardStep { Location, Profile, Capabilities, Menu, Parts, Plan };
  inline constexpr int WIZARD_STEPS = 6;

  // Lo que el autor eligió. request lleva lo mismo que las opciones de ae-project create.
  struct WizardInput {
    std::filesystem::path root; // carpeta de la raíz: nueva o una ya registrada
    bool existingRoot = false; // «Añadir un juego a una raíz»: la raíz ya existe y no cambia
    std::string projectName; // proyecto de CMake y ejecutable si la raíz es nueva (--project); vacío: el ID
    AeProject::AuthorRequest request;
  };

  // Modelo del asistente, sin interfaz: construye la petición, la simula con PlanCreate y la publica con Create.
  // Así lo que crea es lo mismo que crearía ae-project create con las mismas opciones (ED-03).
  class CreateWizard {
  private:
    const AeProject::Catalog &catalog_;
    AeProject::Options options_;
    WizardInput input_;
    WizardStep step_ = WizardStep::Location;
    bool planned_ = false; // plan_ y problems_ corresponden a la entrada actual
    mutable std::optional<std::vector<AeProject::Problem>> validation_; // problemas de todos los pasos con la entrada actual
    std::optional<AeProject::CreatePlan> plan_;
    std::vector<AeProject::Problem> problems_; // lo que impide crear: validación, conflictos o fallo del disco
    std::optional<AeProject::PublishReport> report_; // resultado de la última creación

    std::vector<AeProject::Problem> Validate() const; // todos los problemas de la entrada, sin cachear

  public:
    CreateWizard(const AeProject::Catalog &catalog, AeProject::Options options);

    const WizardInput &Input() const { return input_; }
    WizardInput &Edit(); // cualquier cambio deja el plan desfasado
    void Reset(WizardInput input); // empieza de nuevo en el primer paso

    WizardStep Step() const { return step_; }
    int StepIndex() const { return static_cast<int>(step_); }
    std::vector<AeProject::Problem> StepProblems(WizardStep step) const; // lo que falta o no vale en ese paso
    bool Next(); // avanza si el paso actual está bien; false si no
    void Back();

    AeProject::CreateRequest Request() const; // lo que recibirían PlanCreate y Create
    const std::optional<AeProject::CreatePlan> &Plan(); // simula la creación con la entrada actual; vacío si no es válida
    const std::vector<AeProject::Problem> &Problems(); // por qué no se puede crear; vacío si se puede
    bool CanCreate(); // un plan sin conflictos que todavía no está publicado
    bool Create(); // publica; true si terminó. Si no, Problems() dice por qué y no queda nada a medias
    const std::optional<AeProject::PublishReport> &Report() const { return report_; }
  };

  // Módulos que el paso de capacidades ofrece para un perfil: los opcionales se activan y los predeterminados se apagan.
  struct CapabilityChoice {
    std::string id;
    bool defaultOn = false; // predeterminado del perfil: activo salvo que el autor lo apague
    bool available = false; // los planificados se muestran desactivados con su fase
    std::string phase;
    std::string summary;
  };
  std::vector<CapabilityChoice> CapabilityChoices(const AeProject::Catalog &catalog, const std::string &profile);
} // namespace AeEditor
