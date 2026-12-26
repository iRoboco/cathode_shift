# План внедрения функций из ветки `cathode_shift-dev`

Источник: папка-вложение `cathode_shift-dev` (снимок от 22.12.2026, без `.git`).
Цель: `dev` (26.12.2026, 116 коммитов, Axmol 2.11.3).

Приложенный снимок — не «следующая версия» текущей `dev`, а параллельная линия:
в нём нет `World/`, `Rendering/`, `Gameplay/`, `trace`-шейдера, занавеса загрузки,
углов камеры в сейве, но есть функции, которых в истории `dev` никогда не было
(`git log -- SelectionGlowNode` / `worlds.json` / `glow_*` — пусто). Ниже —
инвентарь этих функций и план их переноса в текущую архитектуру.

## 1. Сводка: что есть в приложенной ветке и нет в `dev`

| ID | Функция | Чем подтверждается | Размер | Риск |
|---|---|---|---|---|
| **F1** | Каталог миров `worlds.json`: профили мира, регионы, руды, материалы | `WorldConfig.h` (782 стр.), `Content/config/worlds.json` | L | средний |
| **F2** | Снег: блок `BLOCK_SNOW` и тайл `TILE_SNOW` | `ChunkManager.h:110`, `TextureFactory.h:52,163,303`, `ChunkMeshBuilder.h:128` | S | низкий |
| **F3** | `worldId` в сохранении + `createFromSave` поднимает нужный мир + `switchWorld` | `SaveGameService.cpp:28-101`, `GameScene.cpp:44-52,136-166,491` | M | средний |
| **F4** | UI выбора мира | **в аттаче отсутствует** — `switchWorld` и `WorldCatalog` ниоткуда не вызываются | M | низкий |
| **F5** | Свечение (bloom) контура блока под прицелом | `SelectionGlowNode.{h,cpp}`, `glow_mask/blur/add.*`, `highlight.frag` | M | высокий (стенсил/RT) |
| **F6** | Тесты миров и регионов | `Tests/worlds_region_test.cpp` (автономный стенд) | S | низкий |

Не новые функции (в `dev` уже есть, переносить не нужно):
- сглаживание подъёма на ступеньку (`_isSteppingUp`/`_stepUpVelocity`) — уже в `Gameplay/PlayerMotion.h`;
- пикселизация тайлов и AA в меню паузы — уже в `UI/PauseOverlay.cpp` (в аттаче лишь кэш значений и `flush()` по отпусканию слайдера);
- подводный оверлей, процедурный атлас, сиды текстур, частоты биомов меню (`0.4/0.2/0.4`, ячейка 64, blend 16) — уже в `Scenes/GameScene.cpp` и `Scenes/MainMenuScene.cpp`.

Не переносить (устарело, в `dev` уже переработано):
- монолитные `ChunkManager.{h,cpp}`, `VoxelRaycaster.{h,cpp}` (в `dev` — `ChunkStore/ChunkStreamer/ChunkJobScheduler`, `VoxelTargetVisuals`, `BlockInteractor`);
- `MainScene`, `MenuScene` (удалены в `dev`);
- `SplashScene`/`MainMenuScene`/`SceneManager` из аттача (в `dev` есть предпрогрев меню и занавес загрузки);
- `WeatherType`/`WeatherZone` — заготовка без рендера и логики (только данные + парсинг).

---

## 2. Карточки кандидатов

### F1. Каталог миров и регионы (ядро)

**Что даёт.** Мир описывается данными (`Content/config/worlds.json`): несколько
миров с собственными `seed`, точкой спавна, уровнем моря, набором геометрии
(Classic/Voronoi/Jelly + частоты), профилем рельефа (базовая высота, амплитуда,
частоты, октавы, бугорки, озёра), палитрой материалов (поверхность/подповерхность/
пороги шумов) и списком рудных жил (`OreRule`). Поверх этого — **макро-регионы**:
кольцо от спавна (`ring: rMin/rMax`) и/или широтная полоса (`latitude: zMin/zMax`)
с плавным `blend`; у региона свои рельеф, материалы, погода и множители геометрии.

