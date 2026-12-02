#include "ProjectGenerator/Publisher.h"

#include "JsonFields.h"
#include "ProjectGenerator/Catalog.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Project.h"
#include "ProjectGenerator/Sha256.h"
#include "ProjectGenerator/Text.h"

#include <algorithm>
#include <iterator>
#include <map>
#include <optional>
#include <set>

namespace AeProject {
  namespace {
    using JsonFields::Json;

    // Diario de progreso: qué archivos (y con qué huella) va a publicar un intento.
    struct Journal {
      std::string descriptorSha256; // descriptor que cierra la publicación
      std::map<std::string, std::string> files; // ruta -> SHA-256 esperado
    };

    std::filesystem::path LockPath(const std::filesystem::path &root) { return AuthoringLockPath(root); }
    std::filesystem::path JournalPath(const std::filesystem::path &root, const std::string &name) {
      return ProjectsFolder(root) / ".ae-journal" / Text::PathFromUtf8(name + ".json");
    }
    std::filesystem::path StagingFolder(const std::filesystem::path &root, const std::string &name) {
      return ProjectsFolder(root) / ".ae-staging" / Text::PathFromUtf8(name); // mismo volumen, fuera de lo que compila CMake
    }
    std::string Relative(const std::filesystem::path &root, const std::filesystem::path &path) {
      return Text::PathToUtf8(path.lexically_relative(root));
    }

    void Notify(const StepHook &hook, int step, std::string_view what) {
      if (hook) {
        hook(step, what);
      }
    }

    std::optional<Journal> ReadJournal(const std::filesystem::path &root, const std::filesystem::path &path) {
      const auto bytes = Files::Read(path);
      if (!bytes) {
        return std::nullopt;
      }
      std::vector<Problem> problems;
      const std::string file = Relative(root, path);
      const auto json = JsonFields::Parse(*bytes, file, problems);
      Journal journal;
      if (json && json->is_object() && json->value("descriptorSha256", Json()).is_string() &&
          json->value("files", Json()).is_array()) {
        journal.descriptorSha256 = (*json)["descriptorSha256"].get<std::string>();
        for (const Json &entry : (*json)["files"]) {
          if (entry.is_object() && entry.value("path", Json()).is_string() && entry.value("sha256", Json()).is_string()) {
            journal.files.emplace(entry["path"].get<std::string>(), entry["sha256"].get<std::string>());
          }
        }
        return journal;
      }
      throw Failure(FailureKind::Conflict,
                    {{file, "", "is not a readable progress journal; delete it and the files it may list, then retry"}});
    }

    // El diario se escribe completo en la carpeta de preparación y se sustituye de una vez.
    void WriteJournal(const std::filesystem::path &path, const std::filesystem::path &staging,
                      std::string_view operation, std::string_view id, const Journal &journal) {
      Json json = Json::object();
      json["operation"] = operation;
      json["id"] = id;
      json["descriptorSha256"] = journal.descriptorSha256;
      json["files"] = Json::array();
      for (const auto &[file, sha] : journal.files) {
        json["files"].push_back({{"path", file}, {"sha256", sha}});
      }
      const auto temporary = staging / "journal.tmp";
      Files::Write(temporary, json.dump(2) + "\n");
      Files::Replace(temporary, path);
    }

    void RemoveJournal(const std::filesystem::path &path) {
      std::error_code ec;
      std::filesystem::remove(path, ec);
      std::filesystem::remove(path.parent_path(), ec); // la carpeta solo se borra si ya quedó vacía
    }

    void RemoveStaging(const std::filesystem::path &folder) {
      Files::RemoveTree(folder);
      std::error_code ec;
      std::filesystem::remove(folder.parent_path(), ec); // .ae-staging desaparece cuando no queda ningún intento
    }

