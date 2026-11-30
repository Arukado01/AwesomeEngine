#pragma once

#include "Editor/Document.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <string>
#include <vector>

namespace AeEditor {
  inline constexpr int PREFERENCES_SCHEMA_VERSION = 1;
  inline constexpr float MIN_TEXT_SCALE = 0.75f; // por debajo el texto deja de leerse
  inline constexpr float MAX_TEXT_SCALE = 2.f;

  // Preferencias del usuario (Docs 12 §12). Los campos de entregas posteriores se añaden con su consumidor.
  struct Preferences {
    float textScale = 1.f; // multiplica el tamaño de las dos fuentes y del cursor: SFML no detecta la escala de pantalla
    std::filesystem::path projectsFolder; // donde se crean las raíces nuevas (4C.2); vacía: todavía no se eligió
    std::string codeEditor; // orden para abrir un archivo, con {file} y {line} (4C.2B); vacía: la aplicación asociada
    bool samplesPrompt = true; // el gestor ofrece las demos al arrancar (4C.5); false tras «No volver a preguntar»
    bool pauseWithoutGameFocus = false; // la vista de juego (4C.7) también se pausa sin foco de juego, no solo sin el del sistema
  };

  float ClampTextScale(float scale); // dentro de los límites y con dos decimales

  // Escribe los campos conocidos sobre document y conserva los demás: son de otra versión del editor.
  void WritePreferences(const Preferences &value, nlohmann::json &document);
  // Lee lo que entiende; un campo con otro tipo o fuera de rango se queda en su valor por defecto y se anota en problems.
  Preferences ReadPreferences(const nlohmann::json &document, std::vector<std::string> &problems);

  // preferences.json en la carpeta del editor.
  class PreferencesStore {
  private:
    Document document_;
    nlohmann::json loaded_ = nlohmann::json::object(); // lo leído, con las claves que esta versión no conoce

  public:
    explicit PreferencesStore(const std::filesystem::path &home);

    DocumentResult Load(Preferences &value, std::vector<std::string> &problems); // value conserva sus valores si no hay archivo
    DocumentResult Save(const Preferences &value);

    const std::filesystem::path &File() const { return document_.File(); }
  };

  // Modelo del panel Preferencias: el valor vigente y si falta aplicarlo. Sin interfaz, para probarlo sin ventana.
  class PreferencesModel {
  private:
    Preferences value_;
    bool changed_ = false; // el usuario cambió algo que el marco todavía no aplicó ni guardó

  public:
    const Preferences &Value() const { return value_; }
    void Reset(const Preferences &value); // valor leído del disco: no cuenta como cambio

    void SetTextScale(float scale); // lo ajusta a los límites; solo marca el cambio si el valor es otro
    void SetProjectsFolder(const std::filesystem::path &folder); // solo marca el cambio si es otra carpeta
    void SetCodeEditor(const std::string &command); // solo marca el cambio si es otra orden
    void SetSamplesPrompt(bool ask); // solo marca el cambio si es otro valor
    void SetPauseWithoutGameFocus(bool pause); // solo marca el cambio si es otro valor
    void RestoreDefaults();
    bool TakeChanged(); // true una sola vez por cambio
  };
} // namespace AeEditor
