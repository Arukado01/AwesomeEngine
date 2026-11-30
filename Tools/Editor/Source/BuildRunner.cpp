#include "Editor/BuildRunner.h"

#include "ChildProcess.h"
#include "Platform.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Text.h"
#include "Utils/FileLock.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <regex>
#include <system_error>

namespace AeEditor {
  namespace {
    namespace fs = std::filesystem;
    constexpr std::size_t MAX_OUTPUT_LINES = 4000; // descarta lo más antiguo, una primera compilación da mil
    constexpr std::size_t MAX_DIAGNOSTICS = 500;
    constexpr std::size_t MAX_GAME_OUTPUT = 64 * 1024;

    std::wstring Wide(const std::string &utf8) { return AeProject::Text::PathFromUtf8(utf8).wstring(); }
    std::wstring Quoted(const std::wstring &text) { return L"\"" + text + L"\""; }
    std::string Utf8(const fs::path &path) { return AeProject::Text::PathToUtf8(path); }

    // Línea sin colores ANSI ni retorno de carro final.
    std::string PlainText(std::string_view line) {
      std::string text;
      text.reserve(line.size());
      for (std::size_t i = 0; i < line.size(); ++i) {
        if (line[i] == '\x1b' && i + 1 < line.size() && line[i + 1] == '[') {
          i += 2;
          while (i < line.size() && (line[i] < '@' || line[i] > '~')) {
            ++i;
          }
          continue;
        }
        text.push_back(line[i]);
      }
      while (!text.empty() && (text.back() == '\r' || text.back() == '\n')) {
        text.pop_back();
      }
      return text;
    }

    int Number(std::string_view text) {
      int value = 0;
      std::from_chars(text.data(), text.data() + text.size(), value);
      return value;
    }

    // Valor de una entrada de CMakeCache.txt.
    std::optional<std::string> CacheValue(const std::string &cache, std::string_view name) {
      std::size_t start = 0;
      while (start < cache.size()) {
        const std::size_t end = cache.find('\n', start);
        std::string_view line(cache.data() + start, (end == std::string::npos ? cache.size() : end) - start);
        if (!line.empty() && line.back() == '\r') {
          line.remove_suffix(1);
        }
        const std::size_t colon = line.find(':');
        const std::size_t equals = line.find('=');
        if (colon != std::string_view::npos && equals != std::string_view::npos && colon < equals && line.substr(0, colon) == name) {
          return std::string(line.substr(equals + 1));
        }
        start = end == std::string::npos ? cache.size() : end + 1;
      }
      return std::nullopt;
    }

    // Órdenes de ae-project con rutas que CMake no reinterpreta.
    std::wstring ConfigureCommand(const fs::path &root, const BuildSettings &settings) {
      std::wstring command = settings.cmake + L" -S " + Quoted(root.generic_wstring()) + L" -B " + Quoted((root / "Build").generic_wstring()) +
                             L" -G Ninja -DCMAKE_BUILD_TYPE=" + Wide(settings.configuration) + L" " +
                             Quoted(L"-DAE_ENGINE_DIR=" + settings.engine.generic_wstring());
      for (const std::string &argument : settings.configureArguments) {
        command += L" " + Quoted(Wide(argument));
      }
      return command;
    }

    std::wstring BuildCommand(const fs::path &root, const BuildSettings &settings) {
      std::wstring command = settings.cmake + L" --build " + Quoted((root / "Build").generic_wstring());
      if (!settings.targets.empty()) {
        command += L" --target";
        for (const std::string &target : settings.targets) {
          command += L" " + Quoted(Wide(target));
        }
      }
      return command;
    }

    // Lee un BOOL de CMake como lo entiende CMake.
    bool CacheOn(const std::optional<std::string> &value) {
      if (!value) {
        return false;
      }
      std::string upper = *value;
      std::ranges::transform(upper, upper.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
      const bool number = !upper.empty() && upper.find_first_not_of("0123456789") == std::string::npos;
      return upper == "ON" || upper == "TRUE" || upper == "YES" || upper == "Y" || (number && upper.find_first_not_of('0') != std::string::npos);
    }

    std::wstring TestCommand(const fs::path &root, const BuildSettings &settings) {
      return settings.ctest + L" --test-dir " + Quoted((root / "Build").generic_wstring()) + L" --output-on-failure";
    }
  } // namespace

