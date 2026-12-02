// Herramientas del editor de dibujo sobre un documento (5B.2, Docs 04 §9.1): cada trazo, forma, relleno o movimiento es un paso.
#include "CharacterLab/DrawingDocument.h"
#include "CharacterLab/Painter.h"
#include "CharacterLab/Strings.h"
#include "TestSupport.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <utility>

namespace {
  using namespace AeCharacterLab;

  constexpr Rgba BLACK{0, 0, 0, 255};
  constexpr Rgba WHITE{255, 255, 255, 255};
  constexpr Rgba RED{255, 0, 0, 255};

  DrawingDocument Make(int width, int height) {
    std::string problem;
    std::optional<DrawingDocument> document = DrawingDocument::Create(width, height, problem);
    if (!document) {
      std::fprintf(stderr, "Create: %s\n", problem.c_str());
      std::exit(1);
    }
    return std::move(*document);
  }

  Rgba At(const DrawingDocument &document, int x, int y) { return document.ActiveLayer()->pixels->At(x, y); }

  int Painted(const DrawingDocument &document) {
    int count = 0;
    const Bitmap &pixels = *document.ActiveLayer()->pixels;
    for (int y = 0; y < pixels.Height(); ++y) {
      for (int x = 0; x < pixels.Width(); ++x) {
        count += pixels.At(x, y).a > 0 ? 1 : 0;
      }
    }
    return count;
  }

  void Click(Painter &painter, DrawingDocument &document, Point at, bool secondary = false) {
    painter.Press(document, at, secondary);
    painter.Release(document, at);
  }

  void Drag(Painter &painter, DrawingDocument &document, Point from, Point to, bool secondary = false) {
    painter.Press(document, from, secondary);
    painter.Drag(document, to);
    painter.Release(document, to);
  }

  void TestPencilAndEraser() {
    DrawingDocument document = Make(16, 8);
    Painter painter;
    // Un salto del puntero no deja huecos y todo el trazo es un paso.
    Drag(painter, document, {0, 0}, {9, 0});
    EXPECT_TRUE(Painted(document) == 10 && At(document, 5, 0) == BLACK && document.UndoSteps() == 1 && document.UndoLabel() == Strings::STEP_PAINT);
    // El botón derecho pinta con el secundario; el pincel de 3 cubre 3×3.
    painter.SetBrush(3);
    Click(painter, document, {5, 5}, true);
    EXPECT_TRUE(At(document, 4, 4) == WHITE && At(document, 6, 6) == WHITE && At(document, 3, 5).a == 0 && document.UndoSteps() == 2);
    // El borrador deja transparente.
    painter.Use(Tool::Eraser, &document);
    painter.SetBrush(1);
    Drag(painter, document, {0, 0}, {4, 0});
    EXPECT_TRUE(At(document, 2, 0).a == 0 && At(document, 5, 0) == BLACK && document.UndoLabel() == Strings::STEP_ERASE);
    // Esc a mitad de trazo lo quita sin dejar paso.
    const std::size_t steps = document.UndoSteps();
    painter.Use(Tool::Pencil, &document);
    painter.Press(document, {0, 7}, false);
    painter.Drag(document, {6, 7});
    painter.Cancel(document);
    EXPECT_TRUE(At(document, 3, 7).a == 0 && document.UndoSteps() == steps && !painter.Pressed());
    // En una capa bloqueada no pasa nada.
    document.SetLayerLocked(document.Active(), true);
    Click(painter, document, {10, 3});
    EXPECT_TRUE(At(document, 10, 3).a == 0 && !painter.Pressed());
    // Un puntero muy lejos del lienzo se acota: el trazo termina en seguida.
    document.SetLayerLocked(document.Active(), false);
    const auto start = std::chrono::steady_clock::now();
    Drag(painter, document, {0, 6}, {100000000, 6});
    EXPECT_TRUE(At(document, 15, 6) == BLACK && std::chrono::steady_clock::now() - start < std::chrono::seconds(2));
  }