    // Qué campos de nivel superior cambian entre el descriptor publicado y el pedido.
    std::string Differences(std::string_view existing, std::string_view requested) {
      std::vector<Problem> ignored;
      const auto before = JsonFields::Parse(existing, "", ignored);
      const auto after = JsonFields::Parse(requested, "", ignored);
      if (!before || !after || !before->is_object()) {
        return "the published descriptor is not valid JSON";
      }
      std::set<std::string> keys;
      for (auto it = before->begin(); it != before->end(); ++it) {
        keys.insert(it.key());
      }
      for (auto it = after->begin(); it != after->end(); ++it) {
        keys.insert(it.key());
      }
      std::string text;
      for (const std::string &key : keys) {
        const Json left = before->value(key, Json());
        const Json right = after->value(key, Json());
        if (left == right) {
          continue;
        }
        text += text.empty() ? "" : ", ";
        text += key == "profile" ? "profile " + left.dump() + " -> " + right.dump() : key;
      }
      return text.empty() ? "same fields, different formatting" : "differs in " + text;
    }

    // Clasifica cada destino mirando el disco; no escribe nada.
    CreatePlan Classify(const CreateRequest &request, const Template &plate) {
      const Descriptor &descriptor = request.descriptor;
      const std::filesystem::path &root = request.root;
      CreatePlan plan;
      plan.descriptorBytes = SerializeDescriptor(descriptor);

      const std::string project = request.projectName.empty() ? descriptor.id : request.projectName;
      std::vector<PlannedFile> files = RenderProject(plate, descriptor, project);
      files.push_back({DescriptorPath(descriptor.id), plan.descriptorBytes, FileRole::Descriptor});

      for (const auto &path : DescriptorFiles(root)) {
        const std::string stem = Text::PathToUtf8(path.stem());
        if (stem != descriptor.id && Text::Lower(stem) == Text::Lower(descriptor.id)) {
          plan.conflicts.push_back({DescriptorPath(stem), "", "already uses the name '" + stem + "', which is the same file as '" +
                                                                 descriptor.id + "' on Windows; choose another ID"});
        }
        // Una posición de menú ocupada por otro botón visible se avisa antes de escribir, no en el build.
        if (stem != descriptor.id && descriptor.menu.visible && descriptor.menu.order) {
          std::vector<Problem> ignored;
          const auto other = ParseDescriptor(Files::Read(path).value_or(""), DescriptorPath(stem), ignored);
          if (other && other->menu.visible && other->menu.order == descriptor.menu.order) {
            plan.conflicts.push_back({DescriptorPath(stem), "menu.order", "already uses position " + std::to_string(*descriptor.menu.order) +
                                                                              "; choose another --order"});
          }
        }
      }

      // Una retirada o una restauración de este ID a medias se termina antes: create no mezcla sus archivos con los suyos.
      const std::pair<const char *, const char *> interrupted[] = {
          {"remove", "run ae-project remove to finish it or ae-project restore to undo it"},
          {"restore", "run ae-project restore to finish it"}};
      for (const auto &[operation, advice] : interrupted) {
        const auto pending = JournalPath(root, descriptor.id + "." + operation);
        if (std::filesystem::exists(pending)) {
          plan.conflicts.push_back({Relative(root, pending), "", "an interrupted " + std::string(operation) + " of '" + descriptor.id +
                                                                     "' is pending; " + advice});
        }
      }

      const auto published = Files::Read(root / DescriptorPath(descriptor.id));
      if (published) {
        // Una creación coincidente ya completada no cambia nada, aunque el autor haya editado sus fuentes.
        plan.complete = *published == plan.descriptorBytes;
        if (!plan.complete) {
          plan.conflicts.push_back({DescriptorPath(descriptor.id), "",
                                    "project '" + descriptor.id + "' already exists and its descriptor " +
                                        Differences(*published, plan.descriptorBytes) +
                                        "; edit the descriptor instead of running create again"});
        }
        for (PlannedFile &file : files) {
          FileStatus status = Files::Read(root / file.path) ? FileStatus::Kept : FileStatus::New;
          if (file.role == FileRole::Descriptor) {
            status = plan.complete ? FileStatus::Unchanged : FileStatus::Conflict;
          }
          plan.files.push_back({std::move(file), status});
        }
        return plan;
      }

      const auto journalPath = JournalPath(root, descriptor.id + ".create");
      const auto journal = ReadJournal(root, journalPath);
      if (journal) {
        if (journal->descriptorSha256 != Sha256Hex(plan.descriptorBytes)) {
          plan.conflicts.push_back({Relative(root, journalPath), "",
                                    "an interrupted create of '" + descriptor.id +
                                        "' with different options is pending; run create again with the same options, or delete this journal and the files it lists"});
        } else {
          plan.recovering = true;
        }
      }

      for (PlannedFile &file : files) {
        const auto current = Files::Read(root / file.path);
        FileStatus status = FileStatus::New;
        if (current && file.role == FileRole::Root) {
          status = FileStatus::Kept; // la raíz ya tenía su CMakeLists.txt o su Content/Config.json
        } else if (current && plan.recovering && journal->files.contains(file.path) &&
                   journal->files.at(file.path) == Sha256Hex(*current)) {
          status = FileStatus::Published;
        } else if (current && file.role == FileRole::Content) {
          // Contenido del autor (un nivel que dejó una retirada, por ejemplo): se respeta, nunca se sobrescribe (05 §4).
          status = FileStatus::Kept;
        } else if (current) {
          status = FileStatus::Conflict;
          plan.conflicts.push_back({file.path, "", plan.recovering
                                                       ? "changed after the interrupted create; its bytes were kept"
                                                       : "already exists and does not belong to project '" + descriptor.id + "'; nothing was written"});
        }
        plan.files.push_back({std::move(file), status});
      }
      return plan;
    }