  std::optional<BuildDiagnostic> ParseDiagnostic(std::string_view line, const std::filesystem::path &buildDir) {
    static const std::regex gcc(R"(^((?:[A-Za-z]:)?[^:]+):(\d+):(?:(\d+):)?\s*(fatal error|error|warning):\s*(.*)$)");
    static const std::regex msvc(R"(^(.+?)\((\d+)(?:,(\d+))?\)\s*:\s*(fatal error|error|warning)\s+[A-Za-z]+\d+\s*:\s*(.*)$)");
    const std::string text = PlainText(line);
    std::smatch match;
    if (!std::regex_match(text, match, gcc) && !std::regex_match(text, match, msvc)) {
      return std::nullopt;
    }
    BuildDiagnostic diagnostic;
    fs::path file = AeProject::Text::PathFromUtf8(match[1].str());
    diagnostic.file = (file.is_relative() ? buildDir / file : file).lexically_normal();
    diagnostic.line = Number(match[2].str());
    diagnostic.column = match[3].matched ? Number(match[3].str()) : 0;
    diagnostic.error = match[4].str() != "warning";
    diagnostic.message = match[5].str();
    return diagnostic;
  }

  std::optional<std::pair<int, int>> ParseProgress(std::string_view line) {
    if (line.size() < 5 || line.front() != '[') {
      return std::nullopt;
    }
    const std::size_t slash = line.find('/');
    const std::size_t close = line.find(']');
    if (slash == std::string_view::npos || close == std::string_view::npos || slash > close || slash == 1 || close == slash + 1) {
      return std::nullopt;
    }
    const std::string_view done = line.substr(1, slash - 1);
    const std::string_view total = line.substr(slash + 1, close - slash - 1);
    const auto digits = [](std::string_view text) { return std::ranges::all_of(text, [](char c) { return c >= '0' && c <= '9'; }); };
    if (!digits(done) || !digits(total)) {
      return std::nullopt;
    }
    return std::pair<int, int>{Number(done), Number(total)};
  }

  bool ToolInPath(std::wstring_view name, const std::wstring &path) {
    std::wstring value = path;
    if (value.empty()) {
      if (const std::optional<fs::path> environment = Platform::Environment("PATH")) {
        value = environment->wstring();
      }
    }
    std::vector<fs::path> folders;
    for (std::size_t start = 0; start <= value.size();) {
      const std::size_t end = value.find(L';', start);
      std::wstring folder = value.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start);
      if (folder.size() >= 2 && folder.front() == L'"' && folder.back() == L'"') {
        folder = folder.substr(1, folder.size() - 2);
      }
      if (!folder.empty()) {
        folders.emplace_back(folder);
      }
      if (end == std::wstring::npos) {
        break;
      }
      start = end + 1;
    }
    for (const fs::path &folder : folders) {
      for (const wchar_t *extension : {L".exe", L".cmd", L".bat", L""}) {
        std::error_code ec;
        if (fs::is_regular_file(folder / (std::wstring(name) + extension), ec)) {
          return true;
        }
      }
    }
    return false;
  }

  std::vector<std::string> MissingTools(const std::wstring &path) {
    const auto found = [&path](std::wstring_view name) { return ToolInPath(name, path); };
    std::vector<std::string> missing;
    if (!found(L"cmake")) {
      missing.emplace_back("cmake");
    }
    if (!found(L"ninja")) {
      missing.emplace_back("ninja");
    }
    if (!found(L"c++") && !found(L"g++") && !found(L"clang++") && !found(L"cl")) {
      missing.emplace_back("c++");
    }
    return missing;
  }

  std::filesystem::path BuildLockPath(const std::filesystem::path &root) { return root / "Build" / ".ae-build.lock"; }

  bool BuildInProgress(const std::filesystem::path &root) {
    std::error_code ec;
    const fs::path file = BuildLockPath(root);
    if (!fs::exists(file, ec)) {
      return false;
    }
    const FileLock probe(file); // si lo toma nadie compilaba, y lo suelta al salir
    return probe.Busy() || !probe.Held();
  }

