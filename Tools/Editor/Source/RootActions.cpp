#include "Editor/RootActions.h"

#include "Editor/BuildRunner.h"
#include "Editor/ProjectManager.h"
#include "Editor/ProjectStore.h"
#include "Platform.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Project.h"
#include "ProjectGenerator/Sha256.h"
#include "ProjectGenerator/Text.h"
#include "Utils/FileLock.h"

#include <algorithm>
#include <cwctype>
#include <map>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace AeEditor {
  namespace {
    namespace fs = std::filesystem;

    std::string Utf8(const fs::path &path) { return AeProject::Text::PathToUtf8(path); }
    fs::path FromUtf8(const std::string &path) { return AeProject::Text::PathFromUtf8(path); }

    // Clave para comparar carpetas: absoluta, normalizada y, en Windows, sin distinguir mayúsculas.
    std::wstring Key(const fs::path &path) {
      std::wstring key = NormalizeFolder(path).wstring();
#ifdef _WIN32
      std::ranges::replace(key, L'/', L'\\');
      std::ranges::transform(key, key.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(static_cast<wint_t>(c))); });
#endif
      while (key.size() > 3 && (key.back() == L'\\' || key.back() == L'/')) {
        key.pop_back();
      }
      return key;
    }

    // inner es outer o está dentro de ella.
    bool InsideOrSame(const fs::path &inner, const fs::path &outer) {
      const std::wstring a = Key(inner);
      std::wstring b = Key(outer);
      if (a == b) {
        return true;
      }
      if (b.back() != L'\\' && b.back() != L'/') {
        b += static_cast<wchar_t>(fs::path::preferred_separator);
      }
      return a.starts_with(b);
    }

    // El primer enlace o punto de montaje dentro de una carpeta, sin entrar en ninguno.
    std::optional<fs::path> FirstLink(const fs::path &folder) {
      std::vector<fs::path> pending{folder};
      while (!pending.empty()) {
        const fs::path current = pending.back();
        pending.pop_back();
        std::error_code ec;
        for (fs::directory_iterator it(current, ec), end; !ec && it != end; it.increment(ec)) {
          if (Platform::IsLink(it->path())) {
            return it->path();
          }
          std::error_code status;
          if (it->is_directory(status)) {
            pending.push_back(it->path());
          }
        }
      }
      return std::nullopt;
    }

    std::string HashOf(const fs::path &file) {
      const auto bytes = AeProject::Files::Read(file);
      return bytes ? AeProject::Sha256Hex(*bytes) : std::string();
    }

    // Todos los archivos de una carpeta, relativos a base, sin entrar en enlaces.
    void Files(const fs::path &base, const fs::path &folder, std::vector<std::string> &out) {
      std::error_code ec;
      if (Platform::IsLink(folder)) {
        return;
      }
      for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code status;
        if (Platform::IsLink(it->path())) {
          continue;
        }
        if (it->is_directory(status)) {
          Files(base, it->path(), out);
        } else if (it->is_regular_file(status)) {
          out.push_back(Utf8(it->path().lexically_relative(base)));
        }
      }
    }

    // Sin seguir enlaces y con rutas de más de 260 caracteres, que en .ae-staging dejan los datos de prueba de _deps.
    void RemoveTreeNoFollow(const fs::path &path) { (void)AeProject::Files::RemoveTree(path); }

    // Devuelve a Build lo que se apartó; lo que ya estuviera en su sitio no se pisa.
    void PutBack(const fs::path &keep, const fs::path &build) {
      std::vector<std::string> files;
      Files(keep, keep, files);
      for (const std::string &file : files) {
        std::error_code ec;
        const fs::path to = build / FromUtf8(file);
        if (!fs::exists(to, ec)) {
          fs::create_directories(to.parent_path(), ec);
          fs::rename(keep / FromUtf8(file), to, ec);
        }
      }
    }

    // Un corte durante una limpieza anterior: lo viejo se borra (era la orden) y lo del jugador vuelve a Build.
    void Recover(const fs::path &build, const fs::path &holding) {
      std::error_code ec;
      if (!fs::exists(holding, ec)) {
        return;
      }
      RemoveTreeNoFollow(holding / "old");
      PutBack(holding / "keep", build);
      RemoveTreeNoFollow(holding);
      fs::remove(holding.parent_path(), ec); // .ae-staging, si quedó vacía
    }

    // Un bloqueo por raíz y por proceso: el gestor que la abre al compilar y su editor de raíz tienen cada uno el suyo.
    fs::path LockFile(const fs::path &home, const fs::path &root) {
      return home / "locks" / (RootFileStem(root) + "." + std::to_string(Platform::CurrentProcessId()) + ".lock");
    }

    // El archivo es un bloqueo de esa raíz: <raíz>.<proceso>.lock o <raíz>.lock, el de un editor anterior a 4C.9.
    bool IsLockOf(const std::string &name, const std::string &stem) {
      if (!name.starts_with(stem) || !name.ends_with(".lock")) {
        return false;
      }
      const std::string_view middle = std::string_view(name).substr(stem.size(), name.size() - stem.size() - 5); // "" o ".<proceso>"
      return middle.empty() || (middle.size() > 1 && middle.front() == '.' && std::ranges::all_of(middle.substr(1), [](char c) { return c >= '0' && c <= '9'; }));
    }
  } // namespace

  std::string RootFileStem(const std::filesystem::path &root) { return AeProject::Sha256Hex(Utf8(fs::path(Key(root)))).substr(0, 32); }

  std::vector<std::string> PlayerFiles(const std::filesystem::path &root) {
    std::vector<std::string> files;
    const fs::path build = root / "Build";
    if (Platform::IsLink(build)) {
      return files;
    }
    // Dos carpetas de ejecución, cada una con su Content/: la del juego (Build) y la del editor de la raíz (Build/Editor, 4C.7).
    const std::pair<fs::path, std::string> runs[] = {{build, "Content/"}, {build / "Editor", "Editor/Content/"}};
    for (const auto &[run, prefix] : runs) {
      const fs::path content = run / "Content";
      if (Platform::IsLink(run) || Platform::IsLink(content)) {
        continue;
      }
      std::error_code ec;
      for (fs::directory_iterator it(content, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code status;
        const std::string name = Utf8(it->path().filename());
        if (!Platform::IsLink(it->path()) && it->is_regular_file(status) && name.starts_with("Save")) {
          files.push_back(prefix + name); // Save.json y lo que SaveManager deja junto a él
        }
      }
      for (const char *folder : {"Slots", "Screenshots"}) {
        Files(build, content / folder, files);
      }
    }
    std::ranges::sort(files);
    return files;
  }

  CleanResult CleanBuild(const std::filesystem::path &root) {
    CleanResult result;
    const fs::path build = root / "Build";
    // En la zona de trabajo del generador, en el mismo volumen: apartar es renombrar, sin copiar nada.
    const fs::path holding = AeProject::ProjectsFolder(root) / ".ae-staging" / "editor-clean";
    Recover(build, holding);
    std::error_code ec;
    if (!fs::exists(build, ec)) {
      result.outcome = CleanOutcome::NothingToClean;
      return result;
    }
    if (BuildInProgress(root)) {
      result.outcome = CleanOutcome::InUse; // una compilación la está usando: no se toca nada
      result.detail = "a build is running in Build";
      return result;
    }
    if (Platform::IsLink(build)) {
      result.detail = "Build is a link or a mount point; it was not followed";
      return result;
    }
    const std::vector<std::string> kept = PlayerFiles(root);
    std::map<std::string, std::string> hashes;
    for (const std::string &file : kept) {
      hashes[file] = HashOf(build / FromUtf8(file));
    }
    // 1. Lo del jugador se aparta. Si algo falla, vuelve y no se borra nada.
    for (const std::string &file : kept) {
      const fs::path to = holding / "keep" / FromUtf8(file);
      fs::create_directories(to.parent_path(), ec);
      fs::rename(build / FromUtf8(file), to, ec);
      if (ec) {
        result.outcome = CleanOutcome::InUse;
        result.detail = file + ": " + ec.message();
        Recover(build, holding);
        return result;
      }
    }
    // 2. Build entera se aparta de una vez: si un programa la tiene abierta, Windows lo rechaza y nada se ha borrado.
    fs::create_directories(holding, ec); // sin archivos del jugador, el paso 1 no la creó
    fs::rename(build, holding / "old", ec);
    if (ec) {
      result.outcome = CleanOutcome::InUse;
      result.detail = "Build: " + ec.message();
      PutBack(holding / "keep", build);
      RemoveTreeNoFollow(holding);
      fs::remove(holding.parent_path(), ec); // .ae-staging, si quedó vacía
      return result;
    }
    // 3. Se borra lo viejo y lo del jugador vuelve a su sitio.
    RemoveTreeNoFollow(holding / "old");
    const bool leftovers = fs::exists(holding / "old", ec);
    PutBack(holding / "keep", build);
    if (!leftovers) {
      RemoveTreeNoFollow(holding);
      fs::remove(holding.parent_path(), ec);
    }
    // 4. Cada archivo del jugador, con los mismos bytes.
    for (const std::string &file : kept) {
      if (HashOf(build / FromUtf8(file)) != hashes[file]) {
        result.outcome = CleanOutcome::Failed;
        result.detail = file + ": it did not come back with the same bytes";
        return result;
      }
    }
    result.kept = kept;
    result.outcome = leftovers ? CleanOutcome::Failed : CleanOutcome::Cleaned;
    if (leftovers) {
      result.detail = "part of the old build could not be deleted; it stays in Games/Projects/.ae-staging/editor-clean/old";
    }
    return result;
  }

  DeleteCheck CheckDelete(const std::filesystem::path &root, const DeleteContext &context) {
    DeleteCheck check;
    const auto add = [&check](Guard guard, fs::path detail = {}) { check.problems.push_back({guard, std::move(detail)}); };
    const fs::path folder = NormalizeFolder(root);
    std::error_code ec;
    // 1. En la lista del gestor y en el disco.
    if (std::ranges::none_of(context.registered, [&folder](const fs::path &listed) { return SameRoot(listed, folder); })) {
      add(Guard::NotListed);
    }
    if (!fs::is_directory(folder, ec)) {
      add(Guard::Missing);
      return check;
    }
    // 4. Un enlace no se mira por dentro: lo que hay detrás no es de la raíz.
    if (Platform::IsLink(folder)) {
      add(Guard::Link);
      return check;
    }
    // 2. La marca de raíz.
    if (!fs::is_regular_file(folder / "CMakeLists.txt", ec) || AeProject::DescriptorFiles(folder).empty()) {
      add(Guard::NotRoot);
    }
    // 3. Ni el motor, ni la carpeta del editor (tampoco dentro de ellos), ni la de proyectos, ni la del usuario, ni una unidad.
    const auto clash = [&](const fs::path &other, Guard guard, bool inside) {
      if (!other.empty() && (InsideOrSame(other, folder) || (inside && InsideOrSame(folder, other)))) {
        add(guard, other);
      }
    };
    clash(context.engine, Guard::Engine, true);
    clash(context.editorHome, Guard::EditorHome, true);
    clash(context.projectsFolder, Guard::ProjectsFolder, false);
    clash(context.userFolder, Guard::UserFolder, false);
    if (!folder.has_relative_path()) {
      add(Guard::DriveRoot);
    }
    for (const fs::path &other : context.registered) {
      if (!SameRoot(other, folder) && InsideOrSame(other, folder)) {
        add(Guard::OtherRoot, other);
      }
    }
    // 4. Ni un enlace dentro: la papelera se llevaría algo cuyo contenido el editor no ha mirado. Solo se recorre una raíz
    // que ya pasó las demás guardas: así nunca se recorre una unidad entera ni la carpeta del usuario.
    if (check.problems.empty()) {
      if (const std::optional<fs::path> link = FirstLink(folder)) {
        add(Guard::LinkInside, *link);
      }
    }
    // 5. Ningún editor la tiene abierta y nadie la está compilando.
    if (context.isOpen && context.isOpen(folder)) {
      add(Guard::Open);
    }
    if (BuildInProgress(folder)) {
      add(Guard::Building);
    }
    // 6. Hay papelera: sin ella no se elimina.
    if (!context.hasRecycleBin || !context.hasRecycleBin(folder)) {
      add(Guard::NoRecycleBin);
    }
    // 7. Git solo avisa.
    if (context.git) {
      check.git = context.git(folder);
    }
    return check;
  }

  std::string DeleteRoot(const std::filesystem::path &root, const std::string &name, const std::string &typed, const DeleteContext &context) {
    if (name.empty() || typed != name) {
      return "the typed name does not match the project name; nothing was deleted";
    }
    if (!CheckDelete(root, context).Allowed()) {
      return "a guard does not hold any more; nothing was deleted";
    }
    return Platform::SendToRecycleBin(NormalizeFolder(root));
  }

  std::optional<GitState> ReadGitState(const std::filesystem::path &root) {
    const fs::path folder = NormalizeFolder(root);
    std::error_code ec;
    if (!fs::exists(folder / ".git", ec)) {
      return std::nullopt; // solo la raíz de un repositorio; una carpeta dentro de otro no es asunto suyo
    }
    const std::optional<std::string> status = Platform::RunAndRead(L"git --no-optional-locks status --porcelain", folder, 5000);
    if (!status) {
      return std::nullopt;
    }
    GitState state;
    std::size_t start = 0;
    while (start < status->size()) {
      const std::size_t end = status->find('\n', start);
      const std::string line = status->substr(start, end == std::string::npos ? std::string::npos : end - start);
      state.changes += line.find_first_not_of(" \r") != std::string::npos ? 1 : 0;
      start = end == std::string::npos ? status->size() : end + 1;
    }
    const std::optional<std::string> remotes = Platform::RunAndRead(L"git --no-optional-locks remote", folder, 5000);
    state.remote = remotes && remotes->find_first_not_of(" \r\n") != std::string::npos;
    return state;
  }

  RootLock::RootLock(const std::filesystem::path &editorHome, const std::filesystem::path &root) {
    if (editorHome.empty()) {
      return;
    }
    std::error_code ec;
    fs::create_directories(editorHome / "locks", ec);
    auto lock = std::make_unique<FileLock>(LockFile(editorHome, root));
    if (lock->Held()) {
      lock_ = std::move(lock);
    }
  }

  RootLock::~RootLock() = default;
  RootLock::RootLock(RootLock &&) noexcept = default;
  RootLock &RootLock::operator=(RootLock &&) noexcept = default;
  bool RootLock::Held() const { return lock_ != nullptr; }

  bool OpenInSomeEditor(const std::filesystem::path &editorHome, const std::filesystem::path &root) {
    if (editorHome.empty()) {
      return false;
    }
    // Basta con que un editor la tenga: se prueba el bloqueo de cada proceso que la abrió.
    const std::string stem = RootFileStem(root);
    std::error_code ec;
    for (fs::directory_iterator it(editorHome / "locks", ec), end; !ec && it != end; it.increment(ec)) {
      if (!IsLockOf(Utf8(it->path().filename()), stem)) {
        continue;
      }
      const FileLock probe(it->path()); // si lo consigue, su editor ya no está; al salir de aquí lo suelta
      if (probe.Busy() || !probe.Held()) {
        return true;
      }
    }
    return false;
  }
} // namespace AeEditor
