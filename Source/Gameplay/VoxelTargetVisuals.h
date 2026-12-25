#pragma once

#include "Gameplay/VoxelHit.h"

class ChunkManager;

// Визуальная обратная связь выбора блока. Все ноды принадлежат owner.
class VoxelTargetVisuals
{
public:
    bool init(ax::Node* owner, ChunkManager* mgr);
    ~VoxelTargetVisuals();
    void tick(float dt);
    void updateFaceHighlight(const VoxelHit& hit);
    void updatePlacePreview(const VoxelHit& hit);
    void updateBreakProgress(const VoxelHit& hit);
    void hideFaceHighlight();
    void hidePlacePreview();
    void hideBreakProgress();
    void hideAll();
    void updateParticles(float dt);
    void updateDust(float dt, const VoxelHit& hit);
    void spawnBreakFragments(const VoxelHit& hit);
    void invalidateHighlight() { _faceHighlightDirty = true; }
    void setBreakProgress(float t) { _breakProgress = std::clamp(t, 0.0f, 1.0f); }
    void setFaceColor(const ax::Color4F& c) { _faceColor = c; }
    void setPreviewColor(const ax::Color4F& c) { _previewColor = c; }
    void setBreakColor(const ax::Color4F& c) { _breakColor = c; }
    void setPreviewVisible(bool visible) { _placePreviewVisible = visible; }
    bool isPreviewVisible() const { return _placePreviewVisible; }

private:
    void tickShaderUniforms();
    ax::Mesh* createVoronoiFaceMesh(const VoxelHit& hit, float pushOut, float insetScale);
    ax::Mesh* createFaceHighlightMesh(const VoxelHit& hit);
    ax::Mesh* createPlacePreviewMesh(const VoxelHit& hit);
    ax::Mesh* createBreakProgressMesh(const VoxelHit& hit, float progress);
    ax::Node* _owner = nullptr;
    ChunkManager* _mgr = nullptr;
    float _breakProgress = 0.0f;

    // Материалы кэшируются отдельно. Применяются только после addMesh(),
    // так как setMaterial() в Axmol работает только с существующими мешами в _meshes.
    ax::Material* _highlightMaterial = nullptr;
    ax::Material* _previewMaterial   = nullptr;
    ax::Material* _breakMaterial     = nullptr;

    // ============================================================================
    //  Вспомогательный класс для динамических мешей.
    //  Axmol::MeshRenderer не имеет публичного clear(), но хранит мешки в protected _meshes.
    //  Наследуемся, чтобы безопасно очищать массивы и сбрасывать AABB без хаков.
    // ============================================================================
    class DynamicMeshRenderer : public ax::MeshRenderer
    {
    public:
        // Очищает внутренние векторы мешей и данных вершин.
        // ax::Vector::clear() автоматически вызывает release() для каждого элемента,
        // поэтому утечек памяти не возникает.
        void clearMeshes()
        {
            _meshes.clear();           // Очищает Vector<Mesh*>, вызывает release()
            _meshVertexDatas.clear();  // Очищает Vector<MeshVertexData*>
            _aabbDirty = true;         // Помечаем AABB как невалидный для пересчёта в следующем кадре
        }
    };

    // Заменяем тип указателей на наш наследник
    DynamicMeshRenderer* _faceHighlightRenderer = nullptr;
    DynamicMeshRenderer* _placePreviewRenderer  = nullptr;
    DynamicMeshRenderer* _breakProgressRenderer = nullptr;

    // Кэш последнего хита для предотвращения пересоздания мешей каждый кадр
    VoxelHit _lastFaceHighlightHit{};
    bool _faceHighlightDirty = true;

    // ============================================================================
    //  Прицел по реальной грани (воронои/желе террейн)
    //
    //  Когда включён voronoiTerrain, геометрия подсветки и прогресса разрушения
    //  строится voronoi::buildBlockFace() — точная ячейка Вороного + желейное
    //  смещение. Анимация (дрожание желе, покачивание травы) повторяется шейдером
    //  custom/highlight_* синхронно с террейном: _animTime тикает тем же dt,
    //  что часы GameScene. Если программа не собрана — откат на сеточный квад.
    // ============================================================================
    ax::backend::ProgramState* _highlightPS = nullptr;  ///< retain'ится, общий для highlight
    ax::backend::ProgramState* _breakPS     = nullptr;  ///< retain'ится, для прогресса
    float _animTime = 0.0f;                             ///< часы анимации шейдера прицела
    bool _faceMeshIsVoronoi  = false;                   ///< последний highlight-меш — воронои?
    bool _breakMeshIsVoronoi = false;                   ///< последний progress-меш — воронои?

    // Флаг видимости превью
    bool _placePreviewVisible = true;

    // Флаг для контроля единовременной инициализации кэшированных рендереров.
    // Позволяет отделить этап настройки от этапа обновления в update().
    bool _renderersInitialized = false;

    // Цвета
    ax::Color4F _faceColor{1.0f, 1.0f, 1.0f, 0.25f};
    ax::Color4F _previewColor{0.2f, 0.9f, 0.2f, 0.2f};
    ax::Color4F _breakColor{1.0f, 0.3f, 0.1f, 0.5f};

    ax::Texture2D* _terrainAtlas = nullptr;

    // ============================================================================
    //  Система частиц разрушения
    // ============================================================================
    struct BreakParticle
    {
        ax::Vec3 position;
        ax::Vec3 velocity;
        float lifetime;     // текущее оставшееся время жизни
        float maxLifetime;  // изначальное время жизни
        float size;         // размер кубика
        BlockId blockId;
        ax::MeshRenderer* renderer = nullptr;
    };

    struct BreakFragment
    {
        ax::Vec3 position;
        ax::Vec3 velocity;
        ax::Vec3 angularVelocity;  // вращение
        ax::Vec3 rotation;
        float lifetime;
        float maxLifetime;
        float size;
        BlockId blockId;
        ax::MeshRenderer* renderer = nullptr;
    };

    void spawnDustParticle(const VoxelHit& hit);
    void cleanupParticles();

    ax::Mesh* createCubeMesh(float size, BlockId blockId);

    std::vector<BreakParticle> _particles;
    std::vector<BreakFragment> _fragments;

    // Последний блок, для которого спавнились частицы
    int _lastParticleSpawnBx = INT_MIN;
    int _lastParticleSpawnBy = INT_MIN;
    int _lastParticleSpawnBz = INT_MIN;
    float _lastBreakProgress = 0.0f;
    float _dustSpawnAccum    = 0.0f;  // накопитель для спавна пыли
};
