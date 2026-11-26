#include "Editor/Samples.h"

#include "ChildProcess.h"
#include "Editor/BuildRunner.h"
#include "Editor/ProjectManager.h"
#include "Editor/RootStatus.h"
#include "ProjectGenerator/Diagnostics.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Text.h"

#include <algorithm>
#include <cctype>
#include <set>
#include <system_error>
#include <utility>

namespace AeEditor {
  namespace {
    namespace fs = std::filesystem;
    constexpr std::size_t MAX_OUTPUT_LINES = 2000;
    constexpr std::string_view ERROR_MARK = "AE_SAMPLE_ERROR: ";
    constexpr std::string_view VERIFIED_MARK = "AE_SAMPLE_VERIFIED: ";

    std::string Utf8(const fs::path &path) { return AeProject::Text::PathToUtf8(path); }
    std::wstring Wide(const std::string &utf8) { return AeProject::Text::PathFromUtf8(utf8).wstring(); }
    std::wstring Quoted(const std::wstring &text) { return L"\"" + text + L"\""; }

    std::string Trim(std::string_view text) {
      const auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
      while (!text.empty() && space(text.front())) {
        text.remove_prefix(1);
      }
      while (!text.empty() && space(text.back())) {
        text.remove_suffix(1);
      }
      return std::string(text);
    }