**Как это работает (важно для переноса).**
- Высота колонки = Σ вес_i · `profileHeight`_i, т.е. смешиваются **высоты**, а не
  параметры шума (иначе смена частоты даёт обрыв). `worldcfg::WorldDef::sampleColumn`
  + `worldgen::columnHeight` — чистые функции позиции, потокобезопасны (вызываются
  из воркеров мешинга).
- Материалы берутся у доминирующего региона (блоки не блендятся).
- Модуляция геометрии регионом идёт через новый крючок `biome::IRegionModulator`
  (`BiomeConfig::regionModulator`), который вызывается в конце `biome::sample()` —
  поэтому её автоматически видят и мешер (`VoronoiMeshBuilder`), и прицел.
- Парсинг терпимый: значения клампятся, опечатки в именах блоков дают дефолт +
  предупреждение (`WorldCatalog::warnings()`), битый JSON → пустой каталог →
  аварийный `WorldDef` по умолчанию, повторяющий нынешнее поведение.

**Куда в текущей архитектуре.**
| Из аттача | В `dev` |
|---|---|
| `WorldConfig.h` (новый файл) | `Source/Generation/WorldConfig.h`; `#include "ChunkManager.h"` → `"VoxelData.h"` (BlockId/BLOCK_*/CHUNK_SIZE_Y) |
| `Biome.h` (+`IRegionModulator`, поле, вызов в `sample`) | `Source/Generation/Biome.h` — правка из 3 мест |
| `WorldGenerator.h` (`generate(chunk, world)`, `columnHeight`, `surfaceHeight`, `spawnHeight`, `defaultOres`) | `Source/Generation/WorldGenerator.h`; оставить перегрузку `generate(chunk)` (её используют 3 теста) |
| `Content/config/worlds.json` | новый каталог `Content/config/` |
| `GameScene.cpp:136-168` | `Scenes/GameScene.cpp::init` (+ `initWithWorldId`), порядок объявления: каталог **до** `ChunkManager` (лямбда генерации и `MeshJob::biomes` держат `WorldDef` по указателю) |
| `MainMenuScene` (в аттаче каталог загружен, но превью генерируется `generate(chunk)`) | `Scenes/MainMenuScene.cpp` — превью из активного мира, иначе фон меню разойдётся с игрой |

**Подшаги (можно резать).**
- F1.1 `WorldConfig.h` + `Biome.h` (типы, парсинг, веса регионов).
- F1.2 `WorldGenerator.h` (профиль, регионы, руды, `spawnHeight`) + перегрузка-совместимость.
- F1.3 `seaLevel` из конфига: `WorldGenConfig::seaLevel` (по умолчанию 38) →
  `isValidWorldSettings` (1..`CHUNK_SIZE_Y-2`) → `buildWaterMesh(..., seaLevel)`
  (`Rendering/ChunkMeshBuilder.{h,cpp}`, `ChunkVisuals.cpp:289`) → вместо
  `constexpr SEA_LEVEL` в `ChunkMeshBuilder.cpp:333` и `WorldGenerator.h:26`.
- F1.4 сцены: `WorldCatalog` + фолбэк + спавн по `world.spawnX/Z` и
  `worldgen::spawnHeight`.
- F1.5 тесты (см. F6).

**Замечания/подводные камни.**
- `MeshJob` копирует `biome::BiomeConfig` (с указателем на `WorldDef`) — время жизни
  `WorldDef` должно покрывать задачи; `switchWorld` делает полный teardown сцены.
- `MeshJob`/воркер не знает `WorldSettings` → для воды `seaLevel` прокидывать в
  `ChunkVisuals::createWaterNode(settings, …)` (там уже есть `WorldSettings`).
- `WorldGenConfig::voronoiTerrain` в `dev` и `biomes.enabled/forced` в аттаче —
  две разные ручки; решить, какая главная (рекомендуется оставить `voronoiTerrain`,
  а `forced` использовать только как отладочный режим).
- **Совместимость мира**: в `dev` сид рельефа жёстко 42 (`WorldGenerator.h:36`), в
  аттаче рельеф = `world.seed` (дефолт 1337/1337 в JSON). Т.е. с `worlds.json` из
  аттача существующий мир станет другим (плюс регионы «Центральные горы» r≤1000 и
  «Северные/Южные снега»). Решение — в разделе 3.
- Производительность: `columnHeight` = до `1 + kMaxRegions` профилей по 6+4 октавы
  на колонку; перед включением регионов измерить (бенчмарк есть в `Benchmarks/`).

