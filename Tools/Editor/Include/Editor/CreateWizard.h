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
  // Los seis pasos del asistente «Nuevo proyecto».
  enum class WizardStep { Location, Profile, Capabilities, Menu, Parts, Plan };
  inline constexpr int WIZARD_STEPS = 6;

  // Lo elegido, con las mismas opciones que ae-project create.
  struct WizardInput {
    std::filesystem::path root; // carpeta de la raíz, nueva o ya registrada
    bool existingRoot = false; // añade un juego a una raíz que ya existe
    std::string projectName; // proyecto CMake de una raíz nueva, vacío usa el ID
    AeProject::AuthorRequest request;
  };

  // Asistente que simula con PlanCreate y publica con Create.
  class CreateWizard {
  private:
    const AeProject::Catalog &catalog_;
    AeProject::Options options_;
    WizardInput input_;
    WizardStep step_ = WizardStep::Location;
    bool planned_ = false; // plan_ y problems_ corresponden a la entrada actual
    mutable std::optional<std::vector<AeProject::Problem>> validation_; // problemas de todos los pasos con la entrada actual
    std::optional<AeProject::CreatePlan> plan_;
    std::vector<AeProject::Problem> problems_; // validación, conflictos o disco que impiden crear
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
    bool Next(); // avanza si el paso está bien, si no false
    void Back();

    AeProject::CreateRequest Request() const; // lo que recibirían PlanCreate y Create
    const std::optional<AeProject::CreatePlan> &Plan(); // simula la creación, vacío si no es válida
    const std::vector<AeProject::Problem> &Problems(); // por qué no se puede crear, vacío si se puede
    bool CanCreate(); // un plan sin conflictos que todavía no está publicado
    bool Create(); // publica sin dejar nada a medias, true si terminó
    const std::optional<AeProject::PublishReport> &Report() const { return report_; }
  };

  // Módulo que se puede activar o apagar en un perfil.
  struct CapabilityChoice {
    std::string id;
    bool defaultOn = false; // del perfil, activo salvo que se apague
    bool available = false; // los planificados se muestran desactivados con su fase
    std::string phase;
    std::string summary;
  };
  std::vector<CapabilityChoice> CapabilityChoices(const AeProject::Catalog &catalog, const std::string &profile);
} // namespace AeEditor
