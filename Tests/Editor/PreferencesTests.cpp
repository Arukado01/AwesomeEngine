#include "Editor/Document.h"
#include "Editor/EditorHome.h"
#include "Editor/Preferences.h"
#include "ProjectGenerator/Text.h"
#include "TempWorkspace.h"
#include "TestSupport.h"
#include "Utils/FileLock.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace {
  namespace fs = std::filesystem;
  using AeEditor::DocumentStatus;

  std::string ReadBytes(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  }

  void WriteBytes(const fs::path &file, const std::string &bytes) {
    fs::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  }

  // Archivos que quedan en una carpeta, por nombre: para comprobar que no sobran temporales ni bloqueos.
  std::vector<std::string> Names(const fs::path &folder) {
    std::vector<std::string> names;
    for (const fs::directory_entry &entry : fs::directory_iterator(folder)) {
      names.push_back(AeProject::Text::PathToUtf8(entry.path().filename()));
    }
    std::sort(names.begin(), names.end());
    return names;
  }

  // Entorno de mentira: la regla de la carpeta se prueba sin tocar las variables del proceso.
  AeEditor::EnvironmentReader Environment(std::map<std::string, std::string> values) {
    return [values = std::move(values)](const char *name) -> std::optional<fs::path> {
      const auto found = values.find(name);
      if (found == values.end()) {
        return std::nullopt;
      }
      return AeProject::Text::PathFromUtf8(found->second);
    };
  }

  // Pone una variable de entorno del proceso, con una ruta que puede llevar caracteres fuera de ASCII.
  void SetProcessVariable(const char *name, const fs::path &value) {
#ifdef _WIN32
    const std::string narrow(name);
    _wputenv_s(std::wstring(narrow.begin(), narrow.end()).c_str(), value.wstring().c_str());
#else
    setenv(name, value.string().c_str(), 1);
#endif
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }

  // AE_EDITOR_HOME sustituye a la carpeta de usuario, y una ruta relativa queda fijada como absoluta.
  {
    const fs::path chosen = AeEditor::ResolveEditorHome(Environment({{"AE_EDITOR_HOME", "editor/../mi-editor"}, {"APPDATA", "C:/Roaming"}, {"HOME", "/home/u"}}));
    EXPECT_TRUE(chosen.is_absolute());
    EXPECT_TRUE(chosen == (fs::current_path() / "mi-editor").lexically_normal());
  }

  // Sin AE_EDITOR_HOME (o vacía) manda la carpeta de usuario de cada sistema, siempre bajo AwesomeEngine/Editor.
  {
#ifdef _WIN32
    const fs::path home = AeEditor::ResolveEditorHome(Environment({{"AE_EDITOR_HOME", ""}, {"APPDATA", "C:/Users/Autor/AppData/Roaming"}}));
    EXPECT_TRUE(home == fs::path("C:/Users/Autor/AppData/Roaming/AwesomeEngine/Editor").lexically_normal());
#else
    const fs::path xdg = AeEditor::ResolveEditorHome(Environment({{"XDG_CONFIG_HOME", "/home/autor/.cfg"}, {"HOME", "/home/autor"}}));
    EXPECT_TRUE(xdg == fs::path("/home/autor/.cfg/AwesomeEngine/Editor"));
    const fs::path home = AeEditor::ResolveEditorHome(Environment({{"HOME", "/home/autor"}}));
    EXPECT_TRUE(home == fs::path("/home/autor/.config/AwesomeEngine/Editor"));
#endif
    EXPECT_TRUE(home.filename() == "Editor" && home.parent_path().filename() == "AwesomeEngine");
  }

  // Si el entorno no dice dónde, no hay carpeta: el editor arranca sin guardar nada, no escribe en un sitio inventado.
  {
    EXPECT_TRUE(AeEditor::ResolveEditorHome(Environment({})).empty());
  }

  // La variable real del proceso se lee sin pasar por la página de códigos: una carpeta con eñe llega intacta.
  {
    const TestSupport::TempWorkspace workspace("ae_editor_home");
    const fs::path expected = workspace.Root() / AeProject::Text::PathFromUtf8("editor-ñandú");
    SetProcessVariable("AE_EDITOR_HOME", expected);
    EXPECT_TRUE(AeEditor::ResolveEditorHome() == expected);
    SetProcessVariable("AE_EDITOR_HOME", fs::path());
  }

  // Primer arranque: no hay archivo, las preferencias quedan en sus valores por defecto y no se crea nada al leer.
  {
    const TestSupport::TempWorkspace workspace("ae_editor_preferences");
    const fs::path home = workspace.Root() / "home";
    AeEditor::PreferencesStore store(home);
    AeEditor::Preferences value;
    std::vector<std::string> problems;
    const AeEditor::DocumentResult result = store.Load(value, problems);
    EXPECT_TRUE(result.status == DocumentStatus::Missing);
    EXPECT_NEAR(value.textScale, 1.f, 0.0001);
    EXPECT_TRUE(problems.empty());
    EXPECT_FALSE(fs::exists(home));
  }

  // Guardar crea la carpeta, escribe el esquema y no deja temporales ni bloqueos; otra instancia lee lo mismo.
  {
    const TestSupport::TempWorkspace workspace("ae_editor_preferences");
    const fs::path home = workspace.Root() / "home";
    AeEditor::PreferencesStore store(home);
    AeEditor::Preferences value;
    value.textScale = 1.25f;
    EXPECT_TRUE(static_cast<bool>(store.Save(value)));
    EXPECT_TRUE(Names(home) == std::vector<std::string>{"preferences.json"});
    const nlohmann::json written = nlohmann::json::parse(ReadBytes(home / "preferences.json"));
    EXPECT_TRUE(written.at("schemaVersion") == AeEditor::PREFERENCES_SCHEMA_VERSION);
    EXPECT_NEAR(written.at("textScale").get<float>(), 1.25f, 0.0001);

    AeEditor::PreferencesStore reopened(home);
    AeEditor::Preferences read;
    std::vector<std::string> problems;
    EXPECT_TRUE(static_cast<bool>(reopened.Load(read, problems)));
    EXPECT_NEAR(read.textScale, 1.25f, 0.0001);
  }

  // Las claves que esta versión no conoce sobreviven a un guardado: son de otra versión del editor.
  {
    const TestSupport::TempWorkspace workspace("ae_editor_preferences");
    const fs::path file = workspace.Root() / "home" / "preferences.json";
    WriteBytes(file, R"({"schemaVersion": 1, "textScale": 1.5, "projectsFolder": "D:/Juegos", "samples": {"asked": true}})");
    AeEditor::PreferencesStore store(file.parent_path());
    AeEditor::Preferences value;
    std::vector<std::string> problems;
    EXPECT_TRUE(static_cast<bool>(store.Load(value, problems)));
    EXPECT_NEAR(value.textScale, 1.5f, 0.0001);
    value.textScale = 0.9f;
    EXPECT_TRUE(static_cast<bool>(store.Save(value)));
    const nlohmann::json written = nlohmann::json::parse(ReadBytes(file));
    EXPECT_NEAR(written.at("textScale").get<float>(), 0.9f, 0.0001);
    EXPECT_TRUE(written.at("projectsFolder") == "D:/Juegos");
    EXPECT_TRUE(written.at("samples").at("asked") == true);
  }

  // La orden del editor de código (4C.2B) se guarda tal cual; vacía es la aplicación asociada y no se escribe.
  {
    const TestSupport::TempWorkspace workspace("ae_editor_preferences");
    const fs::path home = workspace.Root() / "home";
    AeEditor::PreferencesModel model;
    model.Reset({});
    model.SetCodeEditor("code -g \"{file}:{line}\"");
    EXPECT_TRUE(model.TakeChanged() && !model.TakeChanged());
    model.SetCodeEditor("code -g \"{file}:{line}\"");
    EXPECT_FALSE(model.TakeChanged()); // la misma orden no es un cambio
    AeEditor::PreferencesStore store(home);
    EXPECT_TRUE(static_cast<bool>(store.Save(model.Value())));
    EXPECT_TRUE(nlohmann::json::parse(ReadBytes(home / "preferences.json")).at("codeEditor") == "code -g \"{file}:{line}\"");
    AeEditor::PreferencesStore reopened(home);
    AeEditor::Preferences read;
    std::vector<std::string> problems;
    EXPECT_TRUE(static_cast<bool>(reopened.Load(read, problems)) && problems.empty() && read.codeEditor == "code -g \"{file}:{line}\"");
    read.codeEditor.clear();
    EXPECT_TRUE(static_cast<bool>(reopened.Save(read)));
    EXPECT_FALSE(nlohmann::json::parse(ReadBytes(home / "preferences.json")).contains("codeEditor"));
    WriteBytes(home / "preferences.json", R"({"schemaVersion": 1, "codeEditor": 7})");
    AeEditor::PreferencesStore wrong(home);
    problems.clear();
    EXPECT_TRUE(static_cast<bool>(wrong.Load(read, problems)) && read.codeEditor.empty());
    EXPECT_TRUE(problems.size() == 1 && problems.front().find("codeEditor") != std::string::npos);
  }

  // Pausar la vista de juego sin foco de juego (4C.7): por defecto no se escribe; marcada se guarda y vuelve; otro tipo se avisa.
  {
    const TestSupport::TempWorkspace workspace("ae_editor_preferences");
    const fs::path home = workspace.Root() / "home";
    AeEditor::PreferencesModel model;
    model.Reset({});
    EXPECT_FALSE(model.Value().pauseWithoutGameFocus);
    model.SetPauseWithoutGameFocus(false);
    EXPECT_FALSE(model.TakeChanged()); // el mismo valor no es un cambio
    AeEditor::PreferencesStore store(home);
    EXPECT_TRUE(static_cast<bool>(store.Save(model.Value())));
    EXPECT_FALSE(nlohmann::json::parse(ReadBytes(home / "preferences.json")).contains("pauseWithoutGameFocus"));
    model.SetPauseWithoutGameFocus(true);
    EXPECT_TRUE(model.TakeChanged() && !model.TakeChanged());
    EXPECT_TRUE(static_cast<bool>(store.Save(model.Value())));
    EXPECT_TRUE(nlohmann::json::parse(ReadBytes(home / "preferences.json")).at("pauseWithoutGameFocus") == true);
    AeEditor::Preferences read;
    std::vector<std::string> problems;
    EXPECT_TRUE(static_cast<bool>(AeEditor::PreferencesStore(home).Load(read, problems)) && problems.empty() && read.pauseWithoutGameFocus);
    WriteBytes(home / "preferences.json", R"({"schemaVersion": 1, "pauseWithoutGameFocus": "sí"})");
    EXPECT_TRUE(static_cast<bool>(AeEditor::PreferencesStore(home).Load(read, problems)) && !read.pauseWithoutGameFocus);
    EXPECT_TRUE(problems.size() == 1 && problems.front().find("pauseWithoutGameFocus") != std::string::npos);
  }

  // Un campo con otro tipo o fuera de rango no invalida el archivo: se usa el valor por defecto y se dice cuál falló.
  {
    const TestSupport::TempWorkspace workspace("ae_editor_preferences");
    const fs::path file = workspace.Root() / "home" / "preferences.json";
    for (const char *bad : {R"({"schemaVersion": 1, "textScale": "grande"})", R"({"schemaVersion": 1, "textScale": 40})", R"({"schemaVersion": 1, "textScale": 0.1})"}) {
      WriteBytes(file, bad);
      AeEditor::PreferencesStore store(file.parent_path());
      AeEditor::Preferences value;
      std::vector<std::string> problems;
      EXPECT_TRUE(static_cast<bool>(store.Load(value, problems)));
      EXPECT_NEAR(value.textScale, 1.f, 0.0001);
      EXPECT_TRUE(problems.size() == 1 && problems.front().find("textScale") != std::string::npos);
    }
  }

  // Archivo dañado: se diagnostica con su nombre, leerlo no lo toca y guardar lo aparta entero en vez de pisarlo.
  {
    const TestSupport::TempWorkspace workspace("ae_editor_preferences");
    const fs::path home = workspace.Root() / "home";
    const std::string garbage = "{\"schemaVersion\": 1, \"textScale\": 1.2";
    WriteBytes(home / "preferences.json", garbage);
    AeEditor::PreferencesStore store(home);
    AeEditor::Preferences value;
    std::vector<std::string> problems;
    const AeEditor::DocumentResult loaded = store.Load(value, problems);
    EXPECT_TRUE(loaded.status == DocumentStatus::Damaged);
    EXPECT_TRUE(loaded.message.find("preferences.json") != std::string::npos);
    EXPECT_NEAR(value.textScale, 1.f, 0.0001);
    EXPECT_TRUE(ReadBytes(home / "preferences.json") == garbage);

    value.textScale = 1.1f;
    const AeEditor::DocumentResult saved = store.Save(value);
    EXPECT_TRUE(saved.status == DocumentStatus::Ok);
    EXPECT_TRUE(saved.message.find("preferences.damaged-1.json") != std::string::npos);
    EXPECT_TRUE(ReadBytes(home / "preferences.damaged-1.json") == garbage);
    EXPECT_NEAR(nlohmann::json::parse(ReadBytes(home / "preferences.json")).at("textScale").get<float>(), 1.1f, 0.0001);
    EXPECT_TRUE(Names(home) == (std::vector<std::string>{"preferences.damaged-1.json", "preferences.json"}));

    // Un segundo archivo dañado no pisa al primero que se apartó.
    const std::string other = "no es JSON";
    WriteBytes(home / "preferences.json", other);
    AeEditor::PreferencesStore again(home);
    EXPECT_TRUE(again.Load(value, problems).status == DocumentStatus::Damaged);
    EXPECT_TRUE(static_cast<bool>(again.Save(value)));
    EXPECT_TRUE(ReadBytes(home / "preferences.damaged-1.json") == garbage);
    EXPECT_TRUE(ReadBytes(home / "preferences.damaged-2.json") == other);
  }

  // Guardar sin haber leído antes tampoco pisa un archivo dañado: el almacén mira primero qué hay.
  {
    const TestSupport::TempWorkspace workspace("ae_editor_preferences");
    const fs::path home = workspace.Root() / "home";
    WriteBytes(home / "preferences.json", "[1, 2, 3]");
    AeEditor::PreferencesStore store(home);
    EXPECT_TRUE(static_cast<bool>(store.Save(AeEditor::Preferences())));
    EXPECT_TRUE(ReadBytes(home / "preferences.damaged-1.json") == "[1, 2, 3]");
  }

  // Un archivo de un editor más nuevo no se lee ni se sustituye: queda byte a byte como estaba.
  {
    const TestSupport::TempWorkspace workspace("ae_editor_preferences");
    const fs::path home = workspace.Root() / "home";
    const std::string future = R"({"schemaVersion": 99, "textScale": 1.75, "algoNuevo": [1, 2]})";
    WriteBytes(home / "preferences.json", future);
    AeEditor::PreferencesStore store(home);
    AeEditor::Preferences value;
    std::vector<std::string> problems;
    EXPECT_TRUE(store.Load(value, problems).status == DocumentStatus::FutureVersion);
    EXPECT_NEAR(value.textScale, 1.f, 0.0001);
    value.textScale = 1.3f;
    EXPECT_TRUE(store.Save(value).status == DocumentStatus::FutureVersion);
    EXPECT_TRUE(ReadBytes(home / "preferences.json") == future);
    EXPECT_TRUE(Names(home) == std::vector<std::string>{"preferences.json"});
  }

  // Un archivo vacío no guarda nada que proteger: cuenta como ausente y se puede escribir encima.
  {
    const TestSupport::TempWorkspace workspace("ae_editor_preferences");
    const fs::path home = workspace.Root() / "home";
    WriteBytes(home / "preferences.json", "");
    AeEditor::PreferencesStore store(home);
    AeEditor::Preferences value;
    std::vector<std::string> problems;
    EXPECT_TRUE(store.Load(value, problems).status == DocumentStatus::Missing);
    EXPECT_TRUE(static_cast<bool>(store.Save(value)));
    EXPECT_TRUE(Names(home) == std::vector<std::string>{"preferences.json"});
  }

  // Un solo escritor: si otro proceso tiene el bloqueo, guardar falla con su causa y el archivo anterior sigue entero.
  {
    const TestSupport::TempWorkspace workspace("ae_editor_preferences");
    const fs::path home = workspace.Root() / "home";
    AeEditor::PreferencesStore store(home);
    AeEditor::Preferences value;
    value.textScale = 1.5f;
    EXPECT_TRUE(static_cast<bool>(store.Save(value)));
    const std::string before = ReadBytes(home / "preferences.json");
    {
      const FileLock other(home / "preferences.json.lock");
      EXPECT_TRUE(other.Held());
      value.textScale = 0.8f;
      const AeEditor::DocumentResult blocked = store.Save(value);
      EXPECT_TRUE(blocked.status == DocumentStatus::IoError);
      EXPECT_TRUE(blocked.message.find("lock") != std::string::npos);
      EXPECT_TRUE(ReadBytes(home / "preferences.json") == before);
    }
    EXPECT_TRUE(static_cast<bool>(store.Save(value))); // suelto el bloqueo, el mismo guardado entra
    EXPECT_NEAR(nlohmann::json::parse(ReadBytes(home / "preferences.json")).at("textScale").get<float>(), 0.8f, 0.0001);
  }

  // Modelo del panel: ajusta a los límites, avisa del cambio una sola vez y no avisa si el valor es el mismo.
  {
    AeEditor::PreferencesModel model;
    EXPECT_FALSE(model.TakeChanged());
    model.SetTextScale(1.f);
    EXPECT_FALSE(model.TakeChanged());
    model.SetTextScale(5.f);
    EXPECT_NEAR(model.Value().textScale, AeEditor::MAX_TEXT_SCALE, 0.0001);
    EXPECT_TRUE(model.TakeChanged());
    EXPECT_FALSE(model.TakeChanged());
    model.SetTextScale(0.01f);
    EXPECT_NEAR(model.Value().textScale, AeEditor::MIN_TEXT_SCALE, 0.0001);
    EXPECT_TRUE(model.TakeChanged());
    model.SetTextScale(1.234f);
    EXPECT_NEAR(model.Value().textScale, 1.23f, 0.0001); // dos decimales: lo que muestra el deslizador
    model.RestoreDefaults();
    EXPECT_NEAR(model.Value().textScale, 1.f, 0.0001);
    EXPECT_TRUE(model.TakeChanged());

    AeEditor::Preferences fromDisk;
    fromDisk.textScale = 1.5f;
    model.Reset(fromDisk); // lo leído del disco no es un cambio del usuario
    EXPECT_NEAR(model.Value().textScale, 1.5f, 0.0001);
    EXPECT_FALSE(model.TakeChanged());
  }

  return TestSupport::Result();
}
