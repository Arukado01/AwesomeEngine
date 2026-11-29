#include "Core/DisplaySettings.h"
#include "TestSupport.h"

namespace {
  constexpr DisplayMode WINDOWED{false};
  constexpr DisplayMode FULLSCREEN{true};
} // namespace

int main() {
  // Confirmar a tiempo deja el modo nuevo.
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

  // Cancelar devuelve el modo anterior.
  {
    DisplayConfirmation confirmation;
    confirmation.Request(WINDOWED, FULLSCREEN, sf::Time::Zero);
    const auto restored = confirmation.Cancel();
    EXPECT_TRUE(restored && *restored == WINDOWED);
    EXPECT_FALSE(confirmation.IsPending());
  }

  // Al vencer el plazo se revierte.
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

  // En pausa el plazo vence igual.
  {
    DisplayConfirmation confirmation;
    const sf::Time pausedGameTime = sf::seconds(42.f); // el reloj de juego se queda quieto
    confirmation.Request(FULLSCREEN, WINDOWED, sf::seconds(1.f));
    EXPECT_FALSE(confirmation.Expire(sf::seconds(1.f)).has_value());
    EXPECT_TRUE(pausedGameTime == sf::seconds(42.f));
    const auto restored = confirmation.Expire(sf::seconds(11.f)); // diez segundos reales después
    EXPECT_TRUE(restored && *restored == FULLSCREEN);
  }

  // Una segunda petición conserva el último modo confirmado.
  {
    DisplayConfirmation confirmation;
    confirmation.Request(WINDOWED, FULLSCREEN, sf::Time::Zero);
    confirmation.Request(FULLSCREEN, WINDOWED, sf::seconds(3.f)); // "anterior" aquí ya no es el confirmado
    EXPECT_NEAR(confirmation.Remaining(sf::seconds(3.f)).asSeconds(), 10.0, 0.001); // el plazo se reinicia
    const auto restored = confirmation.Cancel();
    EXPECT_TRUE(restored && *restored == WINDOWED);
  }

  // Sin cambio pendiente no se devuelve nada.
  {
    DisplayConfirmation confirmation;
    EXPECT_FALSE(confirmation.Confirm().has_value());
    EXPECT_FALSE(confirmation.Cancel().has_value());
    EXPECT_FALSE(confirmation.Expire(sf::seconds(99.f)).has_value());
    EXPECT_NEAR(confirmation.Remaining(sf::Time::Zero).asSeconds(), 0.0, 0.001);
  }

  // Save.json de ida y vuelta con el formato antiguo.
  {
    EXPECT_TRUE(ToJson(FULLSCREEN) == nlohmann::json::parse(R"({"fullscreen": true})"));
    EXPECT_TRUE(DisplayModeFromJson(ToJson(FULLSCREEN)) == FULLSCREEN);
    EXPECT_TRUE(DisplayModeFromJson(nlohmann::json::parse(R"({"fullscreen": false})")) == WINDOWED);
  }

  // Un valor desconocido deja el motor en ventana.
  for (const char *text : {"null", "true", "[]", R"({})", R"({"fullscreen": "yes"})", R"({"fullscreen": 1})"}) {
    EXPECT_FALSE(DisplayModeFromJson(nlohmann::json::parse(text)).has_value());
  }

  return TestSupport::Result();
}
