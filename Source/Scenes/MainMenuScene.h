/**
 * @file MainMenuScene.h
 * @brief Главное меню с живым 3D-превью воксельного мира на фоне.
 *
 * Архитектура:
 * - Переиспользует ChunkManager для асинхронной генерации и отрисовки фонового мира.
 * - Орбитальная камера совершает плавный кинематографичный облёт ландшафта.
 * - Поверх 3D рисуется минималистичное меню на встроенном в Axmol Dear ImGui
 *   (render loop регистрируется в ImGuiPresenter на время жизни сцены).
 * - Lifecycle: pause/resume чанков при сворачивании, shutdown при уничтожении.
 *
 * @note Меню и настройки рисуются в onDrawMenu()/onDrawSettings(); навигация и выходы
 *       делегируются SceneManager — сама сцена не вызывает replaceScene напрямую.
 */
#pragma once

#include "axmol.h"
#include "ChunkManager.h"
#include "WorldConfig.h"
#include <memory>
#include <string>

class MainMenuScene : public ax::Scene
{
public:
    static MainMenuScene* create();
    bool init() override;
    ~MainMenuScene() override;

    /// @brief Готово ли 3D-превью целиком: мир собран и показан без «стенок» и обрывков.
    /// @note Используется заставкой: она держится, пока превью не станет готовым.
    bool isWorldReady() const { return _chunkMgr.isViewReady(_worldCenter); }

    /// @brief Прогрев сцены до её показа: крутит только стриминг чанков и занавес.
    /// @details Заставка создаёт меню заранее и тикает этот метод, пока сама на экране,
    ///          чтобы к переходу мир превью был уже собран (ChunkManager::isViewReady()).
    void prewarm(float dt);

protected:
    void onEnter() override;
    void onExit() override;

private:
    void update(float dt) override;

    // === Настройка подсистем ===
    /// @brief Мир превью — всегда пресет classic (тот же мир, что был в меню до
    /// появления worlds.json), независимо от выбранного для игры мира.
    void setupPreviewWorld();                       ///< Камера, небо, ChunkManager для фона
    void setupChunkManager();                       ///< Конфиг и коллбеки менеджера чанков
    void updateRevealCurtain(float dt);             ///< Плавно открывает превью, когда мир собран целиком

    // === ImGui render loops ===
    void onDrawMenu();      ///< Основное меню (Новая игра / Продолжить / Настройки / Выход)
    void onDrawSettings();  ///< Панель настроек (дальность прорисовки, чувствительность мыши)

    // === 3D-превью ===
    // Каталог миров объявлен ДО чанк-менеджера: разрушается позже него, а shutdown()
    // в деструкторе гарантированно останавливает воркеры до уничтожения WorldDef,
    // на который ссылается лямбда генерации и снимки мешинга.
    worldcfg::WorldCatalog _worldCatalog;                ///< Миры из Content/config/worlds.json
    std::unique_ptr<worldcfg::WorldDef> _fallbackWorld;  ///< Аварийный classic, если конфиг не загружен
    const worldcfg::WorldDef* _world = nullptr;          ///< Мир превью (не владеем)
    std::string _selectedWorldId;                        ///< Мир для «Новой игры» (выбор из меню)
    ChunkManager _chunkMgr;

    // === Занавес первичной загрузки ===
    // Пока мир генерируется, превью закрыто непрозрачным слоем: игрок не видит ни
    // поштучного появления чанков, ни торцевых «стенок» на их границах. Слой
    // растворяется, когда вокруг центра превью готовы все чанки радиуса видимости.
    ax::LayerColor* _revealCurtain = nullptr;  ///< Затемняющий слой поверх 3D-превью (z=1000)
    bool _revealStarted            = false;    ///< Мир готов → занавес начал растворяться
    float _revealElapsed           = 0.0f;     ///< Время с начала растворения, сек
    ax::Camera* _orbitCamera = nullptr;
    ax::Vec3 _worldCenter{8.0f, 34.0f, 8.0f};  ///< Точка, вокруг которой облётывает камера

    // === Параметры орбиты ===
    float _orbitAngle  = 3.5f;    ///< Текущий угол облёта (рад) — 160°, CCW на 110° от -Z
    float _orbitRadius = 78.0f;   ///< Горизонтальный радиус орбиты
    float _orbitHeight = 75.0f;   ///< Высота камеры (вид сверху-сбоку)
    float _orbitSpeed  = 0.12f;   ///< Угловая скорость (рад/сек)

    // === Анимация воды и желе ===
    float _animTime = 0.0f;                 ///< Общие часы анимации (волны воды, дрожание желе)
    std::vector<ax::Node*> _waterNodes;     ///< Кэш водных нодов для обновления uniform'ов
    std::vector<ax::Node*> _terrainNodes;   ///< Кэш нодов террейна (дрожание желе: u_time)

    // === Состояние UI ===
    bool _showSettings = false;   ///< Открыта ли панель настроек вместо главного меню
};
