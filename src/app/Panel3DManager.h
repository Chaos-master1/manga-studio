#pragma once

#include "DocumentModel.h"
#include "../render3d/D3D11Context.h"
#include "../render3d/LtMangaRenderer.h"
#include "../render3d/PoseEngine.h"
#include "../render3d/VrmTypes.h"
#include "../render3d/VrmaLoader.h"

#include <QHash>
#include <QImage>
#include <QString>
#include <deque>
#include <memory>
#include <vector>

struct ProjectedHeadBox
{
    QString characterId;
    QString displayName;
    int characterIndex = -1;
    QRectF normalizedRect; // [0..1] panel-normalized tight head bounding box
    double centerX = 0.5;
    double centerY = 0.5;
    bool visible = false;
};

class Panel3DManager
{
public:
    Panel3DManager();
    ~Panel3DManager();

    Panel3DManager(const Panel3DManager &) = delete;
    Panel3DManager &operator=(const Panel3DManager &) = delete;

    bool ensureInitialized(bool forceWarp = false);
    bool isReady() const;
    bool isSoftwareWarp() const;
    QString backendDescription() const;

    void setProjectBlobsRoot(const QString &blobsRootPath);
    QString projectBlobsRoot() const;

    std::shared_ptr<const Render3D::VrmModel> loadOrGetModelShared(const QString &vrmFilePath);
    const Render3D::VrmModel *loadOrGetModel(const QString &vrmFilePath);
    const Render3D::VrmaClip *loadOrGetVrma(const QString &vrmaFilePath);
    void invalidateModel(const QString &vrmFilePath);

    static QString computeSceneHash(const PanelScene3D &scene);
    static bool isBakeStale(const PanelScene3D &scene);
    static QString resolvePropModelUri(const QString &propKey, const QString &blobsRoot = QString());
    static double recommendedPropScaleForModel(const Render3D::VrmModel &model, double targetMaxExtentMeters = 0.65);
    static std::vector<Render3D::PosedCharacterInstance> toRenderInstances(
        const PanelScene3D &scene,
        Panel3DManager &mgr);
    static QList<ProjectedHeadBox> projectCharacterHeadBoxes(
        const PanelScene3D &scene,
        int widthPx,
        int heightPx,
        Panel3DManager &mgr);
    static Render3D::Camera3DParams toRenderCamera(const Panel3DCamera &cam);
    static Render3D::LtRenderParams toRenderLt(const PanelLtSettings &lt, int w, int h, bool bluePencilDraft);

    Render3D::LtRenderOutput renderPanelScene(
        const PanelScene3D &scene,
        int widthPx,
        int heightPx,
        bool forExport = false);

    Render3D::LtRenderOutput renderPanelConditioning(
        const PanelScene3D &scene,
        int widthPx,
        int heightPx);

    bool bakePanelToBlobs(
        PanelScene3D &scene,
        int exportWidthPx,
        int exportHeightPx,
        QString *errorOut = nullptr);

    static QString writeContentAddressedPng(const QString &blobsDir, const QImage &image, QString *errorOut = nullptr);

    bool bakeCustomCompositeToBlobs(
        PanelScene3D &scene,
        const QImage &customComposite,
        const QString &aiProvenanceTag,
        QString *errorOut = nullptr);

    QImage loadBlobImage(const QString &blobPath) const;
    bool returnPanelToLive(PanelScene3D &scene);

    /* Wave 15B (§22): Cyan/Magenta pixel-diff overlay comparing old Baked vs new Live 3D render. */
    static QImage computeRenderDiffOverlay(
        const QImage &oldBaked,
        const QImage &newLive,
        int *changedPixelsOut = nullptr);

    void clearRenderCache();
    qint64 renderCacheBytes() const { return m_renderCacheBytes; }
    qint64 renderCacheBudgetBytes() const { return m_renderCacheBudgetBytes; }
    void setRenderCacheBudgetBytes(qint64 budgetBytes);

private:
    static qint64 estimateRenderOutputBytes(const Render3D::LtRenderOutput &out);
    void enforceRenderCacheBudget();

    Render3D::D3D11Context m_d3d;
    Render3D::LtMangaRenderer m_renderer;
    Render3D::SpringSimulationCache m_liveSpringCache;
    std::shared_ptr<const Render3D::VrmModel> m_builtinMannequin;
    bool m_initAttempted = false;

    QString m_blobsRoot;

    std::deque<QString> m_modelLru;
    QHash<QString, std::shared_ptr<const Render3D::VrmModel>> m_modelCache;

    std::deque<QString> m_vrmaLru;
    QHash<QString, Render3D::VrmaClip> m_vrmaCache;

    std::deque<QString> m_renderLru;
    QHash<QString, Render3D::LtRenderOutput> m_renderCache;
    QHash<QString, qint64> m_renderEntryBytes;
    qint64 m_renderCacheBytes = 0;
    qint64 m_renderCacheBudgetBytes = static_cast<qint64>(256) * 1024 * 1024;
};