  void TestFillAndShapes() {
    DrawingDocument document = Make(8, 8);
    Painter painter;
    painter.Use(Tool::Rectangle, &document);
    // La forma solo es vista previa hasta soltar.
    painter.Press(document, {1, 1}, false);
    painter.Drag(document, {5, 5});
    EXPECT_TRUE(painter.Preview().size() == 16 && Painted(document) == 0);
    painter.Release(document, {5, 5});
    EXPECT_TRUE(Painted(document) == 16 && painter.Preview().empty() && document.UndoLabel() == Strings::STEP_RECTANGLE);
    // Relleno con cuatro vecinos dentro del rectángulo: solo el interior.
    painter.Use(Tool::Fill, &document);
    painter.SetPrimary(RED);
    Click(painter, document, {3, 3});
    EXPECT_TRUE(At(document, 3, 3) == RED && At(document, 2, 2) == RED && At(document, 1, 1) == BLACK && At(document, 0, 0).a == 0);
    EXPECT_TRUE(document.UndoLabel() == Strings::STEP_FILL);
    // Línea y elipse llena, cada una un paso.
    const std::size_t steps = document.UndoSteps();
    painter.Use(Tool::Line, &document);
    Drag(painter, document, {0, 7}, {7, 7});
    painter.Use(Tool::Ellipse, &document);
    painter.SetFilled(true);
    Drag(painter, document, {6, 0}, {7, 1});
    EXPECT_TRUE(At(document, 4, 7) == RED && At(document, 7, 0) == RED && document.UndoSteps() == steps + 2 && document.UndoLabel() == Strings::STEP_ELLIPSE);
    // El cuentagotas toma el color visible: izquierdo al principal y derecho al secundario.
    painter.Use(Tool::Picker, &document);
    Click(painter, document, {1, 1}, true);
    Click(painter, document, {0, 0});
    EXPECT_TRUE(painter.Secondary() == BLACK && painter.Primary() == TRANSPARENT_PIXEL && document.UndoSteps() == steps + 2);
  }

  void TestSymmetry() {
    DrawingDocument document = Make(8, 8);
    Painter painter;
    EXPECT_TRUE(document.SetSymmetry(Symmetry{true, true, 8, 8}));
    Click(painter, document, {1, 2});
    EXPECT_TRUE(At(document, 1, 2) == BLACK && At(document, 6, 2) == BLACK && At(document, 1, 5) == BLACK && At(document, 6, 5) == BLACK && Painted(document) == 4);
    // Con el eje sobre una columna, el píxel del eje se pinta una vez y su reflejo cae en el mismo sitio.
    document.SetSymmetry(Symmetry{true, false, 7, 8});
    painter.Use(Tool::Line, &document);
    Drag(painter, document, {0, 7}, {2, 7});
    EXPECT_TRUE(At(document, 4, 7) == BLACK && At(document, 6, 7) == BLACK && At(document, 3, 7).a == 0);
  }

  void TestSelectionAndFloating() {
    DrawingDocument document = Make(10, 10);
    Painter painter;
    painter.SetPrimary(RED);
    painter.Use(Tool::Rectangle, &document);
    painter.SetFilled(true);
    Drag(painter, document, {1, 1}, {2, 2}); // un cuadrado rojo de 2×2
    const std::size_t steps = document.UndoSteps();
    // Seleccionar y mover: el hueco aparece al levantar, el flotante sigue al puntero y asentar es un paso.
    painter.Use(Tool::SelectRectangle, &document);
    Drag(painter, document, {0, 0}, {3, 3});
    EXPECT_TRUE(painter.CurrentSelection() && painter.CurrentSelection()->Bounds() == (Area{0, 0, 4, 4}));
    painter.Use(Tool::Move, &document);
    painter.Press(document, {1, 1}, false);
    EXPECT_TRUE(painter.CurrentFloating() && At(document, 1, 1).a == 0 && painter.Busy());
    painter.Drag(document, {6, 5});
    painter.Release(document, {6, 5});
    EXPECT_TRUE(painter.CurrentFloating() && painter.CurrentFloating()->origin == (Point{5, 4}));
    EXPECT_TRUE(painter.Commit(document) && At(document, 6, 5) == RED && At(document, 7, 6) == RED && At(document, 1, 1).a == 0);
    EXPECT_TRUE(document.UndoSteps() == steps + 1 && document.UndoLabel() == Strings::STEP_MOVE_SELECTION && painter.CurrentSelection());
    EXPECT_TRUE(document.Undo() && At(document, 1, 1) == RED && At(document, 6, 5).a == 0);
    // Esc con el flotante fuera de su sitio lo devuelve y no deja paso.
    painter.Use(Tool::SelectRectangle, &document);
    Drag(painter, document, {1, 1}, {2, 2});
    painter.Use(Tool::Move, &document);
    Drag(painter, document, {1, 1}, {8, 8});
    painter.Cancel(document);
    EXPECT_TRUE(!painter.CurrentFloating() && At(document, 1, 1) == RED && At(document, 8, 8).a == 0 && document.UndoSteps() == steps);
    // Un clic sin arrastrar quita la selección.
    painter.Use(Tool::SelectRectangle, &document);
    Click(painter, document, {5, 5});
    EXPECT_FALSE(painter.CurrentSelection().has_value());
    // Lazo: un triángulo alrededor del cuadrado.
    painter.Use(Tool::SelectLasso, &document);
    painter.Press(document, {0, 0}, false);
    painter.Drag(document, {6, 0});
    painter.Drag(document, {0, 6});
    painter.Release(document, {0, 6});
    EXPECT_TRUE(painter.CurrentSelection() && painter.CurrentSelection()->Contains(2, 2) && !painter.CurrentSelection()->Contains(6, 6));
  }

