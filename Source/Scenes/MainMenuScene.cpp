#include "MainMenuScene.h"
#include "SceneManager.h"
#include "SaveGameService.h"
#include "UiTheme.h"
#include "PerlinNoise.hpp"
#include "WorldGenerator.h"

#include <cmath>
#include <algorithm>
#include <thread>

using namespace ax;
USING_NS_AX_EXT;

namespace
{
/// @brief FOURCC-идентификатор render loop меню в ImGuiPresenter (начинается с '#').
constexpr std::string_view kMenuLoopId = "#menu";

/// @name Ключи пользовательских настроек (UserDefault) — общие с GameScene.
/// @{
constexpr const char* kKeyRenderDistance = "settings.renderDistance";
constexpr const char* kKeyMouseSens      = "settings.mouseSensitivity";
constexpr const char* kKeyPixelArtAA     = "settings.pixelArtAA";
constexpr const char* kKeyTilePixelate   = "settings.tilePixelate";
constexpr const char* kKeyTilePixelRes   = "settings.tilePixelRes";
/// @}

/// @brief id мира для «Новой игры» (UserDefault) — общий ключ с GameScene.
constexpr const char* kKeyActiveWorld = "worlds.activeWorldId";

/// @brief Длительность растворения занавеса, скрывающего сборку мира (сек).
constexpr float kRevealDuration = 0.8f;
}  // namespace

// =========================================================================
//  Фабрика / Lifecycle
// =========================================================================
MainMenuScene* MainMenuScene::create()
{
    auto* scene = new (std::nothrow) MainMenuScene();
    if (scene && scene->init())
    {
        scene->autorelease();
        return scene;
    }
    AX_SAFE_DELETE(scene);
    return nullptr;
}

bool MainMenuScene::init()
{
    if (!Scene::init())
        return false;

    setupPreviewWorld();

    // Запускаем игровой цикл для облёта камеры и обновления чанков фона.
    scheduleUpdate();

    return true;
}

MainMenuScene::~MainMenuScene()
{
    // Полная остановка только при реальном уничтожении сцены.
    _chunkMgr.shutdown();
}

void MainMenuScene::onEnter()
{
    Scene::onEnter();

    // Глобальная (идемпотентная) инициализация ImGui + регистрация render loop меню.
    ui_theme::setup();
    ImGuiPresenter::getInstance()->addRenderLoop(kMenuLoopId, AX_CALLBACK_0(MainMenuScene::onDrawMenu, this), this);

    _chunkMgr.resume();
}

void MainMenuScene::onExit()
{
    // Снимаем render loop, иначе ImGuiPresenter будет звать метод уничтоженной сцены.
    ImGuiPresenter::getInstance()->removeRenderLoop(kMenuLoopId);

    _chunkMgr.pause();
    Scene::onExit();
}

// =========================================================================
//  3D-превью мира
// =========================================================================
void MainMenuScene::setupPreviewWorld()
{
    auto glView  = Director::getInstance()->getGLView();
    float w      = glView->getFrameSize().width;
    float h      = glView->getFrameSize().height;
    float aspect = (h > 0.0f) ? (w / h) : 16.0f / 9.0f;

    // Перспективная камера с флагом USER1 рендерит только 3D-ноды и идёт ПЕРЕД 2D
    // (depth = -1), чтобы меню ImGui рисовалось поверх мира.
    _orbitCamera = Camera::createPerspective(55.0f, aspect, 0.1f, 1000.0f);
    AX_ASSERT(_orbitCamera && "Failed to create orbit camera");
    _orbitCamera->setCameraFlag(CameraFlag::USER1);
    _orbitCamera->setDepth(-1);
    _orbitCamera->setPosition3D({_worldCenter.x + std::cos(_orbitAngle) * _orbitRadius,
                                   _orbitHeight,
                                   _worldCenter.z + std::sin(_orbitAngle) * _orbitRadius});
    _orbitCamera->lookAt(_worldCenter, Vec3::UNIT_Y);
    addChild(_orbitCamera);

    // Небо для глубины и красоты превью.
    auto textureCube = TextureCube::create("envmap_miramar/miramar_lf.tga", "envmap_miramar/miramar_rt.tga",
                                           "envmap_miramar/miramar_up.tga", "envmap_miramar/miramar_dn.tga",
                                           "envmap_miramar/miramar_ft.tga", "envmap_miramar/miramar_bk.tga");
    if (textureCube)
    {
        auto skyBox = Skybox::create();
        skyBox->setTexture(textureCube);
        skyBox->setCameraMask(static_cast<unsigned short>(CameraFlag::USER1));
        addChild(skyBox);
    }

    setupChunkManager();

    // Занавес первичной загрузки. Пока чанки генерируются и собираются их меши,
    // превью закрыто: игрок не видит ни поштучного появления террейна, ни торцевых
    // «стенок» на границах ещё не загруженных соседей. Растворяется в updateRevealCurtain().
    const Size visibleSize = Director::getInstance()->getVisibleSize();
    _revealCurtain = LayerColor::create(Color4B(6, 9, 16, 255), visibleSize.width, visibleSize.height);
    _revealCurtain->setLocalZOrder(1000);  // выше любых 3D-нодов превью
    addChild(_revealCurtain);
}