  std::filesystem::path GameExecutable(const std::filesystem::path &root) {
    const fs::path build = root / "Build";
    const std::optional<std::string> cache = AeProject::Files::Read(build / "CMakeCache.txt");
    const std::optional<std::string> name = cache ? CacheValue(*cache, "CMAKE_PROJECT_NAME") : std::nullopt;
    if (!name || name->empty()) {
      return {};
    }
#ifdef _WIN32
    return build / AeProject::Text::PathFromUtf8(*name + ".exe");
#else
    return build / AeProject::Text::PathFromUtf8(*name);
#endif
  }

  std::filesystem::path EditorExecutable(const std::filesystem::path &root) {
    // Lo deja ae_add_project junto a Content/ y EditorAssets/.
    const fs::path game = GameExecutable(root);
    return game.empty() ? fs::path() : game.parent_path() / "Editor" / (game.stem().wstring() + L"_editor" + game.extension().wstring());
  }

  BuildRunner::BuildRunner() : process_(std::make_unique<ChildProcess>()), game_(std::make_unique<ChildProcess>()) {}

  BuildRunner::~BuildRunner() {
    Cancel();
    StopGame();
  }

  bool BuildRunner::Launch(const std::wstring &command) { return process_->Start(command, root_, settings_.path); }

  std::optional<std::wstring> BuildRunner::BuildStep() {
    if (action_ == BuildAction::Editor) {
      const fs::path editor = EditorExecutable(root_); // tras configurar, la caché ya sabe el proyecto
      if (editor.empty()) {
        return std::nullopt;
      }
      settings_.targets = {Utf8(editor.stem())};
    }
    return BuildCommand(root_, settings_);
  }

  bool BuildRunner::Start(const std::filesystem::path &root, BuildAction action, const BuildSettings &settings) {
    refusal_ = BuildRefusal::None;
    detail_.clear();
    std::error_code ec;
    // Jugar lanza el ejecutable desde su carpeta de compilación.
    if (action == BuildAction::Play) {
      if (!CanPlay()) {
        refusal_ = BuildRefusal::Busy; // con el juego abierto no se podría enlazar
        detail_ = Utf8(root_ / "Build");
        return false;
      }
      const fs::path executable = GameExecutable(root);
      if (executable.empty() || !fs::is_regular_file(executable, ec)) {
        refusal_ = BuildRefusal::NothingToPlay;
        detail_ = Utf8(root / "Build");
        return false;
      }
      StopGame();
      gameOutput_.clear();
      if (!Busy()) {
        root_ = root;
      }
      if (!game_->StartProgram(executable, executable.parent_path(), settings.path)) {
        refusal_ = BuildRefusal::CannotStart;
        return false;
      }
      return true;
    }
    if (Busy()) {
      refusal_ = BuildRefusal::Busy;
      detail_ = Utf8(root_ / "Build");
      return false;
    }
    const std::vector<std::string> missing = MissingTools(settings.path.value_or(std::wstring()));
    if (!missing.empty()) {
      refusal_ = BuildRefusal::MissingTools;
      for (const std::string &tool : missing) {
        detail_ += (detail_.empty() ? "" : ", ") + tool;
      }
      return false;
    }
    // Una compilación por carpeta, con bloqueo antes de lanzar.
    fs::create_directories(root / "Build", ec);
    auto lock = std::make_unique<FileLock>(BuildLockPath(root));
    if (!lock->Held()) {
      refusal_ = BuildRefusal::Locked;
      detail_ = Utf8(root / "Build");
      return false;
    }
    lock_ = std::move(lock);
    if (action == BuildAction::Build) {
      StopGame(); // Windows no deja reenlazar un juego abierto
    }
    root_ = root;
    action_ = action;
    settings_ = settings;
    output_.clear();
    diagnostics_.clear();
    progress_.reset();
    pending_.clear();
    exitCode_ = 0;
    // Sin caché o con otra configuración se configura antes.
    const std::optional<std::string> cache = AeProject::Files::Read(root / "Build" / "CMakeCache.txt");
    const std::optional<std::string> type = cache ? CacheValue(*cache, "CMAKE_BUILD_TYPE") : std::nullopt;
    const bool builds = action == BuildAction::Build || action == BuildAction::Editor;
    configureFirst_ = builds && (!cache || type.value_or(std::string()) != settings.configuration);
    if (action == BuildAction::Editor) {
      // El gestor activa AE_BUILD_EDITOR al configurar la raíz.
      settings_.configureArguments.push_back("-DAE_BUILD_EDITOR=ON");
      configureFirst_ = configureFirst_ || !CacheOn(cache ? CacheValue(*cache, "AE_BUILD_EDITOR") : std::nullopt) || EditorExecutable(root).empty();
    }
    std::optional<std::wstring> command = action == BuildAction::Configure || configureFirst_ ? ConfigureCommand(root, settings_)
                                          : builds                                            ? BuildStep()
                                                                                              : TestCommand(root, settings_);
    if (!command || !Launch(*command)) {
      refusal_ = BuildRefusal::CannotStart;
      Release();
      return false;
    }
    state_ = BuildState::Running;
    return true;
  }

