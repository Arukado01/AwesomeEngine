#include "Editor/Levels/LevelFiles.h"

#include "Editor/Storage.h"
#include "ProjectGenerator/Diagnostics.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Text.h"

#include <algorithm>
#include <chrono>
#include <exception>
#include <format>
#include <system_error>

namespace AeEditor::Levels {
  namespace {
    namespace fs = std::filesystem;

    constexpr int MAX_TRASH_COPIES = 99; // copias apartadas con la misma marca de tiempo antes de rendirse

    FileResult Result(FileStatus status, std::string message, SceneDocument::Problems problems = {}) {
      FileResult result;
      result.status = status;
      result.message = std::move(message);
      result.problems = std::move(problems);
      return result;
    }

    // Todos los problemas de un fallo del generador en una sola línea, como Storage.
    std::string Describe(const AeProject::Failure &failure) {
      std::string text;
      for (const AeProject::Problem &problem : failure.Problems()) {
        text += (text.empty() ? "" : "; ") + AeProject::Format(problem);
      }
      return text.empty() ? std::string(failure.what()) : text;
    }

    FileResult CheckName(const std::string &name) {
      if (!SceneDocument::IsLevelName(name)) {
        return Result(FileStatus::InvalidName, "'" + name + "' is not a level name: an ASCII letter and then letters, digits, '_' or '-'");
      }
      return {};
    }

    // Un archivo nuevo sin sustituir ninguno: temporal en la misma carpeta y renombrado sin sobrescribir.
    FileResult Publish(const fs::path &target, const std::string &bytes, const std::string &shown) {
      const fs::path temporary = fs::path(target).concat(".new");
      try {
        AeProject::Files::Write(temporary, bytes);
        if (!AeProject::Files::PublishNew(temporary, target)) {
          std::error_code ec;
          fs::remove(temporary, ec); // el temporal es nuestro: el nivel que ya existía no se toca
          return Result(FileStatus::Exists, shown + ": a level with that name already exists");
        }
        return {};
      } catch (const AeProject::Failure &failure) {
        return Result(FileStatus::Failed, Describe(failure));
      } catch (const std::exception &cause) {
        return Result(FileStatus::Failed, shown + ": " + cause.what());
      }
    }

    // Un nivel como lo leería la escena: documento válido de esta versión y con el nombre de su archivo.
    FileResult Read(const fs::path &root, const std::string &project, const std::string &level, SceneDocument &document) {
      const std::string shown = LevelName(project, level);
      SceneDocument::ReadResult read = SceneDocument::Load(LevelPath(root, project, level), shown);
      switch (read.status) {
      case SceneDocument::Status::Missing:
        return Result(FileStatus::Missing, shown + ": the file does not exist");
      case SceneDocument::Status::IoError:
        return Result(FileStatus::Failed, shown + ": the file could not be read", std::move(read.problems));
      case SceneDocument::Status::FutureVersion:
        return Result(FileStatus::Unreadable, shown + ": a newer engine wrote it; it is not opened, so it stays as it is", std::move(read.problems));
      case SceneDocument::Status::Invalid:
        return Result(FileStatus::Unreadable, shown + ": it is not a valid level", std::move(read.problems));
      case SceneDocument::Status::Ok:
        break;
      }
      if (read.document->name != level) {
        return Result(FileStatus::Unreadable, shown + ": its name is '" + read.document->name + "', not the name of its file");
      }
      document = std::move(*read.document);
      FileResult result;
      result.problems = std::move(read.problems); // solo avisos
      return result;
    }
  } // namespace

  fs::path LevelsFolder(const fs::path &root, const std::string &project) {
    return root / AeProject::Text::PathFromUtf8(SCENES_FOLDER) / AeProject::Text::PathFromUtf8(project);
  }

  fs::path LevelPath(const fs::path &root, const std::string &project, const std::string &level) {
    return LevelsFolder(root, project) / AeProject::Text::PathFromUtf8(level + ".json");
  }

  std::string LevelName(const std::string &project, const std::string &level) {
    return std::string(SCENES_FOLDER) + "/" + project + "/" + level + ".json";
  }