void MainMenuScene::setupChunkManager()
{
    // Конфигурация: увеличенный preview для впечатляющего фона меню.
    ChunkManager::Config cfg;
    cfg.streaming.renderDistance         = 10;  // x2 от предыдущего 5 → диаметр 21 чанк
    // Первичная сборка превью скрыта занавесом, поэтому кадровые лимиты не нужно экономить:
    // мир собирается параллельно на всех ядрах и открывается уже целиком.
    cfg.streaming.workerThreadCount        = std::max(2u, std::thread::hardware_concurrency() > 2u
                                                               ? std::thread::hardware_concurrency() - 1u
                                                               : 2u);
    cfg.streaming.maxGenerationsPerFrame   = 6;
    // Меши собираются под занавесом, поэтому можно не экономить кадры на первичной сборке.
    cfg.streaming.maxDirtyRebuildsPerFrame = 6;
    cfg.streaming.maxMeshAppliesPerFrame   = 8;
    cfg.streaming.unloadMargin           = 1;

    cfg.render.textureFilter          = TextureFilterMode::NEAREST_MIPMAP_LINEAR;
    // Antialiased-pixel-art шейдер: атлас грузится с LINEAR_MIPMAP_LINEAR,
    // textureFilter выше остаётся фолбэком, если выключить pixelArtAA.
    // Значение берём из настроек (общее с игрой), по умолчанию включено.
    cfg.render.pixelArtAA             = UserDefault::getInstance()->getBoolForKey(kKeyPixelArtAA, true);
    // Пикселизация тайлов — общая с игрой настройка (uniform на лету), чтобы
    // превью в меню совпадало с тем, что увидит игрок в мире.
    cfg.render.pixelateTiles          = UserDefault::getInstance()->getBoolForKey(kKeyTilePixelate, false);
    cfg.render.tilePixelRes           = std::clamp(UserDefault::getInstance()->getFloatForKey(kKeyTilePixelRes, 32.0f), 4.0f, 128.0f);

    // === Мир превью — пресет classic (как было до WorldConfig) ===
    {
        const std::string worldsJson = ax::FileUtils::getInstance()->getStringFromFile("config/worlds.json");
        if (worldsJson.empty() || !_worldCatalog.loadFromString(worldsJson))
            AXLOGW("MainMenuScene: config/worlds.json не загружен — превью мира classic");
        _world = _worldCatalog.byId("classic");
        if (!_world)
        {
            _fallbackWorld = std::make_unique<worldcfg::WorldDef>(worldcfg::classicWorldDef());
            _world         = _fallbackWorld.get();
        }
    }

    // Мир для «Новой игры»: последний выбор игрока (UserDefault) → activeWorld из JSON
    // → classic. Превью выше всегда показывает classic и от выбора не зависит.
    {
        auto* ud                     = UserDefault::getInstance();
        const std::string lastWorld = std::string(ud->getStringForKey(kKeyActiveWorld, ""));
        _selectedWorldId             = _worldCatalog.byId(lastWorld) ? lastWorld : _worldCatalog.activeId();
        if (_selectedWorldId.empty())
            _selectedWorldId = "classic";
    }
    cfg.world.biomes   = _world->biomes;
    cfg.world.seaLevel = _world->seaLevel;
    _chunkMgr.init(cfg);

    // Генерация в фоновом потоке: общий генератор мира по профилю classic.
    const worldcfg::WorldDef* world = _world;
    _chunkMgr.setOnGenerate([world](ChunkData& chunk) { worldgen::generate(chunk, *world); });

    // Визуализация в главном потоке: маска USER1, добавление в граф сцены.
    // Водный нод помечен WATER_NODE_TAG в buildWaterVisualNode — различаем по тегу.
    _chunkMgr.setOnVisualize([this](Node* node, const ChunkKey&) {
        if (!node)
            return;
        node->setCameraMask(static_cast<unsigned short>(CameraFlag::USER1));
        addChild(node);
        if (node->getTag() != WATER_NODE_TAG)
            _terrainNodes.push_back(node);  // террейн: покадровый u_time для дрожания желе
    });

    // Выгрузка в главном потоке: безопасное удаление нода.
    _chunkMgr.setOnUnload([this](Node* node, const ChunkKey&) {
        if (node)
            node->removeFromParentAndCleanup(true);
        _terrainNodes.erase(std::remove(_terrainNodes.begin(), _terrainNodes.end(), node), _terrainNodes.end());
    });

    // === Колбеки водных нодов для анимации ===
    _chunkMgr.setOnWaterNodeCreated([this](Node* node) {
        _waterNodes.push_back(node);
    });

    _chunkMgr.setOnWaterNodeDestroyed([this](Node* node) {
        _waterNodes.erase(std::remove(_waterNodes.begin(), _waterNodes.end(), node), _waterNodes.end());
    });

    // Чанки начинают грузиться немедленно вокруг центра превью.
    _chunkMgr.forceUpdate();
}

