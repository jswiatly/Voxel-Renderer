# Diagramy kodu

Diagramy są generowane z `compile_commands.json` przez clang-uml 0.6.3.
Narzędzie musi być dostępne jako `clang-uml` w `PATH` albo w
`tools/clang-uml/bin/clang-uml.exe`; lokalny katalog narzędzia jest ignorowany przez Git.

```powershell
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release --target uml
cmake --build build-release --target uml-mermaid
```

`uml` zapisuje pliki PlantUML (`.puml`), a `uml-mermaid` ich odpowiedniki Mermaid (`.mmd`).

| Diagram | Zakres |
| --- | --- |
| `all_classes` | Wszystkie klasy projektu, z relacjami i podziałem na katalogi. |
| `architecture` | Zależności między modułami `src`. |
| `includes` | Graf lokalnych `#include`. |
| `startup_sequence` | Przepływ wywołań od `main()` przez uruchomienie silnika. |
| `engine_context` | Dwie warstwy zależności wokół `Engine`. |
| `renderer_context` | Dwie warstwy zależności wokół `Renderer`. |
| `world_context` | Dwie warstwy zależności wokół `World`. |

`src/stb_image.h` jest biblioteką zewnętrzną, więc jest wykluczony z diagramów projektu.
