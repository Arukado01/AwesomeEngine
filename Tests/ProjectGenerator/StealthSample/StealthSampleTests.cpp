#include "StealthSample.h"
#include "TestSupport.h"

#include <SFML/Graphics/RenderWindow.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <optional>

// Muestra de tactical-stealth@1 (7A.1): la plantilla stealth-demo@1 rellenada para el juego StealthSample, con su registro y sus capacidades.
// Comprueba lo que publica el perfil: dos alturas en pantalla, un observador que ve al actor o lo pierde tras el obstáculo, y anularlo sin mover a nadie.
namespace {
  using StealthSample::Game;
  using namespace StealthSample;

  bool Near(sf::Vector2f a, sf::Vector2f b, float tolerance = 0.001f) {
    return (a - b).length() <= tolerance;
  }

  // Lo que hace el motor al salir de una escena: OnCleanup y después limpia lo suyo.
  void Leave(EngineContext &ctx, Scene &scene) {
    scene.OnCleanup();
    ctx.animations.Clear();
    ctx.input.Clear();
  }

  // Un frame con un evento de entrada, como lo entrega el motor: eventos, flancos y actualización de la escena.
  void Frame(EngineContext &ctx, Game &game, const std::optional<sf::Event> &event = std::nullopt) {
    ctx.input.BeginFrame();
    if (event) {
      ctx.input.ProcessEvent(*event);
    }
    ctx.input.Update();
    game.Update();
  }

  // La regla de la muestra, escrita de otra manera que en la escena: la mirada se recorre punto a punto y sobre el obstáculo tiene que ir por encima de él.
  bool Expected(sf::Vector2f actor, float height, bool blocks) {
    const sf::Vector2f sight = actor - OBSERVER;
    if (sight.length() > SIGHT_RANGE) {
      return false;
    }
    if (!blocks) {
      return true;
    }
    const float eye = EYE_HEIGHT; // el observador pisa el suelo llano
    const float head = height + EYE_HEIGHT;
    for (int i = 0; i <= 4000; ++i) {
      const float t = static_cast<float>(i) / 4000.f;
      if (OBSTACLE.contains(OBSERVER + sight * t) && eye + (head - eye) * t < OBSTACLE_HEIGHT) {
        return false;
      }
    }
    return true;
  }

  // El punto que queda detrás del obstáculo, visto desde el observador, a esa distancia de su centro.
  sf::Vector2f Behind(float distance) {
    const sf::Vector2f center = OBSTACLE.getCenter();
    return center + (center - OBSERVER).normalized() * distance;
  }

  // El registro generado y las capacidades del perfil: las cuatro obligatorias, sin las opcionales.
  void TestCapabilities() {
    std::printf("capabilities\n");
    namespace Capabilities = StealthSample::Capabilities;
    EXPECT_TRUE(Capabilities::PROFILE == "tactical-stealth@1");
    EXPECT_TRUE(Capabilities::HAS_AXONO_VIEW && Capabilities::HAS_SCENE && Capabilities::HAS_INPUT && Capabilities::HAS_RENDER_2D);
    EXPECT_FALSE(Capabilities::HAS_CHARACTER_2D || Capabilities::HAS_LAN || Capabilities::HAS_HEX_GRID || Capabilities::HAS_SAVE_JSON);
  }