  std::vector<std::string> ListLevels(const fs::path &root, const std::string &project) {
    std::vector<std::string> levels;
    std::error_code ec;
    for (fs::directory_iterator it(LevelsFolder(root, project), ec), last; !ec && it != last; it.increment(ec)) {
      if (!it->is_regular_file(ec) || it->path().extension() != ".json") {
        continue;
      }
      const std::string name = AeProject::Text::PathToUtf8(it->path().stem());
      if (SceneDocument::IsLevelName(name)) {
        levels.push_back(name);
      }
    }
    // Como los ve el autor: sin distinguir mayúsculas y, en un empate, por bytes.
    std::ranges::sort(levels, [](const std::string &a, const std::string &b) {
      const std::string left = AeProject::Text::Lower(a);
      const std::string right = AeProject::Text::Lower(b);
      return left != right ? left < right : a < b;
    });
    return levels;
  }

  SceneDocument NewLevel(const std::string &name, SceneDocument::Vector designSize) {
    SceneDocument document;
    document.name = name;
    document.layers = {{"fondo", 0, true, false}, {"mundo", 10, true, false}};
    SceneDocument::Object camera;
    camera.id = document.AllocateId();
    camera.name = "Camara";
    camera.layer = "mundo";
    camera.transform.position = {designSize[0] / 2, designSize[1] / 2};
    camera.components.emplace_back(SceneDocument::Camera{designSize, true});
    document.objects.push_back(std::move(camera));
    return document;
  }

  FileResult CreateLevel(const fs::path &root, const std::string &project, const std::string &name, SceneDocument::Vector designSize) {
    if (FileResult check = CheckName(name); !check) {
      return check;
    }
    const SceneDocument document = NewLevel(name, designSize);
    if (SceneDocument::Problems problems = document.Validate(); SceneDocument::HasErrors(problems)) {
      return Result(FileStatus::InvalidName, LevelName(project, name) + ": the new level would not be valid", std::move(problems));
    }
    return Publish(LevelPath(root, project, name), document.ToText(), LevelName(project, name));
  }

  FileResult DuplicateLevel(const fs::path &root, const std::string &project, const std::string &from, const std::string &to) {
    if (FileResult check = CheckName(to); !check) {
      return check;
    }
    SceneDocument document;
    if (FileResult read = Read(root, project, from, document); !read) {
      return read;
    }
    document.name = to;
    return Publish(LevelPath(root, project, to), document.ToText(), LevelName(project, to));
  }

  FileResult RenameLevel(const fs::path &root, const std::string &project, const std::string &from, const std::string &to) {
    if (from == to) {
      return Result(FileStatus::Unchanged, {});
    }
    if (FileResult check = CheckName(to); !check) {
      return check;
    }
    SceneDocument document;
    if (FileResult read = Read(root, project, from, document); !read) {
      return read;
    }
    document.name = to;
    FileResult published = Publish(LevelPath(root, project, to), document.ToText(), LevelName(project, to));
    if (!published) {
      return published;
    }
    if (FileResult removed = DeleteLevel(root, project, from); !removed) {
      published.warnings.push_back(removed.message + "; the level is now under both names");
    }
    return published;
  }

