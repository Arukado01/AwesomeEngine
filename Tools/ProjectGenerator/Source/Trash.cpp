#include "ProjectGenerator/Trash.h"

#include "JsonFields.h"
#include "ProjectGenerator/Diagnostics.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Project.h"
#include "ProjectGenerator/Sha256.h"
#include "ProjectGenerator/Templates.h"
#include "ProjectGenerator/Text.h"

#include <algorithm>
#include <chrono>
#include <format>
#include <optional>
#include <system_error>

namespace AeProject {
  namespace {
    namespace fs = std::filesystem;
    using JsonFields::Json;

    struct Move {
      std::string path; // relativa a la raíz, con '/'
      std::string sha256; // huella de sus bytes al empezar la operación
    };

    // Diario de una retirada o de una restauración: qué se mueve, con qué huella y con qué carpeta de .ae-trash.
    struct MoveJournal {
      std::string trash; // nombre de la carpeta dentro de .ae-trash
      std::vector<Move> files; // en el orden de la operación
    };

    fs::path FromUtf8(std::string_view path) { return Text::PathFromUtf8(std::string(path)); }
    std::string Relative(const fs::path &root, const fs::path &path) { return Text::PathToUtf8(path.lexically_relative(root)); }

    fs::path JournalFile(const fs::path &root, std::string_view id, std::string_view operation) {
      return ProjectsFolder(root) / ".ae-journal" / FromUtf8(std::string(id) + "." + std::string(operation) + ".json");
    }

    void Notify(const StepHook &hook, int step, std::string_view what) {
      if (hook) {
        hook(step, what);
      }
    }

    // Un nombre de carpeta de .ae-trash: <ID>-<marca>, sin separadores ni nada que salga de ella.
    bool IsTrashName(std::string_view name) {
      return !name.empty() && name.size() < 120 && std::ranges::all_of(name, [](char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
      });
    }

    std::string Sha256Of(const fs::path &file) {
      const auto bytes = Files::Read(file);
      return bytes ? Sha256Hex(*bytes) : std::string();
    }

    std::optional<MoveJournal> ReadJournal(const fs::path &root, const fs::path &path) {
      const auto bytes = Files::Read(path);
      if (!bytes) {
        return std::nullopt;
      }
      const std::string file = Relative(root, path);
      std::vector<Problem> problems;
      const auto json = JsonFields::Parse(*bytes, file, problems);
      bool valid = json && json->is_object() && json->value("trash", Json()).is_string() && json->value("files", Json()).is_array();
      MoveJournal journal;
      if (valid) {
        journal.trash = (*json)["trash"].get<std::string>();
        valid = IsTrashName(journal.trash);
        for (const Json &entry : (*json)["files"]) {
          // Un diario manipulado no puede llevar archivos fuera de la raíz: cada ruta se comprueba como un asset.
          if (!entry.is_object() || !entry.value("path", Json()).is_string() || !entry.value("sha256", Json()).is_string() ||
              !Text::RelativePathProblem(entry["path"].get<std::string>()).empty()) {
            valid = false;
            break;
          }
          journal.files.push_back({entry["path"].get<std::string>(), entry["sha256"].get<std::string>()});
        }
      }
      if (!valid) {
        throw Failure(FailureKind::Conflict, {{file, "", "is not a readable progress journal; move the files it lists by hand, then delete it"}});
      }
      return journal;
    }

    // Se escribe completo junto a su sitio y se sustituye de una vez: un corte deja el anterior o el nuevo.
    void WriteJournal(const fs::path &path, std::string_view operation, std::string_view id, const MoveJournal &journal) {
      Json json = Json::object();
      json["operation"] = operation;
      json["id"] = id;
      json["trash"] = journal.trash;
      json["files"] = Json::array();
      for (const Move &move : journal.files) {
        json["files"].push_back({{"path", move.path}, {"sha256", move.sha256}});
      }
      fs::path temporary = path;
      temporary += ".tmp";
      Files::Write(temporary, json.dump(2) + "\n");
      Files::Replace(temporary, path);
    }

    void RemoveJournal(const fs::path &path) {
      std::error_code ec;
      fs::remove(path, ec);
      fs::remove(path.parent_path(), ec); // la carpeta solo se borra si quedó vacía
    }