  // Proyección: el mismo punto, a dos alturas, cae en la misma columna y más arriba; y de la pantalla se vuelve al mundo si se dice la altura.
  void TestProjection(EngineContext &ctx) {
    std::printf("projection\n");
    Game game(ctx);
    game.Start();
    EXPECT_TRUE(Near(game.ActorPosition(), ACTOR_START) && game.ActorHeight() == 0.f);
    const sf::Vector2f rise = VIEW_BASIS.axisZ * PLATFORM_HEIGHT; // lo que sube en pantalla la zona elevada
    EXPECT_TRUE(rise.x == 0.f && rise.y < -1.f);
    int checked = 0;
    for (const sf::Vector2f world : {sf::Vector2f(0.f, 0.f), sf::Vector2f(3.f, 4.f), sf::Vector2f(11.25f, 2.5f), sf::Vector2f(15.5f, 11.5f), sf::Vector2f(8.75f, 3.1f)}) {
      const sf::Vector2f ground = game.PointOf(world, 0.f);
      const sf::Vector2f raised = game.PointOf(world, PLATFORM_HEIGHT);
      EXPECT_TRUE(Near(raised - ground, rise));
      for (const float height : {0.f, 0.5f, PLATFORM_HEIGHT}) {
        EXPECT_TRUE(Near(game.WorldAt(game.PointOf(world, height), height), world));
        ++checked;
      }
      // Con la altura equivocada se vuelve a otro punto: más al fondo, lo que la altura sube en pantalla.
      const sf::Vector2f wrong = game.WorldAt(raised, 0.f);
      EXPECT_TRUE(Near(wrong, world + sf::Vector2f(0.f, rise.y / VIEW_BASIS.axisY.y)) && !Near(wrong, world, 0.5f));
    }
    EXPECT_TRUE(checked == 15);
    // De frente desde arriba: x va a la derecha, y hacia abajo en pantalla y a la mitad.
    const sf::Vector2f origin = game.PointOf({0.f, 0.f}, 0.f);
    EXPECT_TRUE(Near(game.PointOf({1.f, 0.f}, 0.f) - origin, VIEW_BASIS.axisX) && Near(game.PointOf({0.f, 1.f}, 0.f) - origin, VIEW_BASIS.axisY));
    EXPECT_TRUE(VIEW_BASIS.axisX.y == 0.f && VIEW_BASIS.axisY.x == 0.f && VIEW_BASIS.axisY.y * 2.f == VIEW_BASIS.axisX.x);
    Leave(ctx, game);
  }

  // Alturas y suelo: la rampa sube poco a poco, el borde de la zona elevada no se salta y fuera del escenario no hay suelo.
  void TestGround(EngineContext &ctx) {
    std::printf("ground\n");
    Game game(ctx);
    game.Start();
    EXPECT_TRUE(game.HeightAt({1.f, 1.f}) == 0.f && game.HeightAt({12.f, 2.f}) == PLATFORM_HEIGHT);
    EXPECT_TRUE(game.HeightAt({9.f, 2.f}) == PLATFORM_HEIGHT / 2.f); // a media rampa
    EXPECT_FALSE(game.HeightAt({-0.1f, 3.f}).has_value() || game.HeightAt({3.f, 12.5f}).has_value() || game.HeightAt({16.5f, 1.f}).has_value());
    // Fuera del escenario o sobre el obstáculo no se coloca, y el actor se queda donde estaba.
    EXPECT_FALSE(game.Place({-1.f, 2.f}) || game.Place(OBSTACLE.getCenter()));
    EXPECT_TRUE(Near(game.ActorPosition(), ACTOR_START));

    // Por la rampa: de oeste a este la altura sube sin saltos y el punto en pantalla también.
    EXPECT_TRUE(game.Place({7.5f, 2.5f}) && game.ActorHeight() == 0.f);
    float last = 0.f;
    sf::Vector2f screen = game.PointOf(game.ActorPosition(), game.ActorHeight());
    int climbing = 0;
    for (int step = 0; step < 80 && game.ActorPosition().x < 11.f; ++step) {
      EXPECT_TRUE(game.Step({1.f, 0.f}, 0.0125f)); // 0,05 unidades por paso
      const sf::Vector2f now = game.PointOf(game.ActorPosition(), game.ActorHeight());
      EXPECT_TRUE(game.ActorHeight() >= last && game.ActorHeight() - last <= MAX_STEP && (now - screen).length() < 4.f);
      climbing += game.ActorHeight() > last ? 1 : 0;
      last = game.ActorHeight();
      screen = now;
    }
    EXPECT_TRUE(game.ActorPosition().x >= 11.f && game.ActorHeight() == PLATFORM_HEIGHT && climbing >= 30);

    // El borde: desde el suelo no se sube de golpe, y desde arriba no se baja de golpe.
    EXPECT_TRUE(game.Place({9.5f, 4.5f}));
    game.Step({1.f, 0.f}, 1.f);
    EXPECT_TRUE(game.ActorPosition().x < PLATFORM.position.x && game.ActorHeight() == 0.f);
    EXPECT_TRUE(game.Place({10.3f, 4.5f}) && game.ActorHeight() == PLATFORM_HEIGHT);
    game.Step({-1.f, 0.f}, 1.f);
    EXPECT_TRUE(game.ActorPosition().x >= PLATFORM.position.x && game.ActorHeight() == PLATFORM_HEIGHT);
    game.Step({0.f, 1.f}, 1.f);
    EXPECT_TRUE(game.ActorPosition().y < PLATFORM.position.y + PLATFORM.size.y && game.ActorHeight() == PLATFORM_HEIGHT);

    // Los límites del suelo y el obstáculo: no se sale ni se atraviesa, y de lado resbala.
    EXPECT_TRUE(game.Place(ACTOR_START));
    game.Step({-1.f, 0.f}, 5.f);
    EXPECT_TRUE(game.ActorPosition().x >= 0.f && game.ActorPosition().x < 0.2f && game.ActorPosition().y == ACTOR_START.y);
    EXPECT_FALSE(game.Step({-1.f, 0.f}, 1.f)); // ya no avanza
    EXPECT_TRUE(game.Place({7.5f, 4.f}));
    game.Step({0.f, 1.f}, 2.f);
    EXPECT_TRUE(game.ActorPosition().y <= OBSTACLE.position.y - ACTOR_RADIUS + 0.001f && game.ActorPosition().y > 4.5f);
    const float held = game.ActorPosition().y;
    EXPECT_TRUE(game.Step({1.f, 1.f}, 0.25f) && game.ActorPosition().x > 7.5f && game.ActorPosition().y == held);
    // Sin dirección o sin tiempo no se mueve.
    const sf::Vector2f before = game.ActorPosition();
    EXPECT_FALSE(game.Step({0.f, 0.f}, 1.f) || game.Step({1.f, 0.f}, 0.f));
    EXPECT_TRUE(game.ActorPosition() == before);
    Leave(ctx, game);
  }