    // Comprobaciones de entrada comunes a plan y create; lanza Failure(Invalid) antes de tocar el disco.
    Template CheckRequest(const Catalog &catalog, const CreateRequest &request, ResolveMode mode, Resolution &resolution) {
      std::vector<Problem> problems;
      ValidateDescriptor(request.descriptor, catalog, problems);
      if (!request.projectName.empty()) {
        ValidateProjectName(request.projectName, problems);
      }
      resolution = Resolve(request.descriptor, catalog, request.options, mode, problems);
      ThrowIfAny(problems);
      return LoadTemplate(catalog.root, catalog.FindProfile(request.descriptor.profile)->templateId);
    }
  } // namespace

  void ValidateProjectName(std::string_view name, std::vector<Problem> &problems) {
    // Targets que CMake reserva y los del propio motor: un proyecto con ese nombre no configuraría.
    static constexpr std::string_view RESERVED[] = {
        "all", "clean", "help", "install", "package", "test", "edit_cache", "rebuild_cache", "list_install_components",
        "all_build", "zero_check", "run_tests", "awesome_engine", "awesome_engine_runner",
        "awesome_engine_project_factory", "ae-project", "ae_project_core"};
    const std::string quoted = "'" + std::string(name) + "'";
    if (!Text::IsTargetName(name)) {
      problems.push_back({"(command line)", "--project", quoted + " must start with an ASCII letter and contain only letters, digits, '_' or '-' (at most " +
                                                             std::to_string(Text::MAX_ID_LENGTH) + ")"});
    } else if (std::ranges::find(RESERVED, Text::Lower(name)) != std::end(RESERVED)) {
      problems.push_back({"(command line)", "--project", quoted + " is a target that CMake or the engine already uses"});
    } else if (Text::IsWindowsDeviceName(name)) {
      problems.push_back({"(command line)", "--project", quoted + " is a reserved device name on Windows"});
    }
  }

  CreatePlan PlanCreate(const Catalog &catalog, const CreateRequest &request) {
    Resolution resolution;
    const Template plate = CheckRequest(catalog, request, ResolveMode::Plan, resolution);
    CreatePlan plan = Classify(request, plate);
    plan.resolution = std::move(resolution);
    return plan;
  }