  FileResult DeleteLevel(const fs::path &root, const std::string &project, const std::string &name) {
    const fs::path file = LevelPath(root, project, name);
    const std::string shown = LevelName(project, name);
    std::error_code ec;
    if (!fs::is_regular_file(file, ec)) {
      return Result(FileStatus::Missing, shown + ": the file does not exist");
    }
    try {
      const fs::path trash = LevelsFolder(root, project) / LEVEL_TRASH;
      fs::create_directories(trash);
      const std::string stamp = std::format("{:%Y%m%dT%H%M%S}Z", std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
      for (int copy = 1; copy <= MAX_TRASH_COPIES; ++copy) {
        const std::string suffix = copy == 1 ? std::string() : "-" + std::to_string(copy);
        const fs::path target = trash / AeProject::Text::PathFromUtf8(name + "-" + stamp + suffix + ".json");
        if (AeProject::Files::PublishNew(file, target)) {
          FileResult result;
          result.message = shown + ": moved to " + LEVEL_TRASH + "/" + AeProject::Text::PathToUtf8(target.filename());
          return result;
        }
      }
      return Result(FileStatus::Failed, shown + ": the trash already has too many copies with this time stamp");
    } catch (const AeProject::Failure &failure) {
      return Result(FileStatus::Failed, Describe(failure));
    } catch (const std::exception &cause) {
      return Result(FileStatus::Failed, shown + ": " + cause.what());
    }
  }

  std::vector<std::string> RefreshRunCopies(const std::vector<fs::path> &runFolders, const std::string &project, const std::string &level,
                                            const std::string &bytes) {
    std::vector<std::string> failures;
    for (const fs::path &folder : runFolders) {
      std::error_code ec;
      if (!fs::is_directory(folder / "Content", ec)) {
        continue; // esa carpeta todavía no se configuró: el build copiará el nivel desde la raíz
      }
      if (std::string error = Storage::Replace(LevelPath(folder, project, level), bytes); !error.empty()) {
        failures.push_back(std::move(error));
      }
    }
    return failures;
  }

  FileResult LevelSession::Open(const fs::path &root, const std::string &project, const std::string &level) {
    SceneDocument document;
    FileResult result = Read(root, project, level, document);
    if (!result) {
      return result; // lo que estaba abierto sigue abierto
    }
    const Storage::ReadResult bytes = Storage::Read(LevelPath(root, project, level));
    if (bytes.status != Storage::ReadStatus::Ok) {
      return Result(FileStatus::Failed, bytes.message.empty() ? LevelName(project, level) + ": the file could not be read" : bytes.message);
    }
    root_ = root;
    project_ = project;
    level_ = level;
    file_ = LevelPath(root, project, level);
    bytes_ = bytes.bytes;
    warnings_ = result.problems;
    edit_.Reset(std::move(document));
    savedState_ = edit_.State();
    open_ = true;
    return result;
  }

  void LevelSession::Close() {
    edit_.Reset({});
    root_.clear();
    project_.clear();
    level_.clear();
    file_.clear();
    bytes_.clear();
    warnings_.clear();
    savedState_ = 0;
    open_ = false;
  }

  FileResult LevelSession::Save(bool overwrite) {
    const std::string shown = LevelName(project_, level_);
    if (!open_) {
      return Result(FileStatus::Failed, "no level is open");
    }
    if (edit_.Previewing()) {
      return Result(FileStatus::Failed, shown + ": a drag is in progress");
    }
    const Storage::ReadResult current = Storage::Read(file_);
    if (current.status == Storage::ReadStatus::IoError) {
      return Result(FileStatus::Failed, current.message);
    }
    // Lo que se escribe parte de lo leído: si alguien lo cambió o lo quitó desde entonces, se avisa en lugar de pisarlo.
    const bool outside = current.status == Storage::ReadStatus::Missing || current.bytes != bytes_;
    if (outside && !overwrite) {
      return Result(FileStatus::ChangedOutside,
                    shown + (current.status == Storage::ReadStatus::Missing ? ": it was removed outside the editor; nothing was written"
                                                                              : ": it changed outside the editor since it was read; nothing was written"));
    }
    if (!outside && !Dirty()) {
      return Result(FileStatus::Unchanged, {});
    }
    const std::string bytes = edit_.Document().ToText();
    if (std::string error = Storage::Replace(file_, bytes); !error.empty()) {
      return Result(FileStatus::Failed, std::move(error));
    }
    bytes_ = bytes;
    savedState_ = edit_.State();
    FileResult result;
    result.message = shown + ": saved";
    result.warnings = RefreshRunCopies(runFolders_, project_, level_, bytes);
    return result;
  }

  FileResult LevelSession::Reload() {
    if (!open_) {
      return Result(FileStatus::Failed, "no level is open");
    }
    const fs::path root = root_;
    const std::string project = project_;
    const std::string level = level_;
    return Open(root, project, level);
  }

  bool LevelSession::ChangedOutside() const {
    if (!open_) {
      return false;
    }
    const Storage::ReadResult current = Storage::Read(file_);
    return current.status == Storage::ReadStatus::Missing || (current.status == Storage::ReadStatus::Ok && current.bytes != bytes_);
  }
} // namespace AeEditor::Levels
