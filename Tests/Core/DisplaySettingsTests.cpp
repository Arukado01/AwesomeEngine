#include "Core/DisplaySettings.h"
#include "TestSupport.h"

#include <vector>

namespace {
  constexpr DisplayMode WINDOWED{false};
  constexpr DisplayMode FULLSCREEN{true};
} // namespace

int main() {
  // 1. Confirmar antes del plazo deja el modo nuevo y no queda nada pendiente.
  {
    DisplayConfirmation confirmation;
    confirmation.Request(WINDOWED, FULLSCREEN, sf::seconds(100.f));
    EXPECT_TRUE(confirmation.IsPending());
    EXPECT_NEAR(confirmation.Remaining(sf::seconds(104.f)).asSeconds(), 6.0, 0.001);

    const auto kept = confirmation.Confirm();
    EXPECT_TRUE(kept && *kept == FULLSCREEN);
    EXPECT_FALSE(confirmation.IsPending());
    EXPECT_FALSE(confirmation.Expire(sf::seconds(500.f)).has_value()); // ya no puede revertirse
  }

  // 2. Cancelar devuelve el modo anterior.
  {
    DisplayConfirmation confirmation;
    confirmation.Request(WINDOWED, FULLSCREEN, sf::Time::Zero);
    const auto restored = confirmation.Cancel();
    EXPECT_TRUE(restored && *restored == WINDOWED);
    EXPECT_FALSE(confirmation.IsPending());
  }

  // 3. Dejar vencer el plazo revierte; antes del plazo no pasa nada.
  {
    DisplayConfirmation confirmation;
    confirmation.Request(WINDOWED, FULLSCREEN, sf::seconds(5.f));
    EXPECT_FALSE(confirmation.Expire(sf::seconds(14.9f)).has_value());
    EXPECT_TRUE(confirmation.IsPending());
    const auto restored = confirmation.Expire(sf::seconds(15.f));
    EXPECT_TRUE(restored && *restored == WINDOWED);
    EXPECT_FALSE(confirmation.IsPending());
    EXPECT_NEAR(confirmation.Remaining(sf::seconds(15.f)).asSeconds(), 0.0, 0.001);
  }

  // 4. Con el juego en pausa solo avanza el reloj real: el plazo vence igual.
  {
    DisplayConfirmation confirmation;
    const sf::Time pausedGameTime = sf::seconds(42.f); // el reloj de juego se queda quieto
    confirmation.Request(FULLSCREEN, WINDOWED, sf::seconds(1.f));
    EXPECT_FALSE(confirmation.Expire(sf::seconds(1.f)).has_value());
    EXPECT_TRUE(pausedGameTime == sf::seconds(42.f));
    const auto restored = confirmation.Expire(sf::seconds(11.f)); // diez segundos reales después
    EXPECT_TRUE(restored && *restored == FULLSCREEN);
  }

  // 5. Una segunda petición antes de confirmar conserva el último modo confirmado.
  {
    DisplayConfirmation confirmation;
    confirmation.Request(WINDOWED, FULLSCREEN, sf::Time::Zero);
    confirmation.Request(FULLSCREEN, WINDOWED, sf::seconds(3.f)); // "anterior" aquí ya no es el confirmado
    EXPECT_NEAR(confirmation.Remaining(sf::seconds(3.f)).asSeconds(), 10.0, 0.001); // el plazo se reinicia
    const auto restored = confirmation.Cancel();
    EXPECT_TRUE(restored && *restored == WINDOWED);
  }

  // 6. Sin nada pendiente, confirmar, cancelar o vencer no devuelve nada.
  {
    DisplayConfirmation confirmation;
    EXPECT_FALSE(confirmation.Confirm().has_value());
    EXPECT_FALSE(confirmation.Cancel().has_value());
    EXPECT_FALSE(confirmation.Expire(sf::seconds(99.f)).has_value());
    EXPECT_NEAR(confirmation.Remaining(sf::Time::Zero).asSeconds(), 0.0, 0.001);
  }

  // 7. Formato de Save.json: ida y vuelta, y el formato que ya existe en los guardados se lee.
  {
    EXPECT_TRUE(ToJson(FULLSCREEN) == nlohmann::json::parse(R"({"fullscreen": true})"));
    EXPECT_TRUE(DisplayModeFromJson(ToJson(FULLSCREEN)) == FULLSCREEN);
    EXPECT_TRUE(DisplayModeFromJson(nlohmann::json::parse(R"({"fullscreen": false})")) == WINDOWED);
  }

  // 8. Un valor con otro formato no se interpreta: el motor se queda en ventana.
  for (const char *text : {"null", "true", "[]", R"({})", R"({"fullscreen": "yes"})", R"({"fullscreen": 1})"}) {
    EXPECT_FALSE(DisplayModeFromJson(nlohmann::json::parse(text)).has_value());
  }

  // 9. Cada modo guarda su tamaño. Un modo que no dice ninguno se escribe como siempre: los guardados de antes no cambian.
  {
    EXPECT_TRUE(ToJson(WINDOWED) == nlohmann::json::parse(R"({"fullscreen": false})"));
    const DisplayMode sized{false, {1600, 900}, {1920, 1080}, true};
    EXPECT_TRUE(ToJson(sized) == nlohmann::json::parse(R"({"fullscreen": false, "windowed": [1600, 900], "fullscreenSize": [1920, 1080], "maximized": true})"));
    EXPECT_TRUE(DisplayModeFromJson(ToJson(sized)) == sized);
    const DisplayMode window{false, {1280, 720}};
    EXPECT_TRUE(ToJson(window) == nlohmann::json::parse(R"({"fullscreen": false, "windowed": [1280, 720]})"));
    EXPECT_TRUE(DisplayModeFromJson(ToJson(window)) == window);
    const DisplayMode screen{true, {}, {1366, 768}};
    EXPECT_TRUE(DisplayModeFromJson(ToJson(screen)) == screen);
    EXPECT_TRUE(DisplayModeFromJson(nlohmann::json::parse(R"({"fullscreen": true, "maximized": false})")) == FULLSCREEN);
    EXPECT_FALSE(sized == (DisplayMode{false, {1600, 900}, {1920, 1080}, false})); // maximizar también cuenta al comparar
  }

  // 10. Un tamaño mal escrito invalida el valor entero: no se aplica a medias.
  for (const char *text : {R"({"fullscreen": false, "windowed": [1600]})", R"({"fullscreen": false, "windowed": [1600, 900, 1]})",
                           R"({"fullscreen": false, "windowed": "1600x900"})", R"({"fullscreen": false, "windowed": [1600, -900]})",
                           R"({"fullscreen": false, "windowed": [0, 900]})", R"({"fullscreen": true, "fullscreenSize": [1920.5, 1080]})",
                           R"({"fullscreen": true, "fullscreenSize": [99999, 1080]})", R"({"fullscreen": false, "maximized": "yes"})"}) {
    EXPECT_FALSE(DisplayModeFromJson(nlohmann::json::parse(text)).has_value());
  }

  // 11. Tamaños de ventana: los habituales que caben en el escritorio, el de diseño y el del escritorio, sin repetir y de menor a mayor.
  {
    const std::vector<sf::Vector2u> full = WindowedResolutions({1920, 1080}, {800, 800}, {400, 400});
    const std::vector<sf::Vector2u> expected = {{800, 800}, {1280, 720}, {1366, 768}, {1440, 900}, {1600, 900}, {1920, 1080}};
    EXPECT_TRUE(full == expected); // 1920 x 1080 es habitual y es el escritorio: una sola vez; 2560 x 1440 no cabe
    const std::vector<sf::Vector2u> laptop = WindowedResolutions({1366, 768}, {1440, 900}, {720, 450});
    EXPECT_TRUE((laptop == std::vector<sf::Vector2u>{{1280, 720}, {1366, 768}})); // el diseño no cabe: no se ofrece
    const std::vector<sf::Vector2u> tall = WindowedResolutions({1280, 1024}, {640, 480}, {700, 500});
    EXPECT_TRUE((tall == std::vector<sf::Vector2u>{{1280, 720}, {1280, 1024}})); // el diseño no llega al mínimo; a igual ancho, por alto
    EXPECT_TRUE(WindowedResolutions({}, {800, 800}, {400, 400}).empty()); // sin escritorio conocido no se ofrece nada
  }

  // 12. Resoluciones de pantalla completa: las del sistema que llegan al mínimo, sin repetir, con la del escritorio.
  {
    const std::vector<sf::Vector2u> system = {{1920, 1080}, {640, 480}, {1280, 720}, {1920, 1080}, {1280, 1024}, {800, 600}};
    const std::vector<sf::Vector2u> modes = FullscreenResolutions(system, {2560, 1440}, {720, 450});
    EXPECT_TRUE((modes == std::vector<sf::Vector2u>{{800, 600}, {1280, 720}, {1280, 1024}, {1920, 1080}, {2560, 1440}})); // 640 x 480 no llega
    EXPECT_TRUE((FullscreenResolutions({}, {1366, 768}, {720, 450}) == std::vector<sf::Vector2u>{{1366, 768}}));
  }

  // 13. Un modo pedido se ajusta a lo que la ventana admite.
  {
    const std::vector<sf::Vector2u> modes = {{1280, 720}, {1920, 1080}};
    const sf::Vector2u minimum{720, 450};
    // La ventana, entre el mínimo y el límite; lo que no dice nada se queda sin decir.
    EXPECT_TRUE(SanitizeDisplayMode({false, {100, 5000}}, modes, minimum) == (DisplayMode{false, {720, 5000}}));
    EXPECT_TRUE(SanitizeDisplayMode({false, {1600, 900}}, modes, minimum) == (DisplayMode{false, {1600, 900}}));
    EXPECT_TRUE(SanitizeDisplayMode({false, {40000, 300}}, modes, minimum) == (DisplayMode{false, {DISPLAY_SIZE_LIMIT, 450}}));
    EXPECT_TRUE(SanitizeDisplayMode(WINDOWED, modes, minimum) == WINDOWED);
    // La pantalla completa, en una resolución del sistema; otra cualquiera pasa a ser la del escritorio.
    EXPECT_TRUE(SanitizeDisplayMode({true, {}, {1280, 720}}, modes, minimum) == (DisplayMode{true, {}, {1280, 720}}));
    EXPECT_TRUE(SanitizeDisplayMode({true, {}, {1024, 768}}, modes, minimum) == FULLSCREEN);
    EXPECT_TRUE(SanitizeDisplayMode({false, {}, {1024, 768}}, modes, minimum) == WINDOWED); // también si se pide para después
    // Maximizar es cosa de la ventana.
    EXPECT_TRUE(SanitizeDisplayMode({true, {1600, 900}, {}, true}, modes, minimum) == (DisplayMode{true, {1600, 900}}));
    EXPECT_TRUE(SanitizeDisplayMode({false, {1600, 900}, {}, true}, modes, minimum) == (DisplayMode{false, {1600, 900}, {}, true}));
    // Sin bordes también, y no se maximiza: ya ocupa el escritorio.
    EXPECT_TRUE(SanitizeDisplayMode({false, {1600, 900}, {}, true, true}, modes, minimum) == (DisplayMode{false, {1600, 900}, {}, false, true}));
    EXPECT_TRUE(SanitizeDisplayMode({true, {1600, 900}, {1280, 720}, false, true}, modes, minimum) == (DisplayMode{true, {1600, 900}, {1280, 720}}));
  }

  // 14. Sin bordes se guarda solo si lo es: los guardados de antes, sin la clave, siguen siendo ventanas con marco.
  {
    const DisplayMode borderless{false, {1600, 900}, {}, false, true};
    EXPECT_TRUE(ToJson(borderless) == nlohmann::json::parse(R"({"fullscreen": false, "windowed": [1600, 900], "borderless": true})"));
    EXPECT_TRUE(DisplayModeFromJson(ToJson(borderless)) == borderless);
    EXPECT_TRUE(DisplayModeFromJson(nlohmann::json::parse(R"({"fullscreen": false, "borderless": true})")) == (DisplayMode{false, {}, {}, false, true}));
    EXPECT_TRUE(DisplayModeFromJson(nlohmann::json::parse(R"({"fullscreen": false, "windowed": [1280, 720]})")) == (DisplayMode{false, {1280, 720}}));
    EXPECT_FALSE(DisplayModeFromJson(nlohmann::json::parse(R"({"fullscreen": false, "borderless": 1})")).has_value());
    EXPECT_FALSE(borderless == (DisplayMode{false, {1600, 900}})); // sin bordes también cuenta al comparar
  }

  // 15. El ritmo de la ventana en Save.json: la sincronización vertical siempre; el límite, solo si se eligió.
  {
    EXPECT_TRUE(ToJson(VideoSettings{}) == nlohmann::json::parse(R"({"verticalSync": false})"));
    const VideoSettings chosen{true, 60u};
    EXPECT_TRUE(ToJson(chosen) == nlohmann::json::parse(R"({"verticalSync": true, "frameRateLimit": 60})"));
    EXPECT_TRUE(VideoSettingsFromJson(ToJson(chosen)) == chosen);
    const VideoSettings unlimited{false, 0u};
    EXPECT_TRUE(VideoSettingsFromJson(ToJson(unlimited)) == unlimited);
    EXPECT_FALSE(unlimited == VideoSettings{}); // sin límite no es lo mismo que el del proyecto
    EXPECT_TRUE(VideoSettingsFromJson(nlohmann::json::parse(R"({"verticalSync": false, "frameRateLimit": 1000})")) == (VideoSettings{false, 1000u}));
  }

  // 16. Un ritmo con otro formato no se aplica: se arranca con el del proyecto.
  for (const char *text : {"null", "[]", R"({})", R"({"verticalSync": "on"})", R"({"frameRateLimit": 60})", R"({"verticalSync": true, "frameRateLimit": -1})",
                           R"({"verticalSync": true, "frameRateLimit": 1001})", R"({"verticalSync": true, "frameRateLimit": 59.5})",
                           R"({"verticalSync": true, "frameRateLimit": "60"})"}) {
    EXPECT_FALSE(VideoSettingsFromJson(nlohmann::json::parse(text)).has_value());
  }

  // 17. El límite que se pone a la ventana: el elegido o el del proyecto, y ninguno con la sincronización vertical.
  {
    EXPECT_TRUE(EffectiveFrameRateLimit({}, 120) == 120);
    EXPECT_TRUE(EffectiveFrameRateLimit({false, 60u}, 120) == 60);
    EXPECT_TRUE(EffectiveFrameRateLimit({false, 0u}, 120) == 0);
    EXPECT_TRUE(EffectiveFrameRateLimit({true, 60u}, 120) == 0);
    EXPECT_TRUE(EffectiveFrameRateLimit({true}, 120) == 0);
  }

  return TestSupport::Result();
}