  PublishReport Create(const Catalog &catalog, const CreateRequest &request, const StepHook &hook,
                       std::chrono::milliseconds wait) {
    Resolution resolution;
    const Template plate = CheckRequest(catalog, request, ResolveMode::Strict, resolution);
    const std::filesystem::path &root = request.root;
    const std::string &id = request.descriptor.id;

    Files::ExclusiveLock lock(LockPath(root), "authoring", wait);
    // Bajo el bloqueo se vuelve a mirar el disco: otro autor pudo publicar mientras esperábamos.
    const CreatePlan plan = Classify(request, plate);
    ThrowIfAny(plan.conflicts, FailureKind::Conflict);

    const auto journalPath = JournalPath(root, id + ".create");
    const auto staging = StagingFolder(root, id + ".create");
    PublishReport report;
    for (const FilePlan &entry : plan.files) {
      if (entry.status != FileStatus::New) {
        report.kept.push_back(entry.file.path);
      }
    }
    if (plan.complete) {
      RemoveJournal(journalPath); // restos de un intento que llegó a publicar el descriptor
      RemoveStaging(staging);
      return report;
    }

    // Paso 0: preparar todos los temporales y anotar en el diario qué se va a publicar.
    Files::RemoveTree(staging);
    Journal journal{Sha256Hex(plan.descriptorBytes), {}};
    for (std::size_t i = 0; i < plan.files.size(); ++i) {
      const FilePlan &entry = plan.files[i];
      if (entry.file.role != FileRole::Root) {
        journal.files.emplace(entry.file.path, Sha256Hex(entry.file.bytes));
      }
      if (entry.status == FileStatus::New) {
        Files::Write(staging / (std::to_string(i) + ".tmp"), entry.file.bytes);
      }
    }
    if (!plan.recovering) {
      WriteJournal(journalPath, staging, "create", id, journal);
    }
    int step = 0;
    Notify(hook, step++, "journal");

    // Pasos 1..N: raíz, cabeceras, fuentes y, al final, el descriptor que marca el proyecto como completo.
    for (std::size_t i = 0; i < plan.files.size(); ++i) {
      const FilePlan &entry = plan.files[i];
      if (entry.status != FileStatus::New) {
        continue;
      }
      if (!Files::PublishNew(staging / (std::to_string(i) + ".tmp"), root / Text::PathFromUtf8(entry.file.path))) {
        throw Failure(FailureKind::Conflict, {{entry.file.path, "", "appeared while publishing; it was kept and the journal allows a retry"}});
      }
      report.published.push_back(entry.file.path);
      Notify(hook, step++, entry.file.path);
    }

    RemoveJournal(journalPath);
    RemoveStaging(staging);
    Notify(hook, step, "cleanup");
    report.outcome = plan.recovering ? Outcome::Recovered : Outcome::Created;
    return report;
  }

  PreparedPart PrepareAddPart(const Catalog &catalog, const std::filesystem::path &root, std::string_view id,
                              std::string_view part) {
    const std::string file = DescriptorPath(id);
    const auto bytes = Files::Read(root / file);
    if (!bytes) {
      throw Failure(FailureKind::Invalid, {{file, "", "does not exist; create the project before adding parts"}});
    }
    std::vector<Problem> problems;
    const auto descriptor = ParseDescriptor(*bytes, file, problems);
    if (descriptor) {
      ValidateDescriptor(*descriptor, catalog, problems);
      ValidateIdentifier(part, catalog, "(command line)", "--part", true, problems);
      for (const std::string &existing : descriptor->parts) {
        if (existing != part && Text::Lower(existing) == Text::Lower(part)) {
          problems.push_back({file, "parts", "'" + std::string(part) + "' and '" + existing + "' are the same file on Windows"});
        }
      }
      if (!catalog.FindProfile(descriptor->profile)) {
        problems.push_back({file, "profile", "unknown profile '" + descriptor->profile + "'"});
      }
    }
    ThrowIfAny(problems);

    const Template plate = LoadTemplate(catalog.root, catalog.FindProfile(descriptor->profile)->templateId);
    PreparedPart prepared;
    prepared.root = root;
    prepared.id = id;
    prepared.part = part;
    prepared.baseSha256 = Sha256Hex(*bytes);
    prepared.declared = std::ranges::find(descriptor->parts, part) != descriptor->parts.end();
    prepared.descriptorBytes = prepared.declared ? *bytes : AddPartToDescriptor(*bytes, part);
    prepared.files = RenderPart(plate, id, part);
    return prepared;
  }

