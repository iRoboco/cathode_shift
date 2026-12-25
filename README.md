# CATHODE SHIFT

Воксельная игра на C++ и Axmol 2.11.3. Мир генерируется по сиду, поддерживает редактирование блоков, кубический и Voronoi-террейн, воду и сохранение изменений.

## Сборка и тесты

Для Windows нужны Visual Studio 2022 с инструментами C++, Windows SDK, CMake и исходники Axmol 2.11.3. Укажите `AX_ROOT` на каталог движка перед запуском CMake.

```powershell
$env:AX_ROOT = 'C:\path\to\axmol-2.11.3'
cmake -S . -B build-win64 -G 'Visual Studio 17 2022' -A x64
cmake --build build-win64 --config Debug --target cathode_shift
cmake --build build-win64 --config Debug --target chunk_data_tests
ctest --test-dir build-win64 -C Debug --output-on-failure
```

В локальном рабочем окружении из родительской папки доступен скрипт `./build-cathode.ps1 -Test`. Тесты включены по умолчанию через `CATHODE_BUILD_TESTS`.

## Структура

| Каталог | Назначение |
|---|---|
| `Source/World/` | Хранение чанков, правки, стриминг и фоновые задачи |
| `Source/Generation/` | Генерация рельефа, биомы и шум |
| `Source/Rendering/` | Мешинг, визуализация, материалы и атласы |
| `Source/Gameplay/` | Игрок, коллизии, лучи и взаимодействие с блоками |
| `Source/Scenes/` | Игровые сцены и переходы |
| `Source/UI/` | Меню паузы и оформление |
| `Source/Persistence/` | Формат и чтение/запись сохранений |
| `Source/shaders/` | Исходники шейдеров, компилируемые при сборке |
| `Tests/` | Тесты doctest, запускаемые через CTest |

`AppDelegate` запускает приложение. `ChunkManager` координирует работу мира через `ChunkStore`, `ChunkStreamer`, `ChunkJobScheduler` и `ChunkRenderCache`.

## Документация

- [Архитектура менеджера чанков](Docs/ChunkManager.md)
- [Итоговая сверка архитектуры](Docs/Architecture-review.md)
- [Математика кубического мешинга](Docs/ChunkMeshBuilder.md)
- [Прежнее руководство по Axmol](Docs/README-legacy.md)
- [План рефакторинга](REFACTORING-PLAN.md)