  void TestClipboardAndTransforms() {
    DrawingDocument document = Make(10, 10);
    Painter painter;
    painter.SetPrimary(RED);
    Drag(painter, document, {0, 0}, {2, 0}); // una barra roja de 3×1
    painter.Use(Tool::SelectRectangle, &document);
    Drag(painter, document, {0, 0}, {2, 0});
    // Copiar y pegar: el flotante sale en el mismo sitio y asentarlo es un paso «Pegar».
    EXPECT_TRUE(painter.Copy(document) && painter.HasClipboard() && painter.Paste(document) && painter.Current() == Tool::Move);
    painter.Press(document, {0, 0}, false);
    painter.Drag(document, {0, 5});
    painter.Release(document, {0, 5});
    EXPECT_TRUE(painter.Commit(document) && At(document, 2, 5) == RED && At(document, 2, 0) == RED && document.UndoLabel() == Strings::STEP_PASTE);
    // Cortar: el portapapeles se llena y la capa queda vacía en un paso.
    painter.Use(Tool::SelectRectangle, &document);
    Drag(painter, document, {0, 5}, {2, 5});
    EXPECT_TRUE(painter.Cut(document) && At(document, 1, 5).a == 0 && document.UndoLabel() == Strings::STEP_DELETE);
    // Duplicar no toca la capa hasta asentar.
    Drag(painter, document, {0, 0}, {2, 0});
    EXPECT_TRUE(painter.Duplicate(document) && At(document, 1, 0) == RED && painter.CurrentFloating());
    painter.Cancel(document);
    EXPECT_TRUE(At(document, 1, 0) == RED && !painter.CurrentFloating());
    // Girar 90°: la barra de 3×1 pasa a 1×3 alrededor de su centro.
    painter.Use(Tool::SelectRectangle, &document);
    Drag(painter, document, {0, 0}, {2, 0});
    EXPECT_TRUE(painter.TransformSelection(document, Transform::RotateRight));
    const std::optional<Floating> &turned = painter.CurrentFloating();
    EXPECT_TRUE(turned && turned->pixels.Width() == 1 && turned->pixels.Height() == 3 && turned->origin == (Point{1, -1}));
    EXPECT_TRUE(painter.Commit(document) && At(document, 1, 0) == RED && At(document, 1, 1) == RED && At(document, 0, 0).a == 0);
    EXPECT_TRUE(document.UndoLabel() == Strings::STEP_TRANSFORM);
    // Sin selección se transforma la capa entera: voltear la deja abajo y lo vacío del flotante no borra al asentar.
    painter.Deselect(document);
    EXPECT_TRUE(painter.TransformSelection(document, Transform::FlipVertical) && painter.CurrentFloating()->pixels.Width() == 10);
    EXPECT_TRUE(painter.Commit(document) && At(document, 1, 9) == RED && At(document, 1, 0).a == 0);
    // Cambiar de herramienta asienta el flotante; olvidar (otro dibujo) quita selección y flotante.
    painter.Use(Tool::SelectRectangle, &document);
    Drag(painter, document, {1, 9}, {1, 9});
    (void)painter.SelectAll(document);
    EXPECT_TRUE(painter.Duplicate(document));
    painter.Use(Tool::Pencil, &document);
    EXPECT_FALSE(painter.CurrentFloating().has_value());
    painter.Forget();
    EXPECT_TRUE(!painter.CurrentSelection() && !painter.CurrentFloating() && painter.HasClipboard()); // el portapapeles sigue
  }

  // Cada paso dice lo que se hizo: asentar un duplicado es «Duplicar selección» y tirar lo levantado, «Borrar selección».
  void TestStepNames() {
    DrawingDocument document = Make(8, 8);
    Painter painter;
    Click(painter, document, {1, 1});
    painter.Use(Tool::SelectRectangle, &document);
    Drag(painter, document, {0, 0}, {2, 2});
    EXPECT_TRUE(painter.Duplicate(document));
    Drag(painter, document, {1, 1}, {5, 5});
    EXPECT_TRUE(painter.Commit(document) && At(document, 5, 5) == BLACK && At(document, 1, 1) == BLACK && document.UndoLabel() == Strings::STEP_DUPLICATE);
    Drag(painter, document, {5, 5}, {6, 6}); // Mover sigue elegido: levanta lo asentado
    EXPECT_TRUE(painter.Delete(document) && At(document, 5, 5).a == 0 && At(document, 6, 6).a == 0 && document.UndoLabel() == Strings::STEP_DELETE);
    EXPECT_TRUE(document.Undo() && At(document, 5, 5) == BLACK && At(document, 1, 1) == BLACK);
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  TestPencilAndEraser();
  TestFillAndShapes();
  TestSymmetry();
  TestSelectionAndFloating();
  TestClipboardAndTransforms();
  TestStepNames();
  return TestSupport::Result();
}