### F2. Снег (`BLOCK_SNOW`, `TILE_SNOW`)

`BlockId 11` и слот атласа `TILE 11` сейчас свободны (`TextureFactory.h:290` —
`spare`), т.е. снег их занимает без конфликтов.

Правки: `World/VoxelData.h` (`BLOCK_SNOW = 11`), `Rendering/TextureFactory.h`
(`TILE_SNOW = 11` + `snow(u,v,seed)` из аттача + `case`), `Rendering/ChunkMeshBuilder.cpp`
(ветка `BLOCK_SNOW`: верх/бок), `WorldConfig` (`blockFromName("snow")` — придёт с F1).
Независим от F1, но нужен для снежных регионов из `worlds.json`. ~30 строк.

### F3. `worldId` в сохранении и выбор мира

В аттаче: `SaveGameService::readSavedWorldId()` читает только `worldId` из JSON до
создания сцены; `GameScene::createFromSave()` → `initWithWorldId(savedWorld)`; приоритет
мира: явный id (сейв) → `UserDefault("worlds.activeWorldId")` → `activeWorld` из JSON;
`GameScene::switchWorld(id)` пишет `UserDefault` и пересоздаёт сцену.

В `dev` сохранение уже версии 3 (`Persistence/SaveData.cpp`: позиция + углы + правки,
атомарная запись и `.bak` в `SaveFileStore`). Перенос:
- `SaveData.worldId` (строка) + версия 4; чтение 1..3 → пустой `worldId` (обратная
  совместимость, `Tests/save_data_tests.cpp` дополняется);
- `SaveGameService`/`SaveFileStore`: хелпер «прочитать только `worldId`» не ломая
  проверки валидности;
- `GameScene::createFromSave()`: прочитать `worldId` → `initWithWorldId`;
- `switchWorld(id)` — только если внедряется F4 (иначе это мёртвый API, как в аттаче).
- **Решение по правкам**: `WorldEdits` ключуется только координатами чанка. Если
  сейв от другого мира — правки применять нельзя (либо хранить `worldId` в записи
  или игнорировать `edits` при несовпадении мира).

### F4. UI выбора мира (новое, в аттаче нет)

`switchWorld`/`WorldCatalog::setActive` готовы, но экрана выбора нет. Минимум:
пункт «Новый мир» в `Scenes/MainMenuScene` (список `catalog.worlds()`, старт через
`initWithWorldId`), опционально — смена мира из паузы (пересоздание сцены с
предупреждением о несохранённых правках).

### F5. Свечение контура блока под прицелом

**Что даёт.** Вокруг блока под прицелом — пульсирующий ореол: маска силуэта куба в
RT 1/4 экрана → разделимый гауссов blur (H, V) → аддитивный композит с вырезанием
самого блока стенсилом; цвет — по типу блока (трава/камень/земля/прочее). Код:
`SelectionGlowNode.{h,cpp}` (программы `custom/glow_mask_vs/fs`, `glow_blur_vs/fs`,
`glow_add_vs/fs`, `highlight_vs/fs`), шейдеры `Source/shaders/glow_*` (6 файлов).

**Куда.** `Source/Gameplay/SelectionGlowNode.{h,cpp}` (в `dev` уже есть
`getLastHit()` у `VoxelRaycasterNode`, `VoxelHit`, `CameraFlag::USER1`), шейдеры в
`Source/shaders/` + 6 строк в `ax_target_compile_shaders` в `CMakeLists.txt`,
подключение в `Scenes/GameScene.cpp` после создания рейкастера и **до** подводного
оверлея. Цвета по блоку: в `dev` их раздаёт `VoxelTargetVisuals`, поэтому цвет
свечения ставить в `setOnHit` сцены либо отдавать из `VoxelTargetVisuals`.

**Риски.** В `REFACTORING-PLAN.md` уже висит «светящаяся точка контура не видна в
игре» (trace-визуал) — свечение и его стенсил-проходы нужно проверять глазами:
`nextCallbackCommand` + `setDepthStencilDesc(REPLACE/NOTEQUAL)` в 2.11.3, сброс
стенсила, поведение при ресайзе (`rebuildTargets`), 3 доп. прохода и 2 RT на кадр.
Шейдеры собираются `axslcc` — без переконфигурации CMake `loadProgram` вернёт
`nullptr` (в коде есть лог и отключение свечения — ок).