  PublishReport CommitAddPart(const PreparedPart &prepared, const StepHook &hook, std::chrono::milliseconds wait) {
    const std::filesystem::path &root = prepared.root;
    const std::string file = DescriptorPath(prepared.id);
    Files::ExclusiveLock lock(LockPath(root), "authoring", wait);

    // Bajo el bloqueo se relee el descriptor entero: si otro escritor lo cambió, no se pisa su publicación.
    const auto current = Files::Read(root / file);
    if (!current || Sha256Hex(*current) != prepared.baseSha256) {
      std::string paths;
      for (const PlannedFile &planned : prepared.files) {
        paths += (paths.empty() ? "" : ", ") + planned.path;
      }
      throw Failure(FailureKind::Conflict, {{file, "", "changed since add-part read it; nothing was published (prepared: " + paths +
                                                           "); review the descriptor and run add-part again"}});
    }

    const std::string name = prepared.id + ".part-" + prepared.part;
    const auto journalPath = JournalPath(root, name);
    const auto staging = StagingFolder(root, name);
    const auto journal = ReadJournal(root, journalPath);

    PublishReport report;
    std::vector<Problem> conflicts;
    std::vector<const PlannedFile *> pending;
    for (const PlannedFile &planned : prepared.files) {
      const auto existing = Files::Read(root / planned.path);
      if (!existing) {
        pending.push_back(&planned);
      } else if ((journal && journal->files.contains(planned.path) && journal->files.at(planned.path) == Sha256Hex(*existing)) ||
                 prepared.declared) {
        report.kept.push_back(planned.path); // ya publicado por un intento anterior, o par declarado y del autor
      } else {
        conflicts.push_back({planned.path, "", "already exists and is not part of '" + prepared.id + "'; nothing was written"});
      }
    }
    ThrowIfAny(conflicts, FailureKind::Conflict);
    if (prepared.declared && pending.empty()) {
      RemoveJournal(journalPath);
      RemoveStaging(staging);
      return report; // declarado y completo: se conservan los bytes actuales
    }

    Files::RemoveTree(staging);
    Journal entries{Sha256Hex(prepared.descriptorBytes), {}};
    for (const PlannedFile &planned : prepared.files) {
      entries.files.emplace(planned.path, Sha256Hex(planned.bytes));
    }
    for (std::size_t i = 0; i < pending.size(); ++i) {
      Files::Write(staging / (std::to_string(i) + ".tmp"), pending[i]->bytes);
    }
    if (!prepared.declared) {
      Files::Write(staging / "descriptor.tmp", prepared.descriptorBytes);
    }
    if (!journal) {
      WriteJournal(journalPath, staging, "add-part", prepared.id, entries);
    }
    int step = 0;
    Notify(hook, step++, "journal");

    for (std::size_t i = 0; i < pending.size(); ++i) {
      if (!Files::PublishNew(staging / (std::to_string(i) + ".tmp"), root / Text::PathFromUtf8(pending[i]->path))) {
        throw Failure(FailureKind::Conflict, {{pending[i]->path, "", "appeared while publishing; it was kept and the journal allows a retry"}});
      }
      report.published.push_back(pending[i]->path);
      Notify(hook, step++, pending[i]->path);
    }
    if (!prepared.declared) {
      // Sustitución atómica: el par solo entra en CMake cuando el descriptor ya lo nombra.
      Files::Replace(staging / "descriptor.tmp", root / file);
      report.published.push_back(file);
      Notify(hook, step++, file);
    }

    RemoveJournal(journalPath);
    RemoveStaging(staging);
    Notify(hook, step, "cleanup");
    report.outcome = journal ? Outcome::Recovered : Outcome::Created;
    return report;
  }

  PublishReport AddPart(const Catalog &catalog, const std::filesystem::path &root, std::string_view id,
                        std::string_view part, const StepHook &hook, std::chrono::milliseconds wait) {
    return CommitAddPart(PrepareAddPart(catalog, root, id, part), hook, wait);
  }