// =========================================================================
//  Игровой цикл — облёт камеры + обновление чанков
// =========================================================================
void MainMenuScene::prewarm(float dt)
{
    // Сцена ещё не показана (её держит заставка): работает только конвейер чанков.
    // Если сцена уже запущена, её ведёт обычный update().
    if (isRunning())
        return;

    const float frameDt = std::clamp(dt, 0.0f, 0.1f);
    _animTime += frameDt;
    _chunkMgr.update(_worldCenter);
    updateRevealCurtain(frameDt);
}

void MainMenuScene::update(float dt)
{
    // Прогрев до показа идёт через prewarm(): пока сцена не запущена, полный кадр
    // (камера, uniform'ы воды/желе) ей не нужен.
    if (!isRunning())
        return;

    // Параметрическое движение по окружности: x = cx + R·cos(θ), z = cz + R·sin(θ).
    // Высота фиксирована → стабильный вид «с птичьего полёта».
    // После сворачивания или долгого кадра не прокручиваем превью скачком.
    const float frameDt = std::clamp(dt, 0.0f, 0.1f);
    _orbitAngle = std::fmod(_orbitAngle + _orbitSpeed * frameDt, 2.0f * 3.14159265f);
    const float camX = _worldCenter.x + std::cos(_orbitAngle) * _orbitRadius;
    const float camZ = _worldCenter.z + std::sin(_orbitAngle) * _orbitRadius;

    if (_orbitCamera)
    {
        _orbitCamera->setPosition3D({camX, _orbitHeight, camZ});
        _orbitCamera->lookAt(_worldCenter, Vec3::UNIT_Y);
    }

    // === Анимация воды и желе ===
    _animTime += frameDt;

    // Базовая opacity воды (надводный режим, как в GameScene)
    uint8_t waterOpacity = static_cast<uint8_t>(165u + std::clamp(
        static_cast<int>(std::sin(_animTime * 2.0f) * 12.0f), 0, 35));

    const ax::Vec3 camWorld = _orbitCamera ? _orbitCamera->getPosition3D() : ax::Vec3::ZERO;

    // Пикселизация тайлов: uniform-only (0 = выкл), переключается на лету —
    // общий переключатель для террейна и воды (и общий с игрой ключ настройки).
    const float tilePx = _chunkMgr.isTilePixelate() ? _chunkMgr.getTilePixelRes() : 0.0f;

    for (auto* node : _waterNodes)
    {
        if (!node)
            continue;

        // Явно выставляем opacity каждый кадр — без этого u_color.a
        // в шейдере может быть нулевым, и вода становится прозрачной.
        node->setOpacity(waterOpacity);

        auto* mr = static_cast<ax::MeshRenderer*>(node);
        if (auto* ps = mr->getProgramState())
        {
            auto locTime = ps->getUniformLocation("u_time");
            auto locCam  = ps->getUniformLocation("u_camWorld");
            ps->setUniform(locTime, &_animTime, sizeof(float));
            ps->setUniform(locCam, &camWorld, sizeof(ax::Vec3));

            // Расширяем fogEnd (по умолчанию = renderDist*CHUNK_SIZE = 160),
            // чтобы вода не исчезала в пределах видимой области превью.
            // Камера на орбите R=78, мир расходится на 160 блоков от центра →
            // макс. дистанция до дальней воды ≈ 240. Берём с запасом.
            float fogEnd   = 400.0f;
            float fogStart = fogEnd * 0.55f;
            auto locFogSt  = ps->getUniformLocation("u_fogStart");
            auto locFogEnd = ps->getUniformLocation("u_fogEnd");
            ps->setUniform(locFogSt, &fogStart, sizeof(float));
            ps->setUniform(locFogEnd, &fogEnd, sizeof(float));

            // Пикселизация тайлов — общий с террейном переключатель (uniform на лету).
            auto locPx = ps->getUniformLocation("u_tilePx");
            if (locPx)
                ps->setUniform(locPx, &tilePx, sizeof(float));
        }
    }

    // === Дрожание желе: те же часы анимации уходят в шейдер террейна ===
    // u_camWorld нужен фрагментнику для френеля желе-шиммера.
    for (auto* node : _terrainNodes)
    {
        if (!node)
            continue;
        auto* mr = static_cast<ax::MeshRenderer*>(node);
        if (auto* ps = mr->getProgramState())
        {
            // У шейдеров без u_time (terrain_vs, встроенный UNLIT) — пропускаем.
            auto locTime = ps->getUniformLocation("u_time");
            if (locTime)
                ps->setUniform(locTime, &_animTime, sizeof(float));
            auto locCam = ps->getUniformLocation("u_camWorld");
            if (locCam)
                ps->setUniform(locCam, &camWorld, sizeof(ax::Vec3));
            auto locPx = ps->getUniformLocation("u_tilePx");
            if (locPx)
                ps->setUniform(locPx, &tilePx, sizeof(float));
        }
    }

    // Фиксированный центр: ChunkManager держит загруженной область вокруг превью.
    _chunkMgr.update(_worldCenter);

    // Занавес снимается только после того, как мир собран целиком.
    updateRevealCurtain(frameDt);

}