### F6. Тесты

`Tests/worlds_region_test.cpp` — автономный стенд со своим `main()`/`CHECK`,
рассчитанный на стаб `ChunkManager.h` рядом с заголовками. Портировать в doctest
одним файлом `Tests/world_config_tests.cpp` и добавить в таргет `chunk_data_tests`
(там уже есть include-пути `Source/Generation`, `Source/World`; `rapidjson` — из
`${_AX_ROOT}/3rdparty`). Покрытие из аттача (≈60 проверок): парсинг и предупреждения,
веса регионов (центр/кольцо/широта/перекрытие/сумма=1), модуляция `curvature/softness`,
непрерывность высоты на границе регионов, материалы/погода по регионам, генерация
(детерминизм, снег, озёра, `jelly_depths`), `surfaceHeight` == `generate()`,
`spawnHeight` над землёй, клампы (`seed > INT_MAX`, `seaLevel`, `octaves`, `blend`,
`subDepth`, лишние регионы), битый JSON, опечатка в `activeWorld`.
JSON для теста — из `Content/config/worlds.json` (задать путь через compile-definition
`CATHODE_SOURCE_DIR`) плюс inline-строки для негативных случаев.

---

## 3. Решения, которые нужно принять до старта

| # | Вопрос | Варианты | Рекомендация |
|---|---|---|---|
| R1 | Совместимость существующего мира | (а) принять новый мир из `worlds.json` (старые сейвы: позиция может оказаться в земле/в воздухе); (б) `overworld` = `seed 42`, без регионов, дефолтные материалы — байт-в-байт как сейчас, новые миры/регионы отдельными пресетами | **(б)**: сохранить старый мир как `classic`, а `overworld` из аттача добавить вторым |
| R2 | Правки при смене мира | (а) не применять `edits`, если `worldId` сейва ≠ активного мира; (б) хранить правки в разрезе мира | (а) — дешевле |
| R3 | Нужен ли UI выбора мира (F4) сейчас | да / позже / не нужен (миры переключать через `activeWorld` в JSON) | позже: сначала F1 |
| R4 | Судьба `trace`-визуала при включении F5 | оставить trace + добавить ореол / заменить на ореол | оставить оба, решить по скриншоту |
| R5 | Погода (`WeatherZone`) | переносить как заготовку данных / выкинуть | перенести как данные (в JSON уже есть), рендера не делать |

## 4. Предлагаемый порядок

1. **Этап 1 (независимые мелочи):** F2 (снег) → F6-часть по снегу. Сборка + CTest.
2. **Этап 2 (ядро):** F1.1 → F1.3 → F1.2 → F1.4, затем порт F6. Сборка, CTest
   (все 16 существующих наборов + новые), ручной прогон: спавн, граница регионов,
   озёра, снег, `jelly_depths`, повторное сохранение/загрузка.
3. **Этап 3 (по выбору):** F3 (`worldId` в сейве, v4) → F4 (UI) → F5 (свечение).

## 5. Проверка (для каждого этапа)

- Конфигурация/сборка: `axmol build -p win32` (Hub: `windows-x64/Debug`, движок
  `D:\Projects\axmol-2.11.3`), таргет `cathode_shift` и `chunk_data_tests`.
- Тесты: `ctest --test-dir build -C Debug --output-on-failure` (набор `chunk_data`).
- F1/F2/F5 — ручной прогон в игре (регионы и швы видны только в движении; свечение и
  стенсил — только визуально; F1 дополнительно — замер времени генерации чанка).

## 6. Список для выбора

Отметить нужное и передать в работу:

- [ ] **F1** — каталог миров, регионы, руды, материалы (+ F1.3 `seaLevel`, F1.4 сцены)
- [ ] **F2** — снег (`BLOCK_SNOW`, `TILE_SNOW`)
- [ ] **F3** — `worldId` в сохранении (v4) + `createFromSave`/`switchWorld`
- [ ] **F4** — UI выбора мира (новая разработка)
- [ ] **F5** — свечение контура блока (SelectionGlowNode + 6 шейдеров)
- [ ] **F6** — тесты миров/регионов в doctest
- [ ] R1…R5 — ответы по решениям раздела 3