    std::string Lower(std::string text) {
      std::ranges::transform(text, text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      return text;
    }

    bool Hex(std::string_view text, std::size_t length) {
      return text.size() == length && std::ranges::all_of(text, [](unsigned char c) { return std::isxdigit(c) != 0; });
    }

    // Un ID es el nombre de su carpeta: minúsculas, cifras, guiones y guiones bajos, sin rutas.
    bool ValidId(std::string_view id) {
      return !id.empty() && id.size() <= 64 &&
             std::ranges::all_of(id, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_'; });
    }

    std::optional<std::string> Text(const nlohmann::json &object, const char *key) {
      const auto found = object.find(key);
      if (found == object.end() || !found->is_string()) {
        return std::nullopt;
      }
      return found->get<std::string>();
    }

    // La marca de fallo del script con las líneas que la continúan: CMake parte los mensajes largos.
    std::optional<std::pair<std::string, std::string>> ScriptError(const std::vector<std::string> &lines) {
      for (std::size_t index = 0; index < lines.size(); ++index) {
        const std::size_t at = lines[index].find(ERROR_MARK);
        if (at == std::string::npos) {
          continue;
        }
        std::string text = Trim(std::string_view(lines[index]).substr(at + ERROR_MARK.size()));
        for (std::size_t next = index + 1; next < lines.size(); ++next) {
          const std::string line = Trim(lines[next]);
          if (line.empty() || line.starts_with("Call Stack") || line.starts_with("CMake Error")) {
            break;
          }
          text += " " + line;
        }
        const std::size_t colon = text.find(": ");
        return colon == std::string::npos ? std::pair(text, std::string()) : std::pair(text.substr(0, colon), text.substr(colon + 2));
      }
      return std::nullopt;
    }

    // La última línea «fatal:» o «error:» de git: la causa de una descarga fallida tal como la dio la red.
    std::string ToolError(const std::vector<std::string> &lines) {
      for (auto line = lines.rbegin(); line != lines.rend(); ++line) {
        const std::string text = Trim(*line);
        if (text.starts_with("fatal:") || text.starts_with("error:")) {
          return text;
        }
      }
      return {};
    }
  } // namespace

  const SampleInfo *SamplesManifest::Find(std::string_view id) const {
    const auto found = std::ranges::find_if(samples, [id](const SampleInfo &sample) { return sample.id == id; });
    return found != samples.end() ? &*found : nullptr;
  }

  SamplesManifest ReadSamplesManifest(const nlohmann::json &document, std::vector<std::string> &problems) {
    SamplesManifest manifest;
    if (!document.is_object()) {
      problems.push_back("the manifest must be a JSON object");
      return manifest;
    }
    const auto version = document.find("schemaVersion");
    if (version == document.end() || !version->is_number_integer() || version->get<int>() != SAMPLES_SCHEMA_VERSION) {
      problems.push_back("schemaVersion: expected " + std::to_string(SAMPLES_SCHEMA_VERSION));
      return manifest;
    }
    const auto list = document.find("samples");
    if (list == document.end() || !list->is_array()) {
      problems.push_back("samples: expected a list");
      return manifest;
    }
    std::set<std::string> ids;
    for (std::size_t index = 0; index < list->size(); ++index) {
      const nlohmann::json &item = (*list)[index];
      const std::string where = "samples[" + std::to_string(index) + "]";
      bool valid = true;
      const auto bad = [&](const std::string &field, const std::string &why) {
        problems.push_back(where + "." + field + ": " + why + "; the sample is ignored");
        valid = false;
      };
      if (!item.is_object()) {
        problems.push_back(where + ": expected an object; the sample is ignored");
        continue;
      }
      SampleInfo sample;
      sample.id = Text(item, "id").value_or("");
      if (!ValidId(sample.id)) {
        bad("id", "expected lowercase letters, digits and dashes");
      } else if (!ids.insert(sample.id).second) {
        bad("id", "it is repeated");
      }
      sample.title = Text(item, "title").value_or(sample.id);
      sample.summary = Text(item, "summary").value_or("");
      sample.project = Text(item, "project").value_or(sample.id);
      sample.engine = Text(item, "engine").value_or("");
      if (const auto bytes = item.find("bytes"); bytes != item.end()) {
        if (bytes->is_number_unsigned()) {
          sample.bytes = bytes->get<std::uint64_t>();
        } else {
          bad("bytes", "expected a size in bytes");
        }
      }
      const auto source = item.find("source");
      if (source == item.end() || !source->is_object()) {
        bad("source", "expected an object");
        continue;
      }
      const std::string type = Text(*source, "type").value_or("");
      if (type == "git") {
        sample.source.type = SampleSource::Type::Git;
        sample.source.url = Text(*source, "url").value_or("");
        sample.source.ref = Text(*source, "ref").value_or("");
        sample.source.commit = Lower(Text(*source, "commit").value_or(""));
        if (sample.source.url.empty()) {
          bad("source.url", "expected the repository URL");
        }
        if (sample.source.ref.empty()) {
          bad("source.ref", "expected a tag; a moving branch is not accepted");
        }
        if (!Hex(sample.source.commit, 40)) {
          bad("source.commit", "expected the full commit of the tag (40 hexadecimal digits)");
        }
      } else if (type == "archive") {
        sample.source.type = SampleSource::Type::Archive;
        sample.source.url = Text(*source, "url").value_or("");
        sample.source.sha256 = Lower(Text(*source, "sha256").value_or(""));
        if (sample.source.url.empty()) {
          bad("source.url", "expected the URL of the archive");
        }
        if (!Hex(sample.source.sha256, 64)) {
          bad("source.sha256", "expected the SHA-256 of the archive (64 hexadecimal digits)");
        }
      } else if (type == "path") {
        sample.source.type = SampleSource::Type::Path;
        sample.source.path = AeProject::Text::PathFromUtf8(Text(*source, "path").value_or(""));
        if (sample.source.path.empty()) {
          bad("source.path", "expected a folder");
        }
      } else {
        bad("source.type", "expected git, archive or path");
      }
      if (valid) {
        manifest.samples.push_back(std::move(sample));
      }
    }
    return manifest;
  }

  std::optional<SamplesManifest> LoadSamplesManifest(const std::filesystem::path &file, std::vector<std::string> &problems, std::string &error) {
    std::optional<std::string> bytes;
    try {
      bytes = AeProject::Files::Read(file);
    } catch (const AeProject::Failure &failure) {
      error = failure.Problems().empty() ? Utf8(file) : AeProject::Format(failure.Problems().front());
      return std::nullopt;
    }
    if (!bytes) {
      error = Utf8(file) + ": the file does not exist";
      return std::nullopt;
    }
    const nlohmann::json document = nlohmann::json::parse(*bytes, nullptr, false);
    if (document.is_discarded()) {
      error = Utf8(file) + ": it is not valid JSON";
      return std::nullopt;
    }
    return ReadSamplesManifest(document, problems);
  }

  std::filesystem::path SamplesFolder(const std::filesystem::path &projectsFolder) { return projectsFolder / "Samples"; }

  std::filesystem::path SampleDestination(const std::filesystem::path &projectsFolder, const SampleInfo &sample) {
    return SamplesFolder(projectsFolder) / AeProject::Text::PathFromUtf8(sample.id);
  }

  std::filesystem::path SampleStaging(const std::filesystem::path &projectsFolder, const SampleInfo &sample) {
    return SamplesFolder(projectsFolder) / ".ae-staging" / AeProject::Text::PathFromUtf8(sample.id);
  }

  SampleHooks HooksFor(ProjectManager &manager) {
    SampleHooks hooks;
    hooks.validate = [&manager](const std::filesystem::path &root) -> std::string {
      if (manager.Catalog() == nullptr) {
        return manager.CatalogError();
      }
      const RootReport report = InspectRoot(*manager.Catalog(), manager.BuildOptions(), root, manager.Engine().engineDir);
      if (CanOpen(report.state) && !report.games.empty()) {
        return {};
      }
      return report.diagnostic.empty() ? Utf8(root) + ": it is not a valid project root" : report.diagnostic;
    };
    hooks.registerRoot = [&manager](const std::filesystem::path &root) -> std::string {
      const AddResult added = manager.AddExisting(root, true);
      if (added.Listed()) {
        return {};
      }
      return added.detail.empty() ? Utf8(root) + ": it could not be registered" : added.detail;
    };
    return hooks;
  }

  SampleInstaller::SampleInstaller() : process_(std::make_unique<ChildProcess>()) {}

  SampleInstaller::~SampleInstaller() { Cancel(); }

  void SampleInstaller::Fail(SampleFailure failure, std::string detail) {
    failure_ = failure;
    detail_ = std::move(detail);
    state_ = SampleState::Failed;
  }

  void SampleInstaller::DropStaging() {
    if (staging_.empty()) {
      return;
    }
    (void)AeProject::Files::RemoveTree(staging_);
    (void)AeProject::Files::RemoveTree(fs::path(staging_.wstring() + L".download")); // el archivo de una descarga a medias
    (void)AeProject::Files::RemoveTree(fs::path(staging_.wstring() + L".inner"));
    std::error_code ec;
    fs::remove(staging_.parent_path(), ec); // .ae-staging, si quedó vacía
  }

  void SampleInstaller::Consume(const std::string &text) {
    pending_ += text;
    std::size_t start = 0;
    for (std::size_t end = pending_.find('\n'); end != std::string::npos; end = pending_.find('\n', start)) {
      output_.push_back(Trim(std::string_view(pending_).substr(start, end - start)));
      start = end + 1;
    }
    pending_.erase(0, start);
    if (output_.size() > MAX_OUTPUT_LINES) {
      output_.erase(output_.begin(), output_.begin() + static_cast<std::ptrdiff_t>(output_.size() - MAX_OUTPUT_LINES));
    }
  }

  bool SampleInstaller::Start(const SampleInfo &sample, const std::filesystem::path &projectsFolder, const SampleSettings &settings, SampleHooks hooks) {
    if (Busy()) {
      failure_ = SampleFailure::Busy;
      detail_ = sample_.id;
      return false;
    }
    sample_ = sample;
    hooks_ = std::move(hooks);
    output_.clear();
    pending_.clear();
    failure_ = SampleFailure::None;
    detail_.clear();
    staging_.clear();
    std::error_code ec;

    // Una carpeta local se registra donde está, sin copiar nada (desarrollo y pruebas).
    if (sample.source.type == SampleSource::Type::Path) {
      destination_ = NormalizeFolder(sample.source.path);
      if (!fs::is_directory(destination_, ec)) {
        Fail(SampleFailure::Invalid, Utf8(destination_) + ": the folder does not exist");
        return false;
      }
      if (std::string problem = hooks_.validate ? hooks_.validate(destination_) : std::string(); !problem.empty()) {
        Fail(SampleFailure::Invalid, std::move(problem));
        return false;
      }
      if (std::string problem = hooks_.registerRoot ? hooks_.registerRoot(destination_) : std::string(); !problem.empty()) {
        Fail(SampleFailure::Register, std::move(problem));
        return false;
      }
      state_ = SampleState::Installed;
      return true;
    }

    // Todo lo que se puede saber antes de abrir una conexión se comprueba antes: el destino y las herramientas.
    destination_ = SampleDestination(projectsFolder, sample);
    if (fs::exists(destination_, ec) || ec) {
      Fail(SampleFailure::Occupied, Utf8(destination_));
      return false;
    }
    const std::wstring path = settings.path.value_or(std::wstring());
    std::string missing;
    for (const auto &[tool, needed] : {std::pair(L"cmake", true), std::pair(L"git", sample.source.type == SampleSource::Type::Git)}) {
      if (needed && !ToolInPath(tool, path)) {
        missing += (missing.empty() ? "" : ", ") + Utf8(fs::path(tool));
      }
    }
    if (!missing.empty()) {
      Fail(SampleFailure::MissingTools, missing);
      return false;
    }
    if (settings.script.empty() || !fs::is_regular_file(settings.script, ec)) {
      Fail(SampleFailure::CannotStart, Utf8(settings.script) + ": the download script is missing");
      return false;
    }
    staging_ = SampleStaging(projectsFolder, sample);
    DropStaging(); // lo que dejara una descarga anterior cortada en seco
    fs::create_directories(staging_.parent_path(), ec);

    std::wstring command = settings.cmake;
    const auto define = [&command](const std::string &name, const std::string &value) { command += L" " + Quoted(Wide("-D" + name + "=" + value)); };
    if (sample.source.type == SampleSource::Type::Git) {
      define("AE_SAMPLE_TYPE", "git");
      define("AE_SAMPLE_URL", sample.source.url);
      define("AE_SAMPLE_REF", sample.source.ref);
      define("AE_SAMPLE_COMMIT", sample.source.commit);
    } else {
      define("AE_SAMPLE_TYPE", "archive");
      define("AE_SAMPLE_URL", sample.source.url);
      define("AE_SAMPLE_SHA256", sample.source.sha256);
    }
    define("AE_SAMPLE_DESTINATION", Utf8(fs::path(staging_.generic_wstring())));
    command += L" -P " + Quoted(settings.script.generic_wstring());
    ++launches_;
    if (!process_->Start(command, SamplesFolder(projectsFolder), settings.path)) {
      Fail(SampleFailure::CannotStart, "the system did not start cmake");
      DropStaging();
      return false;
    }
    state_ = SampleState::Running;
    return true;
  }

  void SampleInstaller::Update() {
    if (state_ != SampleState::Running) {
      return;
    }
    Consume(process_->Drain());
    if (process_->Running()) {
      return;
    }
    const int code = process_->ExitCode().value_or(1);
    process_->Cancel(); // el hilo lector termina y deja lo último que quedaba en la tubería
    Consume(process_->Drain());
    if (!pending_.empty()) {
      Consume("\n");
    }
    Finish(code);
  }

  void SampleInstaller::Finish(int code) {
    std::error_code ec;
    if (code != 0) {
      const auto error = ScriptError(output_);
      const std::string tool = ToolError(output_);
      if (error && error->first == "verification") {
        Fail(SampleFailure::Verification, error->second);
      } else if (error && error->first == "usage") {
        Fail(SampleFailure::CannotStart, error->second);
      } else {
        std::string detail = tool.empty() ? (error ? error->second : "cmake ended with " + std::to_string(code)) : tool;
        Fail(SampleFailure::Download, std::move(detail));
      }
      DropStaging();
      return;
    }
    // Lo que el script dio por bueno se comprueba también aquí: el commit de la copia o la huella del archivo.
    if (sample_.source.type == SampleSource::Type::Git) {
      std::string head;
      try {
        head = Lower(Trim(AeProject::Files::Read(staging_ / ".git" / "HEAD").value_or("")));
      } catch (const AeProject::Failure &) {
        head.clear();
      }
      if (head != sample_.source.commit) {
        Fail(SampleFailure::Verification, "expected commit " + sample_.source.commit + ", got " + (head.empty() ? std::string("nothing") : head));
        DropStaging();
        return;
      }
    } else {
      const std::string expected = std::string(VERIFIED_MARK) + "sha256 " + sample_.source.sha256;
      if (std::ranges::none_of(output_, [&expected](const std::string &line) { return line.find(expected) != std::string::npos; })) {
        Fail(SampleFailure::Verification, "the download script did not confirm SHA-256 " + sample_.source.sha256);
        DropStaging();
        return;
      }
    }
    if (std::string problem = hooks_.validate ? hooks_.validate(staging_) : std::string(); !problem.empty()) {
      Fail(SampleFailure::Invalid, std::move(problem));
      DropStaging();
      return;
    }
    // Otro pudo ocupar el destino mientras se descargaba: tampoco entonces se toca.
    if (fs::exists(destination_, ec) || ec) {
      Fail(SampleFailure::Occupied, Utf8(destination_));
      DropStaging();
      return;
    }
    try {
      AeProject::Files::MoveFolder(staging_, destination_); // espera a que el antivirus suelte lo recién descargado (H-58)
    } catch (const AeProject::Failure &failure) {
      Fail(SampleFailure::Register, failure.Problems().empty() ? Utf8(destination_) : AeProject::Format(failure.Problems().front()));
      DropStaging();
      return;
    }
    DropStaging();
    if (std::string problem = hooks_.registerRoot ? hooks_.registerRoot(destination_) : std::string(); !problem.empty()) {
      (void)AeProject::Files::RemoveTree(destination_); // sin registrar no queda nada: era nuestra y estaba completa
      Fail(SampleFailure::Register, std::move(problem));
      return;
    }
    state_ = SampleState::Installed;
  }

  void SampleInstaller::Cancel() {
    if (state_ != SampleState::Running) {
      return;
    }
    process_->Cancel();
    Consume(process_->Drain());
    DropStaging();
    failure_ = SampleFailure::None;
    detail_.clear();
    state_ = SampleState::Cancelled;
  }

  unsigned long SampleInstaller::ActiveProcesses() const { return process_->ActiveProcesses(); }
} // namespace AeEditor
