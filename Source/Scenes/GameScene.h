#pragma once
#include "axmol.h"
#include "ChunkManager.h"
#include "Gameplay/FirstPersonController.h"
#include "WorldConfig.h"
#include "VoxelRaycaster.h"
#include <memory>
#include <string>

class PauseOverlay;
class SelectionGlowNode;

/**
@brief Основная игровая сцена (Gameplay Scene)
Архитектурные принципы (Steam-ready):
- Инкапсуляция всех игровых систем внутри Scene.
- Безопасный lifecycle: init -> update -> pause/resume -> destructor.
- Разделение графа сцены: камера, игрок, чанки, будущий HUD/UI.
- Потокобезопасная интеграция через коллбеки и lazy-инициализацию.
*/
class GameScene : public ax::Scene
{
public:
    static ax::Scene* create();

    /// @brief Создаёт игровую сцену и применяет к ней данные из файла сохранения.
    /// @return Готовая сцена (если сейв отсутствует/повреждён — мир со спавном по умолчанию).
    static GameScene* createFromSave();

    bool init() override;

    /// @brief Инициализация с явным выбором мира (id из Content/config/worlds.json).
    /// Пустая строка — выбор по умолчанию: последний выбор игрока (UserDefault)
    /// → activeWorld из JSON → аварийный мир classic.
    bool initWithWorldId(const std::string& worldId);

    // Деструктор для корректного shutdown() ChunkManager
    // Вызывается только при полном уничтожении сцены (replaceScene, quit),
    // но НЕ при сворачивании приложения.
    ~GameScene() override;

    // Установка внешней ссылки на нод игрока (для HUD, инвентаря, сетевых систем)
    void setPlayerNode(ax::Node* player) { _playerNode = player; }
    ax::Vec3 getPlayerPosition() const;
    /// @brief Собирает состояние сцены и записывает сохранение.
    bool saveProgress() const;


    /// @brief Телепортирует игрока в указанную позицию (используется загрузкой сохранения).
    void setPlayerPosition(const ax::Vec3& pos);

    // === Система миров (Content/config/worlds.json) ===
    /// @brief id активного мира (пишется в файл сохранения).
    const std::string& getWorldId() const { return _worldId; }
    /// @brief Каталог всех миров из конфига (для UI выбора мира).
    const worldcfg::WorldCatalog& getWorldCatalog() const { return _worldCatalog; }
    /// @brief Активный мир (принадлежит каталогу или фолбэку сцены).
    const worldcfg::WorldDef* getActiveWorld() const { return _world; }

    /// @brief Переключает активный мир: запоминает выбор и пересоздаёт сцену
    /// (полный teardown чанк-менеджера, затем подъём нового мира с его сидом,
    /// профилем террейна и регионами). Возвращает false, если id неизвестен.
    bool switchWorld(const std::string& worldId);

    // === Пауза (оверлей поверх живой сцены) ===
    void pauseGame();                       ///< Показать меню паузы, заморозить ввод игрока
    void resumeGame();                      ///< Скрыть меню паузы, вернуть управление
    bool isPaused() const { return _paused; }

    /// @brief Переключает pixel-art AA шейдер вживую и сохраняет настройку (вызывается из паузы).
    void setPixelArtAA(bool enabled);

    /// @brief Вкл/выкл пикселизацию тайлов («занижение» разрешения атласа) вживую + сохранение
    /// (клавиша P, чекбокс в меню паузы). Uniform-only — меши не перестраиваются.
    void setTilePixelate(bool enabled);

    /// @brief Задаёт «разрешение» тайла при пикселизации (ячеек на сторону) вживую + сохранение.
    void setTilePixelRes(float px);

protected:
    // Axmol вызывает эти методы при сворачивании/разворачивании окна
    void onEnter() override;
    void onExit() override;

private:
    /// @brief Применяет сохранение до начала загрузки чанков.
    bool loadProgress();

    void update(float dt) override;
    /// @brief Плавно снимает занавес первичной загрузки, когда мир вокруг игрока готов.
    void updateRevealCurtain(float dt);
    // Обработчик клавиатуры для перезапуска уровня
    void onKeyPressed(ax::EventKeyboard::KeyCode keyCode, ax::Event* event);

    // === Система миров ===
    // ВАЖНО: порядок объявления имеет значение. Чанк-менеджер объявлен ПОСЛЕ каталога,
    // значит разрушается ПЕРВЫМ — его shutdown() останавливает воркеры до уничтожения
    // WorldDef, на который ссылаются лямбда генерации и снимки мешинга.
    worldcfg::WorldCatalog _worldCatalog;                ///< Каталог миров из Content/config/worlds.json
    std::unique_ptr<worldcfg::WorldDef> _fallbackWorld;  ///< Аварийный мир classic, если конфиг не загрузился
    const worldcfg::WorldDef* _world = nullptr;          ///< Активный мир (не владеем)
    std::string _worldId;                                ///< id активного мира (для сейва)

    // Ядро генерации мира
    ChunkManager _chunkMgr;
    // Управление камерой и физикой
    FirstPersonController* _playerController = nullptr;
    ax::Camera* _mainCamera                  = nullptr;
    // Абстрактная ссылка для внешних систем (UI, звук, сеть)
    ax::Node* _playerNode          = nullptr;
    VoxelRaycasterNode* _raycaster = nullptr;
    SelectionGlowNode* _selectionGlow = nullptr;  ///< Стенсил-свечение (ореол) выбранного блока
    float _animTime                  = 0.0f;  ///< Общие часы анимации (волны воды, дрожание желе)
    std::vector<ax::Node*> _waterNodes;     ///< Кэш активных водных нодов для анимации
    std::vector<ax::Node*> _terrainNodes;   ///< Кэш нодов террейна (дрожание желе: u_time в voronoi_terrain)
    bool _cameraUnderwater = false;         ///< Флаг: камера погружена в воду

    /// @brief Полноэкранный 2D-оверлей для имитации подводного освещения.
    /// Рендерится поверх 3D-сцены default-камерой (depth=0 > 3D-камеры depth=-1).
    /// setColor/setOpacity на LayerColor безопасны — это чистый 2D DrawNode без Z-буфера.
    ax::LayerColor* _underwaterOverlay = nullptr;

    /// @brief Плавный коэффициент перехода [0.0=над водой, 1.0=под водой]
    float _underwaterBlend = 0.0f;

    // === Занавес первичной загрузки мира ===
    // Пока чанки вокруг игрока генерируются и собираются их меши, сцена закрыта
    // непрозрачным слоем: игрок не видит ни поштучного появления террейна, ни
    // торцевых «стенок» на границах ещё не загруженных соседей. Слой растворяется,
    // когда видимая область собрана целиком (ChunkManager::isViewReady()).
    ax::LayerColor* _revealCurtain = nullptr;  ///< Затемняющий слой поверх 3D-сцены (z=200)
    bool _revealStarted            = false;    ///< Мир готов → занавес начал растворяться
    float _revealElapsed           = 0.0f;     ///< Время с начала растворения, сек

    // === Состояние паузы ===
    bool _paused                = false;    ///< На паузе ли игра (ввод заморожен, меню видимо)
    PauseOverlay* _pauseOverlay = nullptr;  ///< Активный оверлей паузы (nullptr вне паузы)
};
