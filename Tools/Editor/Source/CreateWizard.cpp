#include "Editor/CreateWizard.h"

#include "ProjectGenerator/Catalog.h"
#include "ProjectGenerator/Descriptor.h"
#include "ProjectGenerator/Templates.h"

#include <algorithm>
#include <utility>

namespace AeEditor {
  namespace {
    constexpr const char *WIZARD_FILE = "(wizard)"; // los problemas del asistente que no son de un archivo

    // Paso al que pertenece un problema, por su campo: así cada uno se ve donde se corrige.
    WizardStep StepOf(const AeProject::Problem &problem) {
      // Los problemas de la línea de órdenes nombran la opción («--project»): se comparan sin los guiones.
      const std::string field = problem.field.rfind("--", 0) == 0 ? problem.field.substr(2) : problem.field;
      const auto starts = [&field](const char *prefix) { return field.rfind(prefix, 0) == 0; };
      if (starts("profile")) {
        return WizardStep::Profile;
      }
      if (starts("enable") || starts("disable")) {
        return WizardStep::Capabilities;
      }
      if (starts("menu")) {
        return WizardStep::Menu;
      }
      if (starts("parts") || starts("part")) {
        return WizardStep::Parts;
      }
      if (starts("id") || starts("root") || starts("project")) {
        return WizardStep::Location;
      }
      return WizardStep::Plan;
    }

    std::string DefaultProfile(const AeProject::Catalog &catalog) {
      if (const AeProject::Profile *minimal = catalog.FindProfile("minimal@1"); minimal != nullptr && minimal->available) {
        return minimal->Key();
      }
      for (const auto &[key, profile] : catalog.profiles) {
        if (profile.available) {
          return key;
        }
      }
      return {};
    }
  } // namespace

  CreateWizard::CreateWizard(const AeProject::Catalog &catalog, AeProject::Options options) : catalog_(catalog), options_(std::move(options)) {
    input_.request.profile = DefaultProfile(catalog_);
  }

  WizardInput &CreateWizard::Edit() {
    planned_ = false;
    validation_.reset();
    return input_;
  }

  void CreateWizard::Reset(WizardInput input) {
    input_ = std::move(input);
    if (input_.request.profile.empty()) {
      input_.request.profile = DefaultProfile(catalog_);
    }
    step_ = WizardStep::Location;
    planned_ = false;
    validation_.reset();
    plan_.reset();
    problems_.clear();
    report_.reset();
  }

  std::vector<AeProject::Problem> CreateWizard::StepProblems(WizardStep step) const {
    // La interfaz lo pregunta en cada frame: se calcula una vez por cada cambio de la entrada (leer la plantilla toca el disco).
    if (!validation_) {
      validation_ = Validate();
    }
    std::vector<AeProject::Problem> mine;
    for (const AeProject::Problem &problem : *validation_) {
      if (step == WizardStep::Plan || StepOf(problem) == step) {
        mine.push_back(problem);
      }
    }
    return mine;
  }

  std::vector<AeProject::Problem> CreateWizard::Validate() const {
    std::vector<AeProject::Problem> all;
    if (input_.root.empty()) {
      all.push_back({WIZARD_FILE, "root", "choose the folder of the project root"});
    }
    if (input_.request.id.empty()) {
      all.push_back({WIZARD_FILE, "id", "the game needs an ID"});
    }
    if (!input_.existingRoot && !input_.projectName.empty()) {
      AeProject::ValidateProjectName(input_.projectName, all);
    }
    // Un perfil planificado no se puede elegir: el paso lo dice antes de llegar al plan.
    if (const AeProject::Profile *profile = catalog_.FindProfile(input_.request.profile); profile == nullptr) {
      all.push_back({WIZARD_FILE, "profile", "'" + input_.request.profile + "' is not a profile of this catalog"});
    } else if (!profile->available) {
      all.push_back({WIZARD_FILE, "profile", "'" + profile->Key() + "' is planned for phase " + profile->phase + " and cannot be selected yet"});
    }
    if (!input_.request.id.empty()) {
      try {
        // Las mismas reglas que create aplica a su descriptor; cada problema va al paso de su campo.
        const AeProject::Descriptor descriptor = AeProject::DescriptorFromRequest(input_.request, catalog_);
        AeProject::ValidateDescriptor(descriptor, catalog_, all);
      } catch (const AeProject::Failure &failure) {
        all.insert(all.end(), failure.Problems().begin(), failure.Problems().end());
      }
    }
    return all;
  }

  bool CreateWizard::Next() {
    if (step_ == WizardStep::Plan || !StepProblems(step_).empty()) {
      return false;
    }
    step_ = static_cast<WizardStep>(StepIndex() + 1);
    return true;
  }

  void CreateWizard::Back() {
    if (step_ != WizardStep::Location) {
      step_ = static_cast<WizardStep>(StepIndex() - 1);
    }
  }

  AeProject::CreateRequest CreateWizard::Request() const {
    AeProject::CreateRequest request;
    request.root = input_.root;
    request.descriptor = AeProject::DescriptorFromRequest(input_.request, catalog_);
    request.options = options_;
    request.projectName = input_.existingRoot ? std::string() : input_.projectName;
    return request;
  }

  const std::optional<AeProject::CreatePlan> &CreateWizard::Plan() {
    if (!planned_) {
      planned_ = true;
      plan_.reset();
      problems_.clear();
      try {
        plan_ = AeProject::PlanCreate(catalog_, Request());
        problems_ = plan_->conflicts;
      } catch (const AeProject::Failure &failure) {
        problems_ = failure.Problems();
      } catch (const std::exception &cause) {
        problems_.push_back({WIZARD_FILE, "", cause.what()});
      }
    }
    return plan_;
  }

  const std::vector<AeProject::Problem> &CreateWizard::Problems() {
    (void)Plan();
    return problems_;
  }

  bool CreateWizard::CanCreate() {
    const std::optional<AeProject::CreatePlan> &plan = Plan();
    return plan.has_value() && problems_.empty() && !plan->complete;
  }

  bool CreateWizard::Create() {
    if (!CanCreate()) {
      return false;
    }
    try {
      report_ = AeProject::Create(catalog_, Request());
      planned_ = false; // lo publicado cambia el plan: ahora diría que ya está completo
      return true;
    } catch (const AeProject::Failure &failure) {
      problems_ = failure.Problems();
    } catch (const std::exception &cause) {
      problems_ = {{WIZARD_FILE, "", cause.what()}};
    }
    return false;
  }

  std::vector<CapabilityChoice> CapabilityChoices(const AeProject::Catalog &catalog, const std::string &profileKey) {
    std::vector<CapabilityChoice> choices;
    const AeProject::Profile *profile = catalog.FindProfile(profileKey);
    if (profile == nullptr) {
      return choices;
    }
    const auto add = [&catalog, &choices](const std::string &id, bool defaultOn) {
      CapabilityChoice choice;
      choice.id = id;
      choice.defaultOn = defaultOn;
      if (const AeProject::Module *module = catalog.FindModule(id)) {
        choice.available = module->available;
        choice.phase = module->phase;
        choice.summary = module->summary;
      }
      choices.push_back(std::move(choice));
    };
    for (const std::string &id : profile->defaults) {
      add(id, true);
    }
    for (const std::string &id : profile->optional) {
      add(id, false);
    }
    return choices;
  }
} // namespace AeEditor
