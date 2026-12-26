#include "SplashScene.h"
#include "SceneManager.h"
#include "MainMenuScene.h"
#include <algorithm>

using namespace ax;

ax::Scene* SplashScene::create()
{
    auto* scene = new (std::nothrow) SplashScene();
    if (scene && scene->init())
    {
        scene->autorelease();
        return scene;
    }
    AX_SAFE_DELETE(scene);
    return nullptr;
}

SplashScene::~SplashScene()
{
    AX_SAFE_RELEASE_NULL(_prewarmedMenu);
}

bool SplashScene::init()
{
    if (!Scene::init())
        return false;

    const auto visibleSize = Director::getInstance()->getVisibleSize();
    const Vec2 center      = visibleSize / 2.0f;

    // Тёмный фон-подложка на весь экран.
    auto bg = LayerColor::create(Color4B(8, 9, 14, 255));
    addChild(bg);

    // Главное меню создаётся сразу: его превью-мир (генерация чанков и сборка мешей) растёт
    // в фоне, пока висит заставка. В граф сцены меню попадёт только при переходе, поэтому
    // игрок увидит уже готовый мир — без поштучного появления чанков и «стенок» на границах.
    _prewarmedMenu = MainMenuScene::create();
    if (_prewarmedMenu)
        _prewarmedMenu->retain();

    // Логотип, если он есть в ресурсах; иначе — текстовый заголовок.
    Node* brand = nullptr;
    if (FileUtils::getInstance()->isFileExist("ui/logo.png"))
    {
        auto logo = Sprite::create("ui/logo.png");
        brand     = logo;
    }
    else
    {
        auto title = Label::createWithTTF("CATHODE SHIFT", "fonts/arial.ttf", 56);
        brand      = title;
    }

    if (brand)
    {
        brand->setPosition(center);
        brand->setOpacity(0);  // плавное проявление
        addChild(brand);
        _brand = brand;
        brand->runAction(FadeIn::create(0.6f));
    }

    // Дальше заставка живёт в update(): держит логотип, пока мир превью не собран.
    scheduleUpdate();

    return true;
}

void SplashScene::update(float dt)
{
    if (_proceeding)
        return;

    _elapsed += std::clamp(dt, 0.0f, 0.1f);

    // Заставка одновременно служит загрузочным экраном: тикаем прогрев меню и ждём,
    // когда соберётся весь видимый мир превью.
    if (_prewarmedMenu)
        _prewarmedMenu->prewarm(dt);

    const bool worldReady = !_prewarmedMenu || _prewarmedMenu->isWorldReady();
    if ((_elapsed >= kMinSplashTime && worldReady) || _elapsed >= kMaxSplashTime)
        proceed();
}

void SplashScene::proceed()
{
    if (_proceeding)
        return;
    _proceeding = true;

    // Сначала гасим логотип, затем переключаем сцену: фон заставки и фон меню совпадают,
    // поэтому переход выглядит как плавная смена кадра без «чёрного провала».
    if (_brand)
    {
        _brand->runAction(Sequence::create(FadeOut::create(kFadeOutTime),
                                           CallFunc::create([this]() { openMainMenu(); }), nullptr));
    }
    else
    {
        openMainMenu();
    }
}

void SplashScene::openMainMenu()
{
    MainMenuScene* menu = _prewarmedMenu;
    _prewarmedMenu      = nullptr;
    SceneManager::goToMainMenu(menu);
    AX_SAFE_RELEASE(menu);  // сценой перехода меню уже удержано
}