    // Archivos de una carpeta, sin entrar en enlaces: un enlace dentro es un problema, porque no se mueve lo que no es suyo.
    void Collect(const fs::path &base, const fs::path &folder, std::vector<std::string> &files, std::vector<Problem> &problems) {
      std::error_code ec;
      if (!fs::exists(folder, ec)) {
        return;
      }
      if (Files::IsLink(folder)) {
        problems.push_back({Relative(base, folder), "", "is a link or a mount point; remove does not follow links, move it by hand first"});
        return;
      }
      std::vector<fs::path> entries;
      for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        entries.push_back(it->path());
      }
      std::ranges::sort(entries);
      for (const fs::path &entry : entries) {
        if (Files::IsLink(entry)) {
          problems.push_back({Relative(base, entry), "", "is a link or a mount point; remove does not follow links, move it by hand first"});
        } else if (fs::is_directory(entry, ec)) {
          Collect(base, entry, files, problems);
        } else if (fs::is_regular_file(entry, ec)) {
          files.push_back(Relative(base, entry));
        }
      }
    }

    // Lo que es del juego: descriptor, cuatro fuentes y sus carpetas. El descriptor va primero: sin él el build ya no lo compila.
    std::vector<std::string> GameFiles(const fs::path &root, std::string_view id) {
      const std::string descriptor = DescriptorPath(id);
      if (!Text::IsIdentifier(id) || !Files::ExistsExactCase(root, descriptor)) {
        throw Failure(FailureKind::Invalid, {{descriptor, "", "project '" + std::string(id) + "' does not exist in " + Text::PathToUtf8(root)}});
      }
      std::vector<std::string> files = {descriptor};
      std::vector<Problem> problems;
      const SourcePaths sources = PathsFor(id);
      for (const std::string &source : {sources.config, sources.types, sources.header, sources.source}) {
        if (Files::IsLink(root / FromUtf8(source))) {
          problems.push_back({source, "", "is a link; remove does not follow links, move it by hand first"});
        } else if (Files::ExistsExactCase(root, source)) {
          files.push_back(source);
        }
      }
      Collect(root, root / "Games" / "Include" / FromUtf8(id), files, problems);
      Collect(root, root / "Games" / "Source" / FromUtf8(id), files, problems);
      ThrowIfAny(problems);
      return files;
    }

    std::string Stamp() {
      return std::format("{:%Y%m%dT%H%M%S}Z", std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
    }

    // <ID>-<marca UTC>; si en el mismo segundo ya hay otra, -2, -3...
    std::string FreeTrashName(const fs::path &root, std::string_view id) {
      const std::string base = std::string(id) + "-" + Stamp();
      std::string name = base;
      std::error_code ec;
      for (int n = 2; fs::exists(TrashFolder(root) / FromUtf8(name), ec); ++n) {
        name = base + "-" + std::to_string(n);
      }
      return name;
    }

    // Borra las carpetas que quedaron vacías, de dentro hacia fuera y sin entrar en enlaces.
    void PruneEmpty(const fs::path &folder) {
      std::error_code ec;
      if (!fs::is_directory(folder, ec) || Files::IsLink(folder)) {
        return;
      }
      std::vector<fs::path> children;
      for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        children.push_back(it->path());
      }
      for (const fs::path &child : children) {
        if (!Files::IsLink(child) && fs::is_directory(child, ec)) {
          PruneEmpty(child);
        }
      }
      fs::remove(folder, ec); // falla sin tocar nada si todavía tiene algo
    }

    // Devuelve un archivo de la papelera a su sitio, sin sustituir nunca lo que ya haya en la raíz.
    void MoveBack(const fs::path &root, const fs::path &box, const Move &move, PublishReport &report, std::vector<Problem> &conflicts) {
      const fs::path inRoot = root / FromUtf8(move.path);
      const fs::path inTrash = box / FromUtf8(move.path);
      std::error_code ec;
      if (const auto current = Files::Read(inRoot)) {
        if (Sha256Hex(*current) == move.sha256 || !fs::exists(inTrash, ec)) {
          report.kept.push_back(move.path); // ya volvió, o nunca llegó a moverse (quizá el autor lo cambió después del corte)
        } else {
          conflicts.push_back({move.path, "", "exists in the project with other bytes; it was kept and the removed copy stays in " + Relative(root, box)});
        }
      } else if (Sha256Of(inTrash) == move.sha256) {
        if (Files::PublishNew(inTrash, inRoot)) {
          report.published.push_back(move.path);
        } else {
          conflicts.push_back({move.path, "", "appeared while restoring; it was kept"});
        }
      } else {
        conflicts.push_back({move.path, "", "is missing from " + Relative(root, box)});
      }
    }

    // Las fuentes primero y el descriptor al final: el juego solo vuelve al build cuando ya tiene todos sus archivos.
    std::vector<std::string> RestoreOrder(std::vector<std::string> files, std::string_view id) {
      const std::string descriptor = DescriptorPath(id);
      std::ranges::stable_partition(files, [&descriptor](const std::string &file) { return file != descriptor; });
      return files;
    }