  // Visión: al alcance lo ve, tras el obstáculo lo pierde y desde arriba lo ve por encima; anular el obstáculo cambia lo que se ve sin mover al actor.
  void TestVision(EngineContext &ctx) {
    std::printf("vision\n");
    Game game(ctx);
    game.Start();
    EXPECT_TRUE(game.ObstacleBlocks() && game.Seen()); // de salida, a la vista

    // Detrás del obstáculo, en el suelo.
    const sf::Vector2f hidden = Behind(1.6f);
    EXPECT_TRUE(game.Place(hidden) && game.ActorHeight() == 0.f && (hidden - OBSERVER).length() < SIGHT_RANGE);
    EXPECT_FALSE(game.Seen());
    const sf::Vector2f position = game.ActorPosition();
    const float height = game.ActorHeight();
    const sf::Vector2f screen = game.PointOf(position, height);
    game.SetObstacle(false);
    EXPECT_TRUE(!game.ObstacleBlocks() && game.Seen());
    EXPECT_TRUE(game.ActorPosition() == position && game.ActorHeight() == height && game.PointOf(game.ActorPosition(), game.ActorHeight()) == screen);
    game.SetObstacle(true);
    EXPECT_TRUE(game.ObstacleBlocks() && !game.Seen() && game.ActorPosition() == position && game.ActorHeight() == height);

    // En la misma línea, pero arriba: la mirada pasa por encima del obstáculo. A ras de suelo, ese mismo punto quedaría tapado.
    const sf::Vector2f over = Behind(4.2f);
    EXPECT_TRUE(game.Place(over) && game.ActorHeight() == PLATFORM_HEIGHT && (over - OBSERVER).length() < SIGHT_RANGE);
    EXPECT_TRUE(game.Seen() && !Expected(over, 0.f, true));

    // Fuera de alcance no lo ve, con obstáculo o sin él.
    EXPECT_TRUE(game.Place({15.5f, 0.5f}) && !game.Seen());
    game.SetObstacle(false);
    EXPECT_FALSE(game.Seen());
    game.SetObstacle(true);

    // Todo el escenario, punto a punto, contra la regla escrita aparte: con el obstáculo y sin él.
    int seen = 0, lost = 0, overWall = 0, checked = 0;
    for (float y = 0.19f; y < FLOOR.size.y; y += 0.37f) {
      for (float x = 0.19f; x < FLOOR.size.x; x += 0.37f) {
        if (!game.Place({x, y})) {
          continue;
        }
        for (const bool blocks : {true, false}) {
          game.SetObstacle(blocks);
          const bool expected = Expected({x, y}, game.ActorHeight(), blocks);
          EXPECT_TRUE(game.Seen() == expected);
          if (game.Seen() != expected) {
            std::printf("  (%.2f, %.2f) at height %.2f with the obstacle %s: seen %d, expected %d\n", x, y, game.ActorHeight(), blocks ? "on" : "off", game.Seen(), expected);
          }
        }
        game.SetObstacle(true);
        ++checked;
        seen += game.Seen() ? 1 : 0;
        lost += !game.Seen() && Expected({x, y}, game.ActorHeight(), false) ? 1 : 0;
        overWall += game.Seen() && game.ActorHeight() > 0.f && !Expected({x, y}, 0.f, true) ? 1 : 0;
      }
    }
    std::printf("  %d points: %d seen, %d hidden by the obstacle, %d seen over it from above\n", checked, seen, lost, overWall);
    // El escenario de la muestra enseña las tres cosas: a la vista, tapado por el obstáculo y visto por encima desde arriba.
    EXPECT_TRUE(checked > 1000 && seen > 500 && lost >= 10 && overWall >= 3);
    Leave(ctx, game);
  }

  // Dibujar no mueve nada, un frame sin tiempo tampoco, y la tecla del obstáculo lo alterna una vez por pulsación.
  void TestFrames(EngineContext &ctx) {
    std::printf("frames\n");
    Game game(ctx);
    game.Start();
    EXPECT_TRUE(game.Place(Behind(1.6f)) && !game.Seen());
    const sf::Vector2f position = game.ActorPosition();
    game.Render();
    game.Render();
    Frame(ctx, game); // el reloj no corre en la prueba
    EXPECT_TRUE(game.ActorPosition() == position && game.ObstacleBlocks() && !game.Seen());

    const auto key = [](bool pressed) {
      if (pressed) {
        sf::Event::KeyPressed event;
        event.scancode = sf::Keyboard::Scan::Space;
        return sf::Event(event);
      }
      sf::Event::KeyReleased event;
      event.scancode = sf::Keyboard::Scan::Space;
      return sf::Event(event);
    };
    Frame(ctx, game, key(true));
    EXPECT_TRUE(!game.ObstacleBlocks() && game.Seen() && game.ActorPosition() == position); // se ve a través, y nadie se movió
    Frame(ctx, game); // mantenida: no vuelve a alternar
    EXPECT_FALSE(game.ObstacleBlocks());
    Frame(ctx, game, key(false));
    EXPECT_FALSE(game.ObstacleBlocks());
    Frame(ctx, game, key(true));
    EXPECT_TRUE(game.ObstacleBlocks() && !game.Seen() && game.ActorPosition() == position);
    Frame(ctx, game, key(false));
    // Start devuelve al actor a su sitio y enciende el obstáculo.
    game.SetObstacle(false);
    game.Start();
    EXPECT_TRUE(game.ObstacleBlocks() && Near(game.ActorPosition(), ACTOR_START) && game.ActorHeight() == 0.f && game.Seen());
    Leave(ctx, game);
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false); // la prueba negativa comprueba que un fallo se ve
  }
  TestCapabilities();
  {
    // Ventana oculta: la prueba no toma el foco ni mueve el ratón; la escena se maneja por sus consultas y por eventos.
    sf::RenderWindow window(sf::VideoMode({320, 240}), "tools.project_stealth_sample", sf::Style::None);
    window.setVisible(false);
    EngineContext ctx(window);
    TestProjection(ctx);
    TestGround(ctx);
    TestVision(ctx);
    TestFrames(ctx);
  }
  return TestSupport::Result();
}