  void BuildRunner::Consume(const std::string &text) {
    pending_ += text;
    std::size_t start = 0;
    for (std::size_t end = pending_.find('\n'); end != std::string::npos; end = pending_.find('\n', start)) {
      std::string line = PlainText(std::string_view(pending_).substr(start, end - start));
      if (const auto progress = ParseProgress(line)) {
        progress_ = progress;
      }
      if (const auto diagnostic = ParseDiagnostic(line, root_ / "Build"); diagnostic && diagnostics_.size() < MAX_DIAGNOSTICS) {
        diagnostics_.push_back(*diagnostic);
      }
      output_.push_back(std::move(line));
      start = end + 1;
    }
    pending_.erase(0, start);
    if (output_.size() > MAX_OUTPUT_LINES) {
      output_.erase(output_.begin(), output_.begin() + static_cast<std::ptrdiff_t>(output_.size() - MAX_OUTPUT_LINES));
    }
  }

  void BuildRunner::Update() {
    if (game_->Id() != 0) {
      gameOutput_ += game_->Drain();
      if (gameOutput_.size() > MAX_GAME_OUTPUT) {
        gameOutput_.erase(0, gameOutput_.size() - MAX_GAME_OUTPUT);
      }
    }
    if (state_ != BuildState::Running) {
      return;
    }
    Consume(process_->Drain());
    if (process_->Running()) {
      return;
    }
    const int code = process_->ExitCode().value_or(1);
    process_->Cancel(); // el lector acaba y deja lo último de la tubería
    Consume(process_->Drain());
    if (!pending_.empty()) {
      Consume("\n");
    }
    exitCode_ = code;
    // Tras configurar bien, compila sin soltar la carpeta.
    if (code == 0 && configureFirst_) {
      configureFirst_ = false;
      if (const std::optional<std::wstring> build = BuildStep(); build && Launch(*build)) {
        return;
      }
      exitCode_ = -1;
    }
    state_ = exitCode_ == 0 ? BuildState::Succeeded : BuildState::Failed;
    Release();
  }

  void BuildRunner::Cancel() {
    if (state_ != BuildState::Running) {
      return;
    }
    process_->Cancel();
    Consume(process_->Drain());
    configureFirst_ = false;
    state_ = BuildState::Cancelled;
    Release();
  }

  void BuildRunner::StopGame() { game_->Cancel(); }

  void BuildRunner::Reset() {
    Cancel();
    StopGame();
    (void)game_->Drain(); // lo que quede del juego ya no es de esta raíz
    state_ = BuildState::Idle;
    refusal_ = BuildRefusal::None;
    detail_.clear();
    exitCode_ = 0;
    root_.clear();
    output_.clear();
    diagnostics_.clear();
    progress_.reset();
    pending_.clear();
    gameOutput_.clear();
  }

  bool BuildRunner::GameRunning() const { return game_->Running(); }

  void BuildRunner::Release() { lock_.reset(); }

  unsigned long BuildRunner::ProcessId() const { return process_->Id(); }
  unsigned long BuildRunner::GameId() const { return game_->Id(); }
  unsigned long BuildRunner::ActiveProcesses() const { return process_->ActiveProcesses(); }
} // namespace AeEditor