// =========================================================================
//  Занавес первичной загрузки
// =========================================================================
void MainMenuScene::updateRevealCurtain(float dt)
{
    if (!_revealCurtain)
        return;

    if (!_revealStarted)
    {
        // Ждём полной готовности видимой области: пока она не готова, небо и чанки
        // не показываем — иначе в кадр попадают «стенки» и обрывки будущего мира.
        if (!_chunkMgr.isViewReady(_worldCenter))
            return;
        _revealStarted = true;
        _revealElapsed = 0.0f;
    }

    _revealElapsed += dt;
    const float t = std::clamp(_revealElapsed / kRevealDuration, 0.0f, 1.0f);
    _revealCurtain->setOpacity(static_cast<uint8_t>((1.0f - t) * 255.0f));

    if (t >= 1.0f)
    {
        _revealCurtain->removeFromParentAndCleanup(true);
        _revealCurtain = nullptr;
    }
}

// =========================================================================
//  ImGui — главное меню
// =========================================================================
void MainMenuScene::onDrawMenu()
{
    if (_showSettings)
    {
        onDrawSettings();
        return;
    }

    const ImVec2 screen = ImGui::GetIO().DisplaySize;

    ImGui::SetNextWindowPos(ImVec2(screen.x * 0.5f, screen.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(380.0f, 0.0f), ImGuiCond_Always);

    constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                       ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize |
                                       ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::Begin("##mainmenu", nullptr, flags);

    // Заголовок крупным кеглем (динамический размер шрифта ImGui 1.92).
    ImGui::PushFont(nullptr, 46.0f);
    ImGui::PushStyleColor(ImGuiCol_Text, ui_theme::kAccentHover);
    ui_theme::textCentered("CATHODE SHIFT");
    ImGui::PopStyleColor();
    ImGui::PopFont();

    ImGui::Dummy(ImVec2(0.0f, 22.0f));

    ImGui::PushFont(nullptr, 22.0f);

    // --- Выбор мира для новой игры (список миров из Content/config/worlds.json) ---
    if (!_worldCatalog.worlds().empty())
    {
        ImGui::PushFont(nullptr, 18.0f);
        ui_theme::textCentered("Мир для новой игры");
        ImGui::PopFont();
        for (const auto& w : _worldCatalog.worlds())
        {
            const bool selected = (w->id == _selectedWorldId);
            if (ImGui::RadioButton(w->name.c_str(), selected))
                _selectedWorldId = w->id;
        }
        ImGui::Dummy(ImVec2(0.0f, 10.0f));
    }

    if (ui_theme::menuButton("Новая игра"))
    {
        // Выбранный мир запоминается: GameScene::initWithWorldId("") берёт его
        // из UserDefault (приоритет после worldId из сейва).
        auto* ud = UserDefault::getInstance();
        ud->setStringForKey(kKeyActiveWorld, _selectedWorldId);
        ud->flush();
        SceneManager::startNewGame();
    }

    // «Продолжить» доступно только при наличии сохранения.
    const bool hasSave = SaveGameService::hasSave();
    ImGui::BeginDisabled(!hasSave);
    if (ui_theme::menuButton("Продолжить"))
        SceneManager::loadGame();
    ImGui::EndDisabled();

    if (ui_theme::menuButton("Настройки"))
        _showSettings = true;

    if (ui_theme::menuButton("Выход"))
        SceneManager::exitGame();
    ImGui::PopFont();

    ImGui::End();
}

// =========================================================================
//  ImGui — настройки
// =========================================================================
void MainMenuScene::onDrawSettings()
{
    auto* ud = UserDefault::getInstance();

    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(screen.x * 0.5f, screen.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(440.0f, 0.0f), ImGuiCond_Always);

    constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                       ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize |
                                       ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::Begin("##settings", nullptr, flags);

    ImGui::PushFont(nullptr, 34.0f);
    ui_theme::textCentered("Настройки");
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0.0f, 16.0f));

    // Дальность прорисовки (в чанках) — читается GameScene при старте новой игры.
    int renderDistance = ud->getIntegerForKey(kKeyRenderDistance, 10);
    if (ImGui::SliderInt("Дальность прорисовки", &renderDistance, 4, 32))
        ud->setIntegerForKey(kKeyRenderDistance, std::clamp(renderDistance, 4, 32));

    // Чувствительность мыши (градусы/пиксель).
    float mouseSens = ud->getFloatForKey(kKeyMouseSens, 0.1f);
    if (ImGui::SliderFloat("Чувствительность мыши", &mouseSens, 0.02f, 0.40f, "%.3f"))
        ud->setFloatForKey(kKeyMouseSens, std::clamp(mouseSens, 0.02f, 0.40f));

    // Сглаживание пикселей (pixel-art AA) — применяется к превью сразу.
    bool pixelAA = ud->getBoolForKey(kKeyPixelArtAA, true);
    if (ImGui::Checkbox("Сглаживание пикселей (AA)", &pixelAA))
    {
        ud->setBoolForKey(kKeyPixelArtAA, pixelAA);
        _chunkMgr.setPixelArtAA(pixelAA);  // живое применение к фону меню
    }

    // Пикселизация тайлов (ретро-режим) — uniform-only, применяется к превью сразу.
    bool tilePxOn = ud->getBoolForKey(kKeyTilePixelate, false);
    if (ImGui::Checkbox("Пикселизация тайлов (ретро)", &tilePxOn))
    {
        ud->setBoolForKey(kKeyTilePixelate, tilePxOn);
        _chunkMgr.setTilePixelate(tilePxOn);  // живое применение к фону меню
    }
    if (tilePxOn)
    {
        int res = static_cast<int>(ud->getFloatForKey(kKeyTilePixelRes, 32.0f));
        if (ImGui::SliderInt("Разрешение тайлов", &res, 8, 64))
        {
            ud->setFloatForKey(kKeyTilePixelRes, static_cast<float>(res));
            _chunkMgr.setTilePixelRes(static_cast<float>(res));
        }
    }

    ImGui::Dummy(ImVec2(0.0f, 18.0f));

    ImGui::PushFont(nullptr, 22.0f);
    if (ui_theme::menuButton("Назад"))
    {
        ud->flush();  // фиксируем изменения на диск
        _showSettings = false;
    }
    ImGui::PopFont();

    ImGui::End();
}
