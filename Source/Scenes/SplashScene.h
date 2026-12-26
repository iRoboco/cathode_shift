/**
 * @file SplashScene.h
 * @brief Стартовая заставка: брендинг + загрузка мира для 3D-превью главного меню.
 *
 * Заставка держится, пока в фоне собирается превью-мир: MainMenuScene создаётся сразу,
 * её ChunkManager генерирует чанки и меши, но в граф сцены меню попадает только при
 * переходе. Игрок поэтому не видит ни поштучного появления чанков, ни торцевых «стенок»
 * на их границах, а меню открывается с уже собранным миром.
 *
 * Собственных тяжёлых систем у сцены нет: окно появляется мгновенно.
 */
#pragma once

#include "axmol.h"

class MainMenuScene;

class SplashScene : public ax::Scene
{
public:
    static ax::Scene* create();
    bool init() override;
    ~SplashScene() override;

private:
    void update(float dt) override;

    /// @brief Завершает заставку: гасит логотип и переключает сцену на меню.
    void proceed();
    /// @brief Непосредственный переход на заранее созданное главное меню.
    void openMainMenu();

    static constexpr float kMinSplashTime = 2.1f;   ///< Минимальная длительность заставки (сек)
    static constexpr float kMaxSplashTime = 20.0f;  ///< Страховка: дольше не ждём даже без готового мира
    static constexpr float kFadeOutTime   = 0.35f;  ///< Растворение логотипа перед переходом (сек)

    MainMenuScene* _prewarmedMenu = nullptr;  ///< Заранее созданное меню (удерживается вручную)
    ax::Node* _brand              = nullptr;  ///< Логотип/заголовок заставки
    float _elapsed                = 0.0f;     ///< Время на заставке (сек)
    bool _proceeding              = false;    ///< Заставка уже завершается (защита от повторного входа)
};