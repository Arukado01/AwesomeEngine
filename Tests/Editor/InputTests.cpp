#include "Editor/EditorInput.h"
#include "TestSupport.h"

#include <SFML/Window/Event.hpp>

#include <imgui.h>

#include <cfloat>
#include <cstdint>
#include <cstdlib>

namespace {
  constexpr std::uintptr_t MAIN = 1, PANEL = 2; // la principal y la de un panel suelto

  // Dear ImGui sin ventana, con contexto nuevo por caso.
  struct Context {
    Context() {
      ImGui::CreateContext();
      ImGuiIO &io = ImGui::GetIO();
      io.IniFilename = nullptr;
      io.DisplaySize = ImVec2(1280.f, 720.f);
      unsigned char *pixels = nullptr;
      int width = 0, height = 0;
      io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height); // atlas en memoria, sin tarjeta gráfica
    }
    ~Context() { ImGui::DestroyContext(); }

    // Aplica la cola y dice si se perdió el foco.
    bool Step() {
      ImGui::GetIO().DeltaTime = 1.f / 60.f;
      ImGui::NewFrame();
      const bool lostFocus = ImGui::GetIO().AppFocusLost;
      ImGui::EndFrame();
      return lostFocus;
    }
  };

  bool At(float x, float y) {
    const ImVec2 position = ImGui::GetIO().MousePos;
    return position.x == x && position.y == y;
  }

  bool NoMouse() { return !ImGui::IsMousePosValid(&ImGui::GetIO().MousePos); }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  const ImVec2 corner(0.f, 0.f); // con una ventana el origen es el área cliente

  // El movimiento llega con la posición de la ventana.
  {
    Context context;
    ImGuiIO &io = ImGui::GetIO();
    AeEditor::EditorInput input;
    EXPECT_TRUE(input.Mouse(sf::Event::MouseMoved{{100, 50}}, MAIN, corner, io));
    context.Step();
    EXPECT_TRUE(At(100.f, 50.f));
    EXPECT_TRUE(input.MouseOverEditor());
    EXPECT_FALSE(input.Mouse(sf::Event::KeyPressed{}, MAIN, corner, io));
    EXPECT_FALSE(input.Mouse(sf::Event::TextEntered{U'ñ'}, MAIN, corner, io));
    EXPECT_FALSE(input.Mouse(sf::Event::Closed{}, MAIN, corner, io));
    context.Step();
    EXPECT_TRUE(At(100.f, 50.f));
  }

  // Con varias ventanas las coordenadas son de pantalla.
  {
    Context context;
    ImGuiIO &io = ImGui::GetIO();
    AeEditor::EditorInput input;
    input.Mouse(sf::Event::MouseMoved{{100, 50}}, MAIN, ImVec2(300.f, 200.f), io);
    context.Step();
    EXPECT_TRUE(At(400.f, 250.f));
    input.Mouse(sf::Event::MouseMoved{{10, 20}}, PANEL, ImVec2(1700.f, 90.f), io);
    context.Step();
    EXPECT_TRUE(At(1710.f, 110.f));
    input.Mouse(sf::Event::MouseButtonPressed{sf::Mouse::Button::Left, {-5, 30}}, PANEL, ImVec2(1700.f, 90.f), io); // arrastre que sale por la izquierda
    context.Step();
    EXPECT_TRUE(At(1695.f, 120.f) && io.MouseDown[0]);
  }

  // Los cinco botones conservan número y punto.
  {
    Context context;
    ImGuiIO &io = ImGui::GetIO();
    AeEditor::EditorInput input;
    const sf::Mouse::Button buttons[] = {sf::Mouse::Button::Left, sf::Mouse::Button::Right, sf::Mouse::Button::Middle, sf::Mouse::Button::Extra1,
                                         sf::Mouse::Button::Extra2};
    input.Mouse(sf::Event::MouseMoved{{5, 5}}, MAIN, corner, io);
    context.Step();
    for (int index = 0; index < 5; ++index) {
      EXPECT_TRUE(input.Mouse(sf::Event::MouseButtonPressed{buttons[index], {40 + index, 60}}, MAIN, corner, io));
      context.Step();
      EXPECT_TRUE(io.MouseDown[index] && At(40.f + static_cast<float>(index), 60.f));
      EXPECT_TRUE(input.Mouse(sf::Event::MouseButtonReleased{buttons[index], {41 + index, 61}}, MAIN, corner, io));
      context.Step();
      EXPECT_TRUE(!io.MouseDown[index] && At(41.f + static_cast<float>(index), 61.f));
    }
  }

  // Cada rueda llega por su eje.
  {
    Context context;
    ImGuiIO &io = ImGui::GetIO();
    AeEditor::EditorInput input;
    input.Mouse(sf::Event::MouseMoved{{30, 40}}, MAIN, corner, io);
    context.Step(); // movimiento y rueda llegan en frames distintos
    EXPECT_TRUE(input.Mouse(sf::Event::MouseWheelScrolled{sf::Mouse::Wheel::Vertical, 2.f, {30, 40}}, MAIN, corner, io));
    ImGui::NewFrame();
    EXPECT_NEAR(io.MouseWheel, 2.f, 0.0001);
    EXPECT_NEAR(io.MouseWheelH, 0.f, 0.0001);
    EXPECT_TRUE(At(30.f, 40.f));
    ImGui::EndFrame();
    input.Mouse(sf::Event::MouseWheelScrolled{sf::Mouse::Wheel::Horizontal, -1.f, {30, 40}}, MAIN, corner, io);
    ImGui::NewFrame();
    EXPECT_NEAR(io.MouseWheel, 0.f, 0.0001);
    EXPECT_NEAR(io.MouseWheelH, -1.f, 0.0001);
    ImGui::EndFrame();
  }

  // Fuera de la ventana no hay posición.
  {
    Context context;
    ImGuiIO &io = ImGui::GetIO();
    AeEditor::EditorInput input;
    input.Mouse(sf::Event::MouseEntered{}, MAIN, corner, io);
    input.Mouse(sf::Event::MouseMoved{{200, 100}}, MAIN, corner, io);
    context.Step();
    EXPECT_TRUE(At(200.f, 100.f));
    EXPECT_TRUE(input.Mouse(sf::Event::MouseLeft{}, MAIN, corner, io));
    context.Step();
    EXPECT_TRUE(NoMouse());
    EXPECT_FALSE(input.MouseOverEditor());
    input.Mouse(sf::Event::MouseEntered{}, MAIN, corner, io);
    input.Mouse(sf::Event::MouseMoved{{10, 10}}, MAIN, corner, io);
    context.Step();
    EXPECT_TRUE(At(10.f, 10.f));
  }

  // Un arrastre fuera conserva la posición.
  {
    Context context;
    ImGuiIO &io = ImGui::GetIO();
    AeEditor::EditorInput input;
    input.Mouse(sf::Event::MouseEntered{}, MAIN, corner, io);
    input.Mouse(sf::Event::MouseButtonPressed{sf::Mouse::Button::Left, {600, 300}}, MAIN, corner, io);
    context.Step();
    input.Mouse(sf::Event::MouseLeft{}, MAIN, corner, io);
    input.Mouse(sf::Event::MouseMoved{{1400, 300}}, MAIN, corner, io); // ya fuera, a la derecha
    context.Step();
    EXPECT_TRUE(At(1400.f, 300.f) && io.MouseDown[0]);
    input.Mouse(sf::Event::MouseButtonReleased{sf::Mouse::Button::Left, {1400, 300}}, MAIN, corner, io);
    context.Step();
    EXPECT_FALSE(io.MouseDown[0]);
    context.Step();
    EXPECT_TRUE(NoMouse()); // se soltó fuera de todas las ventanas del editor
  }

  // Pasar entre ventanas no pierde el ratón.
  {
    Context context;
    ImGuiIO &io = ImGui::GetIO();
    AeEditor::EditorInput input;
    const ImVec2 panelCorner(1700.f, 90.f);
    input.Mouse(sf::Event::MouseEntered{}, MAIN, corner, io);
    input.Mouse(sf::Event::MouseMoved{{1270, 100}}, MAIN, corner, io);
    context.Step();
    // Primero entra en el panel y luego sale de la principal.
    input.Mouse(sf::Event::MouseEntered{}, PANEL, panelCorner, io);
    input.Mouse(sf::Event::MouseMoved{{3, 12}}, PANEL, panelCorner, io);
    input.Mouse(sf::Event::MouseLeft{}, MAIN, corner, io);
    context.Step();
    EXPECT_TRUE(At(1703.f, 102.f));
    EXPECT_TRUE(input.MouseOverEditor());
    input.Mouse(sf::Event::MouseLeft{}, PANEL, panelCorner, io);
    context.Step();
    EXPECT_TRUE(NoMouse());

    // Al destruirse la ventana deja de contar el ratón.
    input.Mouse(sf::Event::MouseMoved{{3, 12}}, PANEL, panelCorner, io);
    context.Step();
    EXPECT_TRUE(input.MouseOverEditor());
    input.WindowClosed(PANEL, io);
    context.Step();
    EXPECT_TRUE(NoMouse() && !input.MouseOverEditor());
  }

  // Un movimiento sin entrada también cuenta como encima.
  {
    Context context;
    ImGuiIO &io = ImGui::GetIO();
    AeEditor::EditorInput input;
    input.Mouse(sf::Event::MouseMoved{{50, 60}}, MAIN, corner, io);
    input.Mouse(sf::Event::MouseButtonPressed{sf::Mouse::Button::Left, {50, 60}}, MAIN, corner, io);
    context.Step();
    input.Mouse(sf::Event::MouseButtonReleased{sf::Mouse::Button::Left, {50, 60}}, MAIN, corner, io);
    context.Step();
    context.Step();
    EXPECT_TRUE(At(50.f, 60.f));
  }

  // El foco se avisa al principio y al cambiar.
  {
    Context context;
    ImGuiIO &io = ImGui::GetIO();
    AeEditor::EditorInput input;
    input.Focus(false, io);
    EXPECT_TRUE(context.Step()); // primer aviso, aunque sea «sin foco»
    input.Focus(false, io);
    EXPECT_FALSE(context.Step()); // sin cambio no hay aviso
    input.Focus(true, io);
    EXPECT_FALSE(context.Step());

    // Al perder el foco se sueltan las teclas.
    io.AddKeyEvent(ImGuiKey_A, true);
    context.Step();
    EXPECT_TRUE(ImGui::IsKeyDown(ImGuiKey_A));
    input.Focus(true, io);
    context.Step();
    EXPECT_TRUE(ImGui::IsKeyDown(ImGuiKey_A));
    input.Focus(false, io);
    EXPECT_TRUE(context.Step());
    context.Step();
    EXPECT_FALSE(ImGui::IsKeyDown(ImGuiKey_A));
  }

  return TestSupport::Result();
}
