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

  // Preferencias del usuario, cada campo llega con su código.
  struct Preferences {
    float textScale = 1.f; // escala fuentes y cursor, SFML no ve la de pantalla
    std::filesystem::path projectsFolder; // donde nacen las raíces, vacía si no se eligió
    std::string codeEditor; // orden con {file} y {line}, vacía usa la asociada
    bool samplesPrompt = true; // ofrece las demos al arrancar hasta «No volver a preguntar»
    bool pauseWithoutGameFocus = false; // también pausa sin foco de juego
  };

  float ClampTextScale(float scale); // dentro de los límites y con dos decimales

  // Escribe los campos conocidos y conserva los demás.
  void WritePreferences(const Preferences &value, nlohmann::json &document);
  // Lee lo que entiende, lo inválido queda por defecto.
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

  // Valor vigente de Preferencias y si falta aplicarlo.
  class PreferencesModel {
  private:
    Preferences value_;
    bool changed_ = false; // cambio aún sin aplicar ni guardar

  public:
    const Preferences &Value() const { return value_; }
    void Reset(const Preferences &value); // valor del disco, no cuenta como cambio

    void SetTextScale(float scale); // acota el valor y marca cambio solo si difiere
    void SetProjectsFolder(const std::filesystem::path &folder); // solo marca el cambio si es otra carpeta
    void SetCodeEditor(const std::string &command); // solo marca el cambio si es otra orden
    void SetSamplesPrompt(bool ask); // solo marca el cambio si es otro valor
    void SetPauseWithoutGameFocus(bool pause); // solo marca el cambio si es otro valor
    void RestoreDefaults();
    bool TakeChanged(); // true una sola vez por cambio
  };
} // namespace AeEditor