  PreparedEdit PrepareDescriptorEdit(const Catalog &catalog, const std::filesystem::path &root, std::string_view id,
                                     const DescriptorEditor &edit) {
    const std::string file = DescriptorPath(id);
    const auto bytes = Files::Read(root / file);
    if (!bytes) {
      throw Failure(FailureKind::Invalid, {{file, "", "does not exist"}});
    }
    PreparedEdit prepared;
    prepared.root = root;
    prepared.id = id;
    prepared.baseSha256 = Sha256Hex(*bytes);
    try {
      prepared.descriptorBytes = edit(*bytes);
    } catch (const nlohmann::json::exception &cause) {
      throw Failure(FailureKind::Invalid, {{file, "", std::string("is not valid JSON: ") + cause.what()}});
    }
    // El resultado se valida igual que un descriptor publicado: ningún editor deja uno que validate rechazaría por su forma.
    std::vector<Problem> problems;
    if (const auto descriptor = ParseDescriptor(prepared.descriptorBytes, file, problems)) {
      ValidateDescriptor(*descriptor, catalog, problems);
      if (descriptor->id != id) {
        problems.push_back({file, "id", "an edit cannot change the ID of the project"});
      }
    }
    ThrowIfAny(problems);
    prepared.changed = prepared.descriptorBytes != *bytes;
    if (prepared.changed) {
      // Tampoco deja la raíz peor: con la edición en su sitio no aparece ningún problema nuevo, en ese descriptor ni en otro
      // (un asset que no existe, una posición de menú repetida). Lo que ya fallaba antes no impide editar.
      std::vector<Problem> before, after;
      (void)LoadProjects(catalog, root, {}, ResolveMode::Plan, before);
      (void)LoadProjects(catalog, root, {}, ResolveMode::Plan, after, {{file, prepared.descriptorBytes}});
      std::set<std::string> known;
      for (const Problem &problem : before) {
        known.insert(Format(problem));
      }
      for (const Problem &problem : after) {
        if (!known.contains(Format(problem))) {
          problems.push_back(problem);
        }
      }
      ThrowIfAny(problems);
    }
    return prepared;
  }

  PublishReport CommitDescriptorEdit(const PreparedEdit &prepared, std::chrono::milliseconds wait) {
    PublishReport report;
    if (!prepared.changed) {
      return report; // Unchanged: nada que escribir
    }
    const std::string file = DescriptorPath(prepared.id);
    Files::ExclusiveLock lock(LockPath(prepared.root), "authoring", wait);
    // Bajo el bloqueo se relee: si otro escritor lo cambió desde que se preparó la edición, no se pisa.
    const auto current = Files::Read(prepared.root / file);
    if (!current || Sha256Hex(*current) != prepared.baseSha256) {
      throw Failure(FailureKind::Conflict, {{file, "", "changed since the editor read it; nothing was written; read it again and repeat the change"}});
    }
    const auto staging = StagingFolder(prepared.root, prepared.id + ".edit");
    Files::RemoveTree(staging);
    Files::Write(staging / "descriptor.tmp", prepared.descriptorBytes);
    Files::Replace(staging / "descriptor.tmp", prepared.root / file); // atómico: un lector ve el anterior o el nuevo
    RemoveStaging(staging);
    report.published.push_back(file);
    report.outcome = Outcome::Created;
    return report;
  }

  namespace {
    // Lista ordenada y sin repetidos: dos órdenes de la misma petición producen el mismo descriptor.
    std::vector<std::string> SortedRequestList(std::vector<std::string> values, const char *field) {
      std::ranges::sort(values);
      if (const auto repeated = std::ranges::adjacent_find(values); repeated != values.end()) {
        throw Failure(FailureKind::Invalid, {{"(request)", field, "repeats '" + *repeated + "'"}});
      }
      return values;
    }
  } // namespace

  Descriptor DescriptorFromRequest(const AuthorRequest &request, const Catalog &catalog) {
    Descriptor descriptor;
    descriptor.catalogVersion = catalog.catalogVersion;
    descriptor.id = request.id;
    descriptor.profile = request.profile;
    descriptor.file = DescriptorPath(descriptor.id);
    descriptor.enable = SortedRequestList(request.enable, "enable");
    descriptor.disable = SortedRequestList(request.disable, "disable");
    descriptor.parts = SortedRequestList(request.parts, "parts");
    descriptor.menu.visible = !request.hidden;
    descriptor.menu.order = request.order;
    descriptor.menu.title = request.title.value_or(descriptor.id); // sin título, el botón muestra el ID
    if (request.controls) {
      descriptor.menu.controls = *request.controls;
    } else if (const Profile *profile = catalog.FindProfile(descriptor.profile); profile && profile->available) {
      descriptor.menu.controls = LoadTemplate(catalog.root, profile->templateId).defaultControls;
    }
    return descriptor;
  }

  std::string FileStatusLabel(FileStatus status) {
    switch (status) {
    case FileStatus::New:
      return "new";
    case FileStatus::Kept:
      return "kept";
    case FileStatus::Published:
      return "published";
    case FileStatus::Unchanged:
      return "unchanged";
    case FileStatus::Conflict:
      return "CONFLICT";
    }
    return "";
  }
} // namespace AeProject
