#pragma once

#include "DocumentModel.h"
#include "../render3d/D3D11Context.h"
#include "../render3d/LtMangaRenderer.h"
#include "../render3d/VrmTypes.h"
#include "../render3d/VrmaLoader.h"

#include <QHash>
#include <QImage>
#include <QString>
#include <deque>
#include <vector>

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

    const Render3D::VrmModel *loadOrGetModel(const QString &vrmFilePath);
    const Render3D::VrmaClip *loadOrGetVrma(const QString &vrmaFilePath);
    void invalidateModel(const QString &vrmFilePath);

    static QString computeSceneHash(const PanelScene3D &scene);
    static std::vector<Render3D::PosedCharacterInstance> toRenderInstances(
        const PanelScene3D &scene,
        Panel3DManager &mgr);
    static Render3D::Camera3DParams toRenderCamera(const Panel3DCamera &cam);
    static Render3D::LtRenderParams toRenderLt(const PanelLtSettings &lt, int w, int h, bool bluePencilDraft);

    Render3D::LtRenderOutput renderPanelScene(
        const PanelScene3D &scene,
        int widthPx,
        int heightPx,
        bool forExport = false);

    bool bakePanelToBlobs(
        PanelScene3D &scene,
        int exportWidthPx,
        int exportHeightPx,
        QString *errorOut = nullptr);

    bool bakeCustomCompositeToBlobs(
        PanelScene3D &scene,
        const QImage &customComposite,
        const QString &aiProvenanceTag,
        QString *errorOut = nullptr);

    QImage loadBlobImage(const QString &blobPath) const;
    bool returnPanelToLive(PanelScene3D &scene);
    void clearRenderCache();

private:

    Render3D::D3D11Context m_d3d;
    Render3D::LtMangaRenderer m_renderer;
    Render3D::VrmModel m_builtinMannequin;
    bool m_mannequinReady = false;
    bool m_initAttempted = false;

    QString m_blobsRoot;

    std::deque<QString> m_modelLru;
    QHash<QString, Render3D::VrmModel> m_modelCache;

    std::deque<QString> m_vrmaLru;
    QHash<QString, Render3D::VrmaClip> m_vrmaCache;

    std::deque<QString> m_renderLru;
    QHash<QString, Render3D::LtRenderOutput> m_renderCache;
};
