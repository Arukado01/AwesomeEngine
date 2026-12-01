#pragma once

#include "Managers/SaveManager.h"
#include "Utils/InputBindings.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Cálculos de los paneles de sistemas, sin dibujar.
namespace AeEditor {
  // Percentiles p50 y p95 de la sesión con histograma fijo.
  class FrameStats {
  public:
    static constexpr float BIN_MS = 0.01f; // ancho de cada casilla, en milisegundos
    static constexpr float MAX_MS = 250.f; // lo que pase de aquí cuenta en la última casilla

    void Add(float milliseconds); // añade una muestra, las negativas o no finitas no
    void Reset();
    std::uint64_t Count() const { return count_; }
    float Last() const { return last_; }
    float Max() const { return max_; }
    float Mean() const;
    // Percentil de esa fracción, 0,5 es p50 y 0 sin muestras.
    float Percentile(float fraction) const;

  private:
    std::vector<std::uint32_t> bins_; // vacío hasta la primera muestra, sin memoria si nadie mide
    std::uint64_t count_ = 0;
    double sum_ = 0.0;
    float last_ = 0.f;
    float max_ = 0.f;
  };

  // Control enlazado en palabras para el panel Entrada.
  std::string DescribeBinding(const Input::Binding &binding);

  // Carga fallida que ResourceManager dejó en el registro.
  struct ResourceFailure {
    std::string kind; // texture, sound, font o music, como lo escribe el motor
    std::string name; // relativo a la carpeta de su tipo dentro de Content/

    bool operator==(const ResourceFailure &) const = default;
  };
  std::optional<ResourceFailure> ParseResourceFailure(std::string_view message); // vacío si el mensaje es de otra cosa

  // Lee como JSON el valor escrito a mano en Guardado.
  std::optional<nlohmann::json> ParseSaveValue(std::string_view text, std::string &error); // vacío y la causa si no es JSON

  // Cambio de Save.json que se aplica al confirmarlo.
  struct SaveChange {
    std::string key;
    std::optional<nlohmann::json> value; // vacío borra la clave
  };
  // Aplica por la API pública y escribe enseguida con Flush.
  SaveResult ApplySaveChange(SaveManager &save, const SaveChange &change);
  // Save.json es editable si se leyó o no existía.
  bool SaveEditable(const SaveManager &save);
} // namespace AeEditor