    std::string StampOf(const TrashEntry &entry) { return entry.name.substr(entry.id.size()); }
  } // namespace

  std::filesystem::path TrashFolder(const std::filesystem::path &root) { return ProjectsFolder(root) / ".ae-trash"; }

  RemovePlan PlanRemove(const std::filesystem::path &root, std::string_view id) {
    RemovePlan plan;
    plan.id = id;
    if (const std::optional<MoveJournal> journal = ReadJournal(root, JournalFile(root, id, "remove"))) {
      plan.recovering = true;
      plan.trash = journal->trash;
      for (const Move &move : journal->files) {
        plan.files.push_back(move.path);
      }
      return plan;
    }
    plan.files = GameFiles(root, id);
    plan.trash = FreeTrashName(root, id);
    return plan;
  }

  PublishReport Remove(const std::filesystem::path &root, std::string_view id, const StepHook &hook, std::chrono::milliseconds wait) {
    Files::ExclusiveLock lock(AuthoringLockPath(root), "authoring", wait);
    const fs::path journalPath = JournalFile(root, id, "remove");
    // Bajo el bloqueo se vuelve a mirar el disco: otro escritor pudo cambiar la raíz mientras se esperaba.
    std::optional<MoveJournal> journal = ReadJournal(root, journalPath);
    const bool recovering = journal.has_value();
    if (!journal) {
      if (const fs::path restoring = JournalFile(root, id, "restore"); fs::exists(restoring)) {
        throw Failure(FailureKind::Conflict, {{Relative(root, restoring), "", "an interrupted restore of '" + std::string(id) +
                                                                                  "' is pending; run ae-project restore to finish it first"}});
      }
      MoveJournal fresh;
      fresh.trash = FreeTrashName(root, id);
      for (const std::string &file : GameFiles(root, id)) {
        fresh.files.push_back({file, Sha256Of(root / FromUtf8(file))});
      }
      fs::create_directories(TrashFolder(root) / FromUtf8(fresh.trash));
      WriteJournal(journalPath, "remove", id, fresh);
      journal = std::move(fresh);
    }
    int step = 0;
    Notify(hook, step++, "journal");

    // Pasos 1..N: el descriptor y después las fuentes; cada uno se mueve entero o se queda donde estaba.
    const fs::path box = TrashFolder(root) / FromUtf8(journal->trash);
    PublishReport report;
    report.trash = journal->trash;
    std::vector<Problem> conflicts;
    for (const Move &move : journal->files) {
      const fs::path from = root / FromUtf8(move.path);
      const fs::path to = box / FromUtf8(move.path);
      if (const auto current = Files::Read(from)) {
        if (Sha256Hex(*current) != move.sha256) {
          conflicts.push_back({move.path, "", "changed after the interrupted remove; it was kept in place"});
        } else if (Files::PublishNew(from, to)) {
          report.published.push_back(move.path);
        } else {
          conflicts.push_back({move.path, "", "is already in " + Relative(root, box) + " with other bytes; both were kept"});
        }
      } else if (Sha256Of(to) == move.sha256) {
        report.kept.push_back(move.path); // lo movió el intento anterior
      } else {
        conflicts.push_back({move.path, "", "is neither in the project nor in " + Relative(root, box)});
      }
      Notify(hook, step++, move.path);
    }
    ThrowIfAny(conflicts, FailureKind::Conflict); // el diario se queda: remove o restore siguen sabiendo qué falta

    PruneEmpty(root / "Games" / "Include" / FromUtf8(id));
    PruneEmpty(root / "Games" / "Source" / FromUtf8(id));
    RemoveJournal(journalPath);
    Notify(hook, step, "cleanup");
    report.outcome = recovering ? Outcome::Recovered : Outcome::Created;
    return report;
  }

  std::vector<TrashEntry> ListTrash(const std::filesystem::path &root) {
    std::vector<TrashEntry> entries;
    std::error_code ec;
    for (fs::directory_iterator it(TrashFolder(root), ec), end; !ec && it != end; it.increment(ec)) {
      std::error_code status;
      if (!it->is_directory(status) || Files::IsLink(it->path())) {
        continue;
      }
      TrashEntry entry;
      entry.name = Text::PathToUtf8(it->path().filename());
      const std::size_t dash = entry.name.find('-');
      if (!IsTrashName(entry.name) || dash == std::string::npos || dash == 0) {
        continue;
      }
      entry.id = entry.name.substr(0, dash);
      std::vector<Problem> ignored;
      Collect(it->path(), it->path(), entry.files, ignored);
      for (const char *operation : {"remove", "restore"}) {
        try {
          const std::optional<MoveJournal> journal = ReadJournal(root, JournalFile(root, entry.id, operation));
          entry.interrupted = entry.interrupted || (journal && journal->trash == entry.name);
        } catch (const Failure &) {
          entry.interrupted = true; // un diario ilegible también es una operación a medias
        }
      }
      if (!entry.files.empty() || entry.interrupted) {
        entries.push_back(std::move(entry));
      }
    }
    std::ranges::sort(entries, [](const TrashEntry &a, const TrashEntry &b) {
      return StampOf(a) != StampOf(b) ? StampOf(a) > StampOf(b) : a.name < b.name;
    });
    return entries;
  }

  PublishReport Restore(const std::filesystem::path &root, std::string_view id, std::string_view name, const StepHook &hook,
                        std::chrono::milliseconds wait) {
    Files::ExclusiveLock lock(AuthoringLockPath(root), "authoring", wait);
    PublishReport report;
    std::vector<Problem> conflicts;
    int step = 0;

    // Una retirada cortada se deshace: vuelve lo que se movió, en orden inverso, de modo que el descriptor llega el último.
    const fs::path removing = JournalFile(root, id, "remove");
    if (const std::optional<MoveJournal> pending = ReadJournal(root, removing)) {
      if (!name.empty() && name != pending->trash) {
        throw Failure(FailureKind::Conflict, {{Relative(root, removing), "", "an interrupted remove of '" + std::string(id) + "' into " + pending->trash +
                                                                                 " is pending; restore it first, without naming another copy"}});
      }
      const fs::path box = TrashFolder(root) / FromUtf8(pending->trash);
      report.trash = pending->trash;
      Notify(hook, step++, "journal");
      for (auto it = pending->files.rbegin(); it != pending->files.rend(); ++it) {
        MoveBack(root, box, *it, report, conflicts);
        Notify(hook, step++, it->path);
      }
      ThrowIfAny(conflicts, FailureKind::Conflict);
      PruneEmpty(box);
      std::error_code ec;
      fs::remove(TrashFolder(root), ec); // solo si no queda ninguna otra retirada
      RemoveJournal(removing);
      Notify(hook, step, "cleanup");
      report.outcome = Outcome::Recovered;
      return report;
    }

    const fs::path journalPath = JournalFile(root, id, "restore");
    std::optional<MoveJournal> journal = ReadJournal(root, journalPath);
    const bool recovering = journal.has_value();
    if (!journal) {
      std::string chosen(name);
      if (chosen.empty()) {
        for (const TrashEntry &entry : ListTrash(root)) {
          if (entry.id == id && !entry.interrupted) {
            chosen = entry.name; // la retirada más reciente de ese juego
            break;
          }
        }
      }
      const fs::path box = TrashFolder(root) / FromUtf8(chosen);
      std::error_code ec;
      if (chosen.empty() || !IsTrashName(chosen) || !chosen.starts_with(std::string(id) + "-") || !fs::is_directory(box, ec)) {
        throw Failure(FailureKind::Invalid, {{Relative(root, TrashFolder(root)), "", "there is no removed copy of '" + std::string(id) +
                                                                                        (name.empty() ? std::string() : "' named '" + std::string(name)) + "'"}});
      }
      std::vector<std::string> files;
      std::vector<Problem> problems;
      Collect(box, box, files, problems);
      if (std::ranges::find(files, DescriptorPath(id)) == files.end()) {
        problems.push_back({Relative(root, box), "", "has no " + DescriptorPath(id) + "; it is not a removed copy of '" + std::string(id) + "'"});
      }
      ThrowIfAny(problems);
      // Antes de mover nada: ninguno de sus archivos puede existir ya en la raíz, por ejemplo por un juego nuevo con el mismo ID.
      for (const std::string &file : files) {
        if (fs::exists(root / FromUtf8(file), ec)) {
          conflicts.push_back({file, "", "already exists in the project; nothing was restored"});
        }
      }
      ThrowIfAny(conflicts, FailureKind::Conflict);
      MoveJournal fresh;
      fresh.trash = chosen;
      for (const std::string &file : RestoreOrder(std::move(files), id)) {
        fresh.files.push_back({file, Sha256Of(box / FromUtf8(file))});
      }
      WriteJournal(journalPath, "restore", id, fresh);
      journal = std::move(fresh);
    }
    Notify(hook, step++, "journal");

    const fs::path box = TrashFolder(root) / FromUtf8(journal->trash);
    report.trash = journal->trash;
    for (const Move &move : journal->files) {
      MoveBack(root, box, move, report, conflicts);
      Notify(hook, step++, move.path);
    }
    ThrowIfAny(conflicts, FailureKind::Conflict);
    PruneEmpty(box);
    std::error_code ec;
    fs::remove(TrashFolder(root), ec);
    RemoveJournal(journalPath);
    Notify(hook, step, "cleanup");
    report.outcome = recovering ? Outcome::Recovered : Outcome::Created;
    return report;
  }
} // namespace AeProject
