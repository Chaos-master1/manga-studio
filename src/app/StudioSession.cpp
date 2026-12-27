#include "StudioSession.h"
#include "Panel3DManager.h"
#include "../render3d/PoseEngine.h"
#include "../render3d/VectorLineArtExtractor.h"
#include "../render3d/WicImageCodec.h"
#include "../ai/MangaPageImporter.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QQueue>
#include <QSaveFile>
#include <QTransform>
#include "CrowCharProfile.h"
#include "CrowProjectDb.h"
#include "drawing/VectorEraser.h"
#include "drawing/StrokeGeometry.h"
#include "PageRenderer.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QJsonArray>
#include <QMimeData>
#include <QPainterPath>
#include "Panel3DManager.h"
#include "../render3d/PoseEngine.h"
#include "AssistGatewayClient.h"
#include "MockAssistBroker.h"
#include "drawing/StrokeEngine.h"
#include "provider/ProviderTypes.h"

#include <QDateTime>
#include <QDir>
#include <QtGlobal>
#include <QUuid>

namespace
{
PageNode makeTemplatePage(const QString &id, const QString &title, const QString &templateLabel)
{
    PageNode page;
    page.id = id;
    page.title = title;
    page.templateLabel = templateLabel;
    page.notes = "Fresh page shell for the next beat. Tighten panel rhythm before polish.";
    page.panels = {
        {"panel-1", "Panel 1", QRectF(0.08, 0.06, 0.35, 0.23), "Set the opening beat.", "Medium establishing shot", "No dialogue yet.", "Keep the first read clear and calm."},
        {"panel-2", "Panel 2", QRectF(0.49, 0.06, 0.35, 0.23), "Introduce the response beat.", "Reaction crop", "Balloon pending.", "Leave room for a balloon tail from the right."},
        {"panel-3", "Panel 3", QRectF(0.08, 0.37, 0.76, 0.26), "Advance the scene with a strong middle beat.", "Wide page anchor", "Caption or action line.", "Use tone falloff to control depth."},
        {"panel-4", "Panel 4", QRectF(0.08, 0.71, 0.35, 0.17), "Land the close-up or insert.", "Insert close-up", "SFX or whisper.", "Good slot for polish later."},
        {"panel-5", "Panel 5", QRectF(0.49, 0.71, 0.35, 0.17), "Reserve the exit beat.", "Tight character crop", "Final line.", "Maintain a clean silhouette."}
    };
    page.layers = {
        {"Guides", true},
        {"Panel frames", true},
        {"Characters", true},
        {"Dialogue", true},
        {"Tone", true},
        {"Effects", true},
        {"Drawing", true}
    };
    return page;
}

QList<PanelNode> panelsForTemplate(const QString &templateName)
{
    if (templateName == "Cinematic focus") {
        return {
            {"panel-1", "Panel 1", QRectF(0.07, 0.05, 0.33, 0.27), "Establish the scene.", "Wide establishing shot", "No dialogue.", "Keep the first read clear."},
            {"panel-2", "Panel 2", QRectF(0.46, 0.05, 0.40, 0.27), "Reveal the response.", "Medium silhouette", "SFX or short line.", "Protect the face read."},
            {"panel-3", "Panel 3", QRectF(0.07, 0.39, 0.74, 0.27), "Anchor the page with depth.", "Wide anchor panel", "Caption pending.", "Use tone falloff for depth."},
            {"panel-4", "Panel 4", QRectF(0.07, 0.73, 0.29, 0.16), "Insert detail.", "Insert close-up", "SFX pending.", "Keep the detail simple."},
            {"panel-5", "Panel 5", QRectF(0.48, 0.73, 0.36, 0.16), "Land the line.", "Tight crop", "Final line pending.", "Maintain a clean silhouette."}
        };
    }

    if (templateName == "Action stack") {
        return {
            {"panel-1", "Panel 1", QRectF(0.08, 0.05, 0.76, 0.16), "Set the action lane.", "Wide opener", "No dialogue.", "Keep motion readable."},
            {"panel-2", "Panel 2", QRectF(0.08, 0.27, 0.34, 0.18), "Reaction beat.", "Close reaction", "Short line.", "Leave room for tail."},
            {"panel-3", "Panel 3", QRectF(0.49, 0.27, 0.35, 0.18), "Action beat.", "Medium action", "SFX pending.", "Use effect lines sparingly."},
            {"panel-4", "Panel 4", QRectF(0.08, 0.51, 0.76, 0.17), "Impact hold.", "Wide impact", "SFX pending.", "Balance blacks and speed lines."},
            {"panel-5", "Panel 5", QRectF(0.08, 0.74, 0.36, 0.15), "Aftershock.", "Insert or close-up", "Breath line.", "Keep the page from feeling crowded."},
            {"panel-6", "Panel 6", QRectF(0.51, 0.74, 0.33, 0.15), "Exit beat.", "Tight crop", "Final beat.", "Hold the rhythm."}
        };
    }

    return makeTemplatePage("template", "Template", "Standard grid").panels;
}

QList<PanelNode> panelsForTemplateEntry(const PanelTemplate &entry)
{
    QList<PanelNode> result;
    for (int index = 0; index < entry.panels.size(); ++index) {
        const PanelTemplatePanel &source = entry.panels[index];
        PanelNode panel;
        panel.id = QString("panel-%1").arg(index + 1);
        panel.label = source.label.isEmpty() ? QString("Panel %1").arg(index + 1) : source.label;
        panel.normalizedRect = source.normalizedRect;
        panel.beat = source.beat;
        panel.camera = source.camera;
        panel.dialogue = source.dialogue;
        panel.finishHint = source.finishHint;
        result.append(panel);
    }
    return result;
}

QList<PanelNode> applyGutterToPanels(const QList<PanelNode> &panelsIn, qreal gutter, const QList<StrokeNode> &looseStrokes, const QList<SpeechBalloonNode> &looseBalloons)
{
    Q_UNUSED(looseStrokes);
    Q_UNUSED(looseBalloons);
    QList<PanelNode> panels = panelsIn;
    if (panels.isEmpty()) {
        return panels;
    }
    constexpr qreal kMinPanelSize = 0.04;
    if (gutter < 0.0) {
        gutter = 0.0;
    }
    if (gutter > 0.20) {
        gutter = 0.20;
    }

    for (int iteration = 0; iteration < 6; ++iteration) {
        bool anyChange = false;
        for (int i = 0; i < panels.size(); ++i) {
            PanelNode &a = panels[i];
            QRectF aRect = a.normalizedRect.normalized();
            if (aRect.width() < kMinPanelSize || aRect.height() < kMinPanelSize) {
                continue;
            }
            for (int j = i + 1; j < panels.size(); ++j) {
                PanelNode &b = panels[j];
                QRectF bRect = b.normalizedRect.normalized();
                if (bRect.width() < kMinPanelSize || bRect.height() < kMinPanelSize) {
                    continue;
                }

                const bool overlapX = aRect.left() < bRect.right() && bRect.left() < aRect.right();
                const bool overlapY = aRect.top() < bRect.bottom() && bRect.top() < aRect.bottom();
                if (!overlapX || !overlapY) {
                    continue;
                }

                const bool aIsLeft = aRect.center().x() < bRect.center().x();
                if (qAbs(aRect.right() - bRect.left()) < qAbs(bRect.right() - aRect.left())) {
                    if (aIsLeft) {
                        const qreal requiredLeft = bRect.left() - gutter;
                        const qreal maxLeft = aRect.right() - kMinPanelSize;
                        if (maxLeft > requiredLeft && aRect.left() < requiredLeft) {
                            aRect.setRight(requiredLeft);
                            anyChange = true;
                        }
                    } else {
                        const qreal requiredLeft = aRect.left() - gutter;
                        const qreal maxLeft = bRect.right() - kMinPanelSize;
                        if (maxLeft > requiredLeft && bRect.left() < requiredLeft) {
                            bRect.setRight(requiredLeft);
                            b.normalizedRect = bRect.normalized();
                            anyChange = true;
                        }
                    }
                } else {
                    const bool aIsTop = aRect.center().y() < bRect.center().y();
                    if (aIsTop) {
                        const qreal requiredTop = bRect.top() - gutter;
                        const qreal maxTop = aRect.bottom() - kMinPanelSize;
                        if (maxTop > requiredTop && aRect.top() < requiredTop) {
                            aRect.setBottom(requiredTop);
                            anyChange = true;
                        }
                    } else {
                        const qreal requiredTop = aRect.top() - gutter;
                        const qreal maxTop = bRect.bottom() - kMinPanelSize;
                        if (maxTop > requiredTop && bRect.top() < requiredTop) {
                            bRect.setBottom(requiredTop);
                            b.normalizedRect = bRect.normalized();
                            anyChange = true;
                        }
                    }
                }
            }
            a.normalizedRect = aRect.normalized();
        }
        if (!anyChange) {
            break;
        }
    }

    return panels;
}

void renumberPanels(PageNode &page)
{
    QHash<QString, QString> oldToNew;
    for (int index = 0; index < page.panels.size(); ++index) {
        const QString oldId = page.panels[index].id;
        const QString newId = QString("panel-%1").arg(index + 1);
        if (!oldId.isEmpty() && oldId != newId) {
            oldToNew.insert(oldId, newId);
        }
        page.panels[index].id = newId;
        page.panels[index].label = QString("Panel %1").arg(index + 1);
    }
    if (!oldToNew.isEmpty()) {
        for (LayerNode &layer : page.layers) {
            if (!layer.rasterPanelId.isEmpty() && oldToNew.contains(layer.rasterPanelId)) {
                layer.rasterPanelId = oldToNew.value(layer.rasterPanelId);
            }
            if (layer.id.startsWith(QLatin1String("ai-finish-"))) {
                const QString oldPid = layer.id.mid(10);
                if (oldToNew.contains(oldPid)) {
                    layer.id = QStringLiteral("ai-finish-") + oldToNew.value(oldPid);
                }
            }
        }
    }
}

void renumberBalloons(PanelNode &panel)
{
    for (int index = 0; index < panel.balloons.size(); ++index) {
        panel.balloons[index].id = QString("balloon-%1").arg(index + 1);
        panel.balloons[index].label = QString("Balloon %1").arg(index + 1);
    }
}

void renumberObjects(PanelNode &panel)
{
    for (int index = 0; index < panel.objects.size(); ++index) {
        panel.objects[index].id = QString("object-%1").arg(index + 1);
        panel.objects[index].label = QString("%1 %2").arg(panel.objects[index].category, QString::number(index + 1));
    }
}

QString layerNameForMaterialCategory(const QString &category)
{
    if (category.contains("Effect", Qt::CaseInsensitive)) {
        return "Effects";
    }
    if (category.contains("Background", Qt::CaseInsensitive)) {
        return "Tone";
    }
    return "Characters";
}

QString nextTonePreset(const QString &current)
{
    if (current == "None") {
        return "Light dots";
    }
    if (current == "Light dots") {
        return "Dense dots";
    }
    if (current == "Dense dots") {
        return "Shadow hatch";
    }
    return "None";
}

QString defaultTextForBalloonStyle(const QString &styleName)
{
    if (styleName.contains("Vertical", Qt::CaseInsensitive)) {
        return "vertical line";
    }
    if (styleName.contains("SFX", Qt::CaseInsensitive)) {
        return "SFX!";
    }
    if (styleName.contains("Narration", Qt::CaseInsensitive)) {
        return "Narration";
    }
    if (styleName.contains("whisper", Qt::CaseInsensitive)) {
        return "whisper...";
    }
    return "Type dialogue";
}

QRectF clampRectToBounds(const QRectF &input, const QRectF &bounds, qreal minWidth, qreal minHeight, qreal margin = 0.0)
{
    QRectF rect = input.normalized();
    const QRectF safeBounds = bounds.adjusted(margin, margin, -margin, -margin);
    if (!safeBounds.isValid() || safeBounds.width() <= 0.0 || safeBounds.height() <= 0.0) {
        return bounds;
    }

    const qreal width = qMin(qMax(rect.width(), minWidth), safeBounds.width());
    const qreal height = qMin(qMax(rect.height(), minHeight), safeBounds.height());
    const qreal maxLeft = qMax(safeBounds.left(), safeBounds.right() - width);
    const qreal maxTop = qMax(safeBounds.top(), safeBounds.bottom() - height);
    const qreal left = qBound(safeBounds.left(), rect.left(), maxLeft);
    const qreal top = qBound(safeBounds.top(), rect.top(), maxTop);

    return QRectF(left, top, width, height);
}

bool isLayerLockedForItem(const PageNode &page, const QString &layerId, const QString &layerName)
{
    if (!layerId.isEmpty()) {
        for (const LayerNode &l : page.layers) {
            if (l.id == layerId) return l.locked;
        }
    }
    if (!layerName.isEmpty()) {
        for (const LayerNode &l : page.layers) {
            if (l.name.compare(layerName, Qt::CaseInsensitive) == 0) return l.locked;
        }
    }
    return false;
}

constexpr int maxUndoDepth()
{
    return 80;
}
}

StudioSession::StudioSession(QObject *parent)
    : QObject(parent)
{
    replaceDocument(makeDefaultProjectDocument(), 0, 0);
}

const ProjectDocument &StudioSession::document() const
{
    return m_document;
}

ProjectDocument &StudioSession::mutableDocument()
{
    return m_document;
}

const PageNode *StudioSession::activePage() const
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return nullptr;
    }

    return &m_document.pages[m_activePageIndex];
}

PageNode *StudioSession::mutableActivePage()
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return nullptr;
    }
    return &m_document.pages[m_activePageIndex];
}

const PanelNode *StudioSession::activePanel() const
{
    const PageNode *page = activePage();
    if (page == nullptr) {
        return nullptr;
    }

    if (m_activePanelIndex < 0 || m_activePanelIndex >= page->panels.size()) {
        return nullptr;
    }

    return &page->panels[m_activePanelIndex];
}

PanelNode *StudioSession::mutableActivePanel()
{
    PageNode *page = mutableActivePage();
    if (page == nullptr) {
        return nullptr;
    }
    if (m_activePanelIndex < 0 || m_activePanelIndex >= page->panels.size()) {
        return nullptr;
    }
    return &page->panels[m_activePanelIndex];
}

const SpeechBalloonNode *StudioSession::activeBalloon() const
{
    const PanelNode *panel = activePanel();
    if (panel == nullptr) {
        return nullptr;
    }

    if (m_activeBalloonIndex < 0 || m_activeBalloonIndex >= panel->balloons.size()) {
        return nullptr;
    }

    return &panel->balloons[m_activeBalloonIndex];
}

const SceneObjectNode *StudioSession::activeObject() const
{
    const PanelNode *panel = activePanel();
    if (panel == nullptr) {
        return nullptr;
    }

    if (m_activeObjectIndex < 0 || m_activeObjectIndex >= panel->objects.size()) {
        return nullptr;
    }

    return &panel->objects[m_activeObjectIndex];
}

SceneObjectNode *StudioSession::mutableActiveObject()
{
    PanelNode *panel = nullptr;
    if (m_activePageIndex >= 0 && m_activePageIndex < m_document.pages.size()) {
        if (m_activePanelIndex >= 0 && m_activePanelIndex < m_document.pages[m_activePageIndex].panels.size()) {
            panel = &m_document.pages[m_activePageIndex].panels[m_activePanelIndex];
        }
    }
    if (panel == nullptr) return nullptr;
    if (m_activeObjectIndex < 0 || m_activeObjectIndex >= panel->objects.size()) return nullptr;
    return &panel->objects[m_activeObjectIndex];
}

const MaterialCard *StudioSession::armedMaterial() const
{
    if (m_armedMaterialIndex < 0 || m_armedMaterialIndex >= m_document.materials.size()) {
        return nullptr;
    }

    return &m_document.materials[m_armedMaterialIndex];
}

StudioTool StudioSession::activeTool() const
{
    return m_activeTool;
}

int StudioSession::activePageIndex() const
{
    return m_activePageIndex;
}

int StudioSession::activePanelIndex() const
{
    return m_activePanelIndex;
}

int StudioSession::activeBalloonIndex() const
{
    return m_activeBalloonIndex;
}

int StudioSession::activeObjectIndex() const
{
    return m_activeObjectIndex;
}

int StudioSession::armedMaterialIndex() const
{
    return m_armedMaterialIndex;
}

int StudioSession::panelIndexAt(const QPointF &normalizedPoint) const
{
    const PageNode *page = activePage();
    if (page == nullptr) {
        return -1;
    }

    for (int index = 0; index < page->panels.size(); ++index) {
        const PanelNode &panel = page->panels[index];
        if (panel.polygonCorners.size() >= 3) {
            if (QPolygonF(panel.polygonCorners).containsPoint(normalizedPoint, Qt::OddEvenFill)) {
                return index;
            }
        } else if (panel.normalizedRect.contains(normalizedPoint)) {
            return index;
        }
    }

    return -1;
}

int StudioSession::objectIndexAt(int panelIndex, const QPointF &normalizedPoint) const
{
    const PageNode *page = activePage();
    if (page == nullptr || panelIndex < 0 || panelIndex >= page->panels.size()) {
        return -1;
    }

    const PanelNode &panel = page->panels[panelIndex];
    for (int index = panel.objects.size() - 1; index >= 0; --index) {
        if (panel.objects[index].normalizedRect.contains(normalizedPoint)) {
            return index;
        }
    }

    return -1;
}

int StudioSession::balloonIndexAt(int panelIndex, const QPointF &normalizedPoint) const
{
    const PageNode *page = activePage();
    if (page == nullptr || panelIndex < 0 || panelIndex >= page->panels.size()) {
        return -1;
    }

    const PanelNode &panel = page->panels[panelIndex];
    for (int index = panel.balloons.size() - 1; index >= 0; --index) {
        if (panel.balloons[index].normalizedRect.contains(normalizedPoint)) {
            return index;
        }
    }

    return -1;
}

bool StudioSession::canUndo() const
{
    return !m_undoStack.isEmpty();
}

bool StudioSession::canRedo() const
{
    return !m_redoStack.isEmpty();
}

int StudioSession::deltaUndoEntryCount() const
{
    int count = 0;
    for (const SessionSnapshot &s : m_undoStack) {
        if (s.isPageDelta) ++count;
    }
    return count;
}

StudioSession::SessionSnapshot StudioSession::currentSnapshot() const
{
    SessionSnapshot snapshot;
    snapshot.isPageDelta = false;
    snapshot.document = m_document;
    snapshot.activePageIndex = m_activePageIndex;
    snapshot.activePanelIndex = m_activePanelIndex;
    snapshot.activeBalloonIndex = m_activeBalloonIndex;
    snapshot.activeObjectIndex = m_activeObjectIndex;
    return snapshot;
}

StudioSession::SessionSnapshot StudioSession::currentPageDeltaSnapshot(int pageIndex) const
{
    if (pageIndex < 0 || pageIndex >= m_document.pages.size()) {
        return currentSnapshot();
    }
    SessionSnapshot snapshot;
    snapshot.isPageDelta = true;
    snapshot.deltaPageIndex = pageIndex;
    snapshot.deltaPage = m_document.pages[pageIndex];
    snapshot.activePageIndex = m_activePageIndex;
    snapshot.activePanelIndex = m_activePanelIndex;
    snapshot.activeBalloonIndex = m_activeBalloonIndex;
    snapshot.activeObjectIndex = m_activeObjectIndex;
    return snapshot;
}

void StudioSession::restoreSnapshot(const SessionSnapshot &snapshot)
{
    if (snapshot.isPageDelta && snapshot.deltaPageIndex >= 0 && snapshot.deltaPageIndex < m_document.pages.size()) {
        m_document.pages.detach();
        m_document.pages[snapshot.deltaPageIndex] = snapshot.deltaPage;
    } else {
        m_document = snapshot.document;
    }
    m_activePageIndex = qBound(0, snapshot.activePageIndex, qMax(0, m_document.pages.size() - 1));

    const PageNode *page = activePage();
    const int panelCount = page != nullptr ? page->panels.size() : 0;
    m_activePanelIndex = panelCount > 0 ? qBound(0, snapshot.activePanelIndex, panelCount - 1) : 0;

    const PanelNode *panel = activePanel();
    const int balloonCount = panel != nullptr ? panel->balloons.size() : 0;
    const int objectCount = panel != nullptr ? panel->objects.size() : 0;
    m_activeBalloonIndex = snapshot.activeBalloonIndex >= 0 && snapshot.activeBalloonIndex < balloonCount
        ? snapshot.activeBalloonIndex
        : -1;
    m_activeObjectIndex = snapshot.activeObjectIndex >= 0 && snapshot.activeObjectIndex < objectCount
        ? snapshot.activeObjectIndex
        : -1;
    if (m_activeBalloonIndex != -1) {
        m_activeObjectIndex = -1;
    }
}

void StudioSession::pushUndoSnapshot()
{
    if (m_undoGestureDepth > 0 && m_gestureSnapshotTaken) {
        /* Upgrade active page-delta snapshot to full-document snapshot when a gesture touches doc-level state */
        if (!m_undoStack.isEmpty() && m_undoStack.last().isPageDelta) {
            m_undoStack.last() = currentSnapshot();
        }
        return;
    }
    m_undoStack.append(currentSnapshot());
    while (m_undoStack.size() > maxUndoDepth()) {
        m_undoStack.removeFirst();
    }
    m_redoStack.clear();
    if (m_undoGestureDepth > 0) {
        m_gestureSnapshotTaken = true;
    }
}

void StudioSession::pushPageDeltaUndo(int pageIndex)
{
    if (m_undoGestureDepth > 0 && m_gestureSnapshotTaken) {
        /* Upgrade active page-delta snapshot to full-document snapshot when a gesture touches doc-level state */
        if (!m_undoStack.isEmpty() && m_undoStack.last().isPageDelta) {
            m_undoStack.last() = currentSnapshot();
        }
        return;
    }
    m_undoStack.append(currentPageDeltaSnapshot(pageIndex));
    while (m_undoStack.size() > maxUndoDepth()) {
        m_undoStack.removeFirst();
    }
    m_redoStack.clear();
    if (m_undoGestureDepth > 0) {
        m_gestureSnapshotTaken = true;
    }
}

void StudioSession::mutateActivePageWithDeltaUndo(const std::function<void(PageNode &)> &fn, bool pushUndo)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }
    if (pushUndo) {
        pushPageDeltaUndo(m_activePageIndex);
    }
    m_document.pages.detach();
    fn(m_document.pages[m_activePageIndex]);
}

void StudioSession::captureUndoPoint()
{
    pushUndoSnapshot();
}

void StudioSession::beginUndoGesture()
{
    if (m_undoGestureDepth == 0) {
        m_gestureSnapshotTaken = false;
    }
    ++m_undoGestureDepth;
}

void StudioSession::endUndoGesture()
{
    if (m_undoGestureDepth > 0) {
        --m_undoGestureDepth;
    }
    if (m_undoGestureDepth == 0) {
        m_gestureSnapshotTaken = false;
    }
}

void StudioSession::mutateWithUndo(const std::function<void(ProjectDocument &)> &fn, bool pushUndo)
{
    if (pushUndo) {
        pushUndoSnapshot();
    }
    m_document.pages.detach();
    m_document.cast.detach();
    m_document.materials.detach();
    m_document.materialAssets.detach();
    m_document.assistQueue.detach();
    m_document.assistJobs.detach();
    m_document.snapshots.detach();
    m_document.history.detach();
    m_document.exportProfiles.detach();
    m_document.toolState.brushPresets.detach();
    fn(m_document);
    if (m_document.history.size() > 200) {
        m_document.history = m_document.history.mid(m_document.history.size() - 200);
    }
}

void StudioSession::restoreProjectDocumentUndoable(const ProjectDocument &document)
{
    mutateWithUndo([&](ProjectDocument &doc) {
        doc = document;
    });
    m_activePageIndex = qBound(0, m_activePageIndex, qMax(0, m_document.pages.size() - 1));
    const PageNode *page = activePage();
    const int panelCount = page ? page->panels.size() : 0;
    m_activePanelIndex = panelCount > 0 ? qBound(0, m_activePanelIndex, panelCount - 1) : 0;
    m_activeBalloonIndex = -1;
    m_activeObjectIndex = -1;
    m_armedMaterialIndex = -1;
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}


void StudioSession::undo()
{
    if (!canUndo()) {
        return;
    }

    const SessionSnapshot snapshot = m_undoStack.takeLast();
    m_redoStack.append(snapshot.isPageDelta
        ? currentPageDeltaSnapshot(snapshot.deltaPageIndex)
        : currentSnapshot());
    restoreSnapshot(snapshot);

    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::redo()
{
    if (!canRedo()) {
        return;
    }

    const SessionSnapshot snapshot = m_redoStack.takeLast();
    m_undoStack.append(snapshot.isPageDelta
        ? currentPageDeltaSnapshot(snapshot.deltaPageIndex)
        : currentSnapshot());
    restoreSnapshot(snapshot);

    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::resetToDefaultStory()
{
    pushUndoSnapshot();
    restoreSnapshot({makeDefaultProjectDocument(), 0, 0, -1, -1});

    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::replaceDocument(const ProjectDocument &document, int activePageIndex, int activePanelIndex)
{
    m_undoStack.clear();
    m_redoStack.clear();
    m_document = document;
    m_activePageIndex = qBound(0, activePageIndex, qMax(0, m_document.pages.size() - 1));

    const PageNode *page = activePage();
    const int panelCount = page != nullptr ? page->panels.size() : 0;
    m_activePanelIndex = panelCount > 0 ? qBound(0, activePanelIndex, panelCount - 1) : 0;
    m_activeBalloonIndex = -1;
    m_activeObjectIndex = -1;
    m_armedMaterialIndex = -1;

    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::addPage()
{
    pushUndoSnapshot();
    const int nextPageNumber = m_document.pages.size() + 1;
    m_document.pages.append(makeTemplatePage(
        QString("page-%1").arg(nextPageNumber),
        QString("Page %1").arg(nextPageNumber),
        "Standard grid"));
    m_document.history.append(QString("Added %1 with the Standard grid template").arg(m_document.pages.back().title));

    m_activePageIndex = m_document.pages.size() - 1;
    m_activePanelIndex = 0;
    m_activeBalloonIndex = -1;
    m_activeObjectIndex = -1;

    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

int StudioSession::appendDirectedPage(const PageNode &page)
{
    pushUndoSnapshot();
    PageNode copy = page;
    if (m_document.styleFormPack.locked) {
        const StyleFormPack &sp = m_document.styleFormPack;
        for (PanelNode &pn : copy.panels) {
            if (pn.scene3d.enabled) {
                pn.scene3d.lt.styleMode = sp.ltStyleMode;
                pn.scene3d.lt.lineThickness = sp.lineThickness;
                pn.scene3d.lt.screentoneDensity = sp.screentoneDensity;
                pn.scene3d.lt.screentonePitchPx = sp.screentonePitchPx;
                pn.scene3d.lt.screentoneAngleDeg = sp.screentoneAngleDeg;
                pn.scene3d.lt.toneBands = sp.toneBands;
                pn.scene3d.lt.enableFaceSdf = sp.enableFaceSdf;
                pn.scene3d.lt.enableHairAngelRing = sp.enableHairAngelRing;
                pn.scene3d.lt.crosshatchStrength = sp.crosshatchStrength;
            }
        }
    }
    const int num = m_document.pages.size() + 1;
    if (copy.id.isEmpty()) {
        copy.id = QStringLiteral("ai-page-%1").arg(num);
    }
    copy.title = QStringLiteral("Page %1 (%2)").arg(num).arg(copy.templateLabel.isEmpty() ? QStringLiteral("AI Directed") : copy.templateLabel);
    renumberPanels(copy);
    m_document.pages.append(copy);
    m_document.history.prepend(QStringLiteral("Generated %1 via Local Story Director").arg(copy.title));

    m_activePageIndex = m_document.pages.size() - 1;
    m_activePanelIndex = copy.panels.isEmpty() ? -1 : 0;
    m_activeBalloonIndex = -1;
    m_activeObjectIndex = -1;

    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
    return m_activePageIndex;
}

void StudioSession::addPanelToActivePage(const QRectF &normalizedRect)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }

    QRectF rect = normalizedRect.normalized();
    rect.setLeft(qBound(0.02, rect.left(), 0.94));
    rect.setTop(qBound(0.02, rect.top(), 0.94));
    rect.setRight(qBound(rect.left() + 0.04, rect.right(), 0.98));
    rect.setBottom(qBound(rect.top() + 0.04, rect.bottom(), 0.98));

    if (rect.width() < 0.05 || rect.height() < 0.05) {
        return;
    }

    pushUndoSnapshot();
    PageNode &page = m_document.pages[m_activePageIndex];
    PanelNode panel;
    panel.normalizedRect = rect;
    panel.beat = "New drafted beat.";
    panel.camera = "Custom panel crop";
    panel.dialogue = "Dialogue pending.";
    panel.finishHint = "Fresh drafted panel. Balance rhythm against the existing page.";
    page.panels.append(panel);
    renumberPanels(page);

    m_activePanelIndex = page.panels.size() - 1;
    m_activeBalloonIndex = -1;
    m_activeObjectIndex = -1;
    m_document.history.append(QString("Drafted %1 on %2").arg(page.panels.back().label, page.title));

    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::duplicateActivePage()
{
    const PageNode *page = activePage();
    if (page == nullptr) {
        return;
    }

    pushUndoSnapshot();
    PageNode duplicate = *page;
    const int nextPageNumber = m_document.pages.size() + 1;
    duplicate.id = QString("page-%1").arg(nextPageNumber);
    duplicate.title = QString("Page %1").arg(nextPageNumber);
    duplicate.notes += " Duplicated from the previous page for iteration.";
    renumberPanels(duplicate);

    m_document.pages.insert(m_activePageIndex + 1, duplicate);
    m_document.history.append(QString("Duplicated %1 into %2").arg(page->title, duplicate.title));

    m_activePageIndex += 1;
    m_activePanelIndex = qBound(0, m_activePanelIndex, qMax(0, duplicate.panels.size() - 1));
    m_activeBalloonIndex = -1;
    m_activeObjectIndex = -1;

    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

bool StudioSession::movePage(int fromIndex, int toIndex)
{
    const int n = static_cast<int>(m_document.pages.size());
    if (fromIndex < 0 || fromIndex >= n || toIndex < 0 || toIndex >= n || fromIndex == toIndex) {
        return false;
    }
    pushUndoSnapshot();
    m_document.pages.move(fromIndex, toIndex);
    if (m_activePageIndex == fromIndex) {
        m_activePageIndex = toIndex;
    } else if (fromIndex < m_activePageIndex && m_activePageIndex <= toIndex) {
        --m_activePageIndex;
    } else if (toIndex <= m_activePageIndex && m_activePageIndex < fromIndex) {
        ++m_activePageIndex;
    }
    m_document.history.append(QStringLiteral("Reordered page %1 -> %2").arg(fromIndex + 1).arg(toIndex + 1));
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
    return true;
}

void StudioSession::splitActivePanel()
{
    const PageNode *pageCheck = activePage();
    if (!pageCheck || m_activePanelIndex < 0 || m_activePanelIndex >= pageCheck->panels.size()) {
        return;
    }
    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &page = doc.pages[m_activePageIndex];
        const PanelNode original = page.panels[m_activePanelIndex];
        PanelNode first = original;
        PanelNode second = original;

        constexpr qreal gutter = 0.012;
        if (original.normalizedRect.width() >= original.normalizedRect.height()) {
            const qreal splitWidth = (original.normalizedRect.width() - gutter) / 2.0;
            first.normalizedRect.setWidth(splitWidth);
            second.normalizedRect.setLeft(original.normalizedRect.left() + splitWidth + gutter);
            second.normalizedRect.setWidth(splitWidth);
            first.beat = original.beat + " (setup)";
            second.beat = original.beat + " (answer)";
        } else {
            const qreal splitHeight = (original.normalizedRect.height() - gutter) / 2.0;
            first.normalizedRect.setHeight(splitHeight);
            second.normalizedRect.setTop(original.normalizedRect.top() + splitHeight + gutter);
            second.normalizedRect.setHeight(splitHeight);
            first.beat = original.beat + " (upper beat)";
            second.beat = original.beat + " (lower beat)";
        }

        second.camera = "Follow-up " + original.camera.toLower();
        second.dialogue = "New balloon beat pending.";
        second.finishHint = "Split from the previous panel shell. Rebalance focus before final polish.";

        page.panels[m_activePanelIndex] = first;
        page.panels.insert(m_activePanelIndex + 1, second);
        renumberPanels(page);
        renumberBalloons(page.panels[m_activePanelIndex]);
        renumberBalloons(page.panels[m_activePanelIndex + 1]);
        m_activeBalloonIndex = -1;
        m_activeObjectIndex = -1;
        first.polygonCorners.clear();
        second.polygonCorners.clear();
    });
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

bool StudioSession::slantSplitActivePanel(qreal slantOffset)
{
    const PageNode *pageCheck = activePage();
    if (!pageCheck || m_activePanelIndex < 0 || m_activePanelIndex >= pageCheck->panels.size()) {
        return false;
    }
    const PanelNode original = pageCheck->panels[m_activePanelIndex];
    const QRectF r = original.normalizedRect;
    if (r.width() < 0.12 || r.height() < 0.12) {
        return false;
    }

    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &pg = doc.pages[m_activePageIndex];
        PanelNode first = original;
        PanelNode second = original;
        constexpr qreal gutter = 0.018;

        if (r.width() >= r.height()) {
            const qreal slant = std::clamp(slantOffset, -r.width() * 0.25, r.width() * 0.25);
            const qreal midTop = r.center().x() + slant;
            const qreal midBot = r.center().x() - slant;
            const qreal halfG = gutter * 0.5;
            first.polygonCorners = {QPointF(r.left(), r.top()), QPointF(midTop - halfG, r.top()),
                QPointF(midBot - halfG, r.bottom()), QPointF(r.left(), r.bottom())};
            second.polygonCorners = {QPointF(midTop + halfG, r.top()), QPointF(r.right(), r.top()),
                QPointF(r.right(), r.bottom()), QPointF(midBot + halfG, r.bottom())};
        } else {
            const qreal slant = std::clamp(slantOffset, -r.height() * 0.25, r.height() * 0.25);
            const qreal midLeft = r.center().y() - slant;
            const qreal midRight = r.center().y() + slant;
            const qreal halfG = gutter * 0.5;
            first.polygonCorners = {QPointF(r.left(), r.top()), QPointF(r.right(), r.top()),
                QPointF(r.right(), midRight - halfG), QPointF(r.left(), midLeft - halfG)};
            second.polygonCorners = {QPointF(r.left(), midLeft + halfG), QPointF(r.right(), midRight + halfG),
                QPointF(r.right(), r.bottom()), QPointF(r.left(), r.bottom())};
        }
        first.normalizedRect = QPolygonF(first.polygonCorners).boundingRect();
        second.normalizedRect = QPolygonF(second.polygonCorners).boundingRect();
        second.id = QStringLiteral("panel-slant-%1").arg(QDateTime::currentMSecsSinceEpoch() % 100000);
        second.beat = original.beat + QStringLiteral(" (action counter)");
        pg.panels[m_activePanelIndex] = first;
        pg.panels.insert(m_activePanelIndex + 1, second);
        renumberPanels(pg);
        renumberBalloons(pg.panels[m_activePanelIndex]);
        renumberBalloons(pg.panels[m_activePanelIndex + 1]);
        doc.history.prepend(QStringLiteral("Slant-split %1 into dynamic diagonal panels").arg(original.label));
    });
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
    return true;
}

void StudioSession::addBalloonToActivePanel(const QPointF &normalizedPoint)
{
    const PageNode *pageCheck = activePage();
    if (!pageCheck || m_activePanelIndex < 0 || m_activePanelIndex >= pageCheck->panels.size()) {
        return;
    }
    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &page = doc.pages[m_activePageIndex];
        PanelNode &panel = page.panels[m_activePanelIndex];
        const QRectF panelRect = panel.normalizedRect;
        const qreal balloonWidth = panelRect.width() * 0.42;
        const qreal balloonHeight = panelRect.height() * 0.22;
        const qreal marginX = panelRect.width() * 0.04;
        const qreal marginY = panelRect.height() * 0.05;

        qreal left = normalizedPoint.x() - (balloonWidth / 2.0);
        qreal top = normalizedPoint.y() - balloonHeight - marginY;
        left = qBound(panelRect.left() + marginX, left, panelRect.right() - balloonWidth - marginX);
        top = qBound(panelRect.top() + marginY, top, panelRect.bottom() - balloonHeight - marginY);

        SpeechBalloonNode balloon;
        balloon.text = "Type dialogue";
        balloon.normalizedRect = QRectF(left, top, balloonWidth, balloonHeight);
        balloon.tailAnchor = normalizedPoint;
        balloon.styleName = "Dialogue oval";

        panel.balloons.append(balloon);
        renumberBalloons(panel);
        panel.dialogue = QString("%1 balloon(s) staged").arg(panel.balloons.size());
        doc.history.append(QString("Added %1 to %2 on %3").arg(panel.balloons.back().label, panel.label, page.title));
        m_activeBalloonIndex = panel.balloons.size() - 1;
        m_activeObjectIndex = -1;
    });
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::cycleToneOnPanel(int panelIndex)
{
    const PageNode *pageCheck = activePage();
    if (!pageCheck || panelIndex < 0 || panelIndex >= pageCheck->panels.size()) {
        return;
    }
    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &page = doc.pages[m_activePageIndex];
        PanelNode &panel = page.panels[panelIndex];
        panel.tonePreset = nextTonePreset(panel.tonePreset);
        panel.finishHint = panel.tonePreset == "None"
            ? "Tone cleared. Recheck black balance before final polish."
            : QString("%1 applied. Tune the page rhythm before final polish.").arg(panel.tonePreset);
        doc.history.append(QString("Set %1 tone on %2 to %3").arg(panel.label, page.title, panel.tonePreset));
        m_activePanelIndex = panelIndex;
        m_activeBalloonIndex = -1;
        m_activeObjectIndex = -1;
    });
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::setActiveTool(StudioTool tool)
{
    if (m_activeTool == tool) {
        return;
    }

    m_activeTool = tool;
    Q_EMIT toolChanged();
}

void StudioSession::setArmedMaterialIndex(int index)
{
    if (index < 0 || index >= m_document.materials.size()) {
        clearArmedMaterial();
        return;
    }

    if (m_armedMaterialIndex == index) {
        return;
    }

    m_armedMaterialIndex = index;
    Q_EMIT selectionChanged();
}

void StudioSession::clearArmedMaterial()
{
    if (m_armedMaterialIndex == -1) {
        return;
    }

    m_armedMaterialIndex = -1;
    Q_EMIT selectionChanged();
}

void StudioSession::setLayerVisibility(int layerIndex, bool visible)
{
    const PageNode *p = activePage();
    if (!p || layerIndex < 0 || layerIndex >= p->layers.size() || p->layers[layerIndex].visible == visible) {
        return;
    }
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.pages[m_activePageIndex].layers[layerIndex].visible = visible;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setLayerOpacity(int layerIndex, qreal opacity)
{
    const PageNode *p = activePage();
    if (!p || layerIndex < 0 || layerIndex >= p->layers.size()) {
        return;
    }
    opacity = qBound(0.0, opacity, 1.0);
    if (qFuzzyCompare(p->layers[layerIndex].opacity, opacity)) {
        return;
    }
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.pages[m_activePageIndex].layers[layerIndex].opacity = opacity;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setLayerBlendMode(int layerIndex, LayerBlendMode mode)
{
    const PageNode *p = activePage();
    if (!p || layerIndex < 0 || layerIndex >= p->layers.size() || p->layers[layerIndex].blendMode == mode) {
        return;
    }
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.pages[m_activePageIndex].layers[layerIndex].blendMode = mode;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setLayerLocked(int layerIndex, bool locked)
{
    const PageNode *p = activePage();
    if (!p || layerIndex < 0 || layerIndex >= p->layers.size() || p->layers[layerIndex].locked == locked) {
        return;
    }
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.pages[m_activePageIndex].layers[layerIndex].locked = locked;
    });
    Q_EMIT documentChanged();
}

void StudioSession::moveLayer(int fromIndex, int toIndex)
{
    const PageNode *p = activePage();
    if (!p || fromIndex < 0 || fromIndex >= p->layers.size() || toIndex < 0 || toIndex >= p->layers.size() || fromIndex == toIndex) {
        return;
    }
    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &page = doc.pages[m_activePageIndex];
        LayerNode l = page.layers.takeAt(fromIndex);
        page.layers.insert(toIndex, l);
    });
    Q_EMIT documentChanged();
}

void StudioSession::addLayer(const QString &name)
{
    const PageNode *p = activePage();
    if (!p || name.isEmpty()) {
        return;
    }
    for (const LayerNode &l : p->layers) {
        if (l.name == name) return;
    }
    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &page = doc.pages[m_activePageIndex];
        LayerNode l;
        l.name = name;
        l.visible = true;
        l.opacity = 1.0;
        l.blendMode = LayerBlendMode::Normal;
        l.locked = false;
        l.sortOrder = static_cast<int>(page.layers.size());
        l.id = QStringLiteral("layer-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(12);
        page.layers.append(l);
        doc.history.append(QString("Added layer %1 to %2").arg(name, page.title));
    });
    Q_EMIT documentChanged();
}

void StudioSession::removeLayer(int layerIndex)
{
    const PageNode *p = activePage();
    if (!p || layerIndex < 0 || layerIndex >= p->layers.size()) {
        return;
    }
    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &page = doc.pages[m_activePageIndex];
        const LayerNode removed = page.layers[layerIndex];
        const QString removedName = removed.name;
        const QString removedId = removed.id;
        auto matchesLayer = [&](const QString &itemLayerId, const QString &itemLayerName) {
            if (!removedId.isEmpty() && itemLayerId == removedId) return true;
            return (itemLayerId.isEmpty() || removedId.isEmpty()) && itemLayerName == removedName;
        };
        for (PanelNode &panel : page.panels) {
            for (int i = panel.strokes.size() - 1; i >= 0; --i) {
                if (matchesLayer(panel.strokes[i].layerId, panel.strokes[i].layerName)) panel.strokes.removeAt(i);
            }
            for (int i = panel.objects.size() - 1; i >= 0; --i) {
                if (matchesLayer(panel.objects[i].layerId, panel.objects[i].layerName)) panel.objects.removeAt(i);
            }
            for (int i = panel.balloons.size() - 1; i >= 0; --i) {
                if (!removedId.isEmpty() && panel.balloons[i].layerId == removedId) panel.balloons.removeAt(i);
            }
        }
        for (int i = page.looseStrokes.size() - 1; i >= 0; --i) {
            if (matchesLayer(page.looseStrokes[i].layerId, page.looseStrokes[i].layerName)) page.looseStrokes.removeAt(i);
        }
        for (int i = page.looseBalloons.size() - 1; i >= 0; --i) {
            if (!removedId.isEmpty() && page.looseBalloons[i].layerId == removedId) page.looseBalloons.removeAt(i);
        }
        page.layers.removeAt(layerIndex);
        m_activeObjectIndex = -1;
        m_activeBalloonIndex = -1;
        doc.history.append(QString("Removed layer %1 from %2").arg(removedName, page.title));
    });
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::renameLayer(int layerIndex, const QString &newName)
{
    const PageNode *p = activePage();
    if (!p || layerIndex < 0 || layerIndex >= p->layers.size() || newName.isEmpty() || p->layers[layerIndex].name == newName) {
        return;
    }
    const QString oldName = activePage()->layers[layerIndex].name;
    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &page = doc.pages[m_activePageIndex];
        page.layers[layerIndex].name = newName;
        for (PanelNode &panel : page.panels) {
            for (StrokeNode &stroke : panel.strokes) {
                if (stroke.layerName == oldName) stroke.layerName = newName;
            }
            for (SceneObjectNode &object : panel.objects) {
                if (object.layerName == oldName) object.layerName = newName;
            }
        }
        for (StrokeNode &stroke : page.looseStrokes) {
            if (stroke.layerName == oldName) stroke.layerName = newName;
        }
        doc.history.append(QString("Renamed layer %1 to %2 on %3").arg(oldName, newName, page.title));
    });
    if (m_strokeLayerName == oldName) {
        m_strokeLayerName = newName;
    }
    Q_EMIT documentChanged();
}

void StudioSession::setLayerClipped(int layerIndex, bool clipped)
{
    const PageNode *p = activePage();
    if (!p || layerIndex < 0 || layerIndex >= p->layers.size() || p->layers[layerIndex].clipped == clipped) return;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.pages[m_activePageIndex].layers[layerIndex].clipped = clipped;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setLayerLockTransparency(int layerIndex, bool locked)
{
    const PageNode *p = activePage();
    if (!p || layerIndex < 0 || layerIndex >= p->layers.size() || p->layers[layerIndex].lockTransparency == locked) return;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.pages[m_activePageIndex].layers[layerIndex].lockTransparency = locked;
    });
    Q_EMIT documentChanged();
}

void StudioSession::addLayerGroup(const QString &name)
{
    if (name.trimmed().isEmpty() || !activePage()) return;
    mutateWithUndo([&](ProjectDocument &doc) {
        LayerGroup g;
        g.id = QStringLiteral("grp-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(10);
        g.name = name.trimmed();
        doc.pages[m_activePageIndex].layerGroups.append(g);
        doc.history.append(QStringLiteral("Added layer group %1").arg(g.name));
    });
    Q_EMIT documentChanged();
}

void StudioSession::assignLayerToGroup(int layerIndex, const QString &groupId)
{
    const PageNode *p = activePage();
    if (!p || layerIndex < 0 || layerIndex >= p->layers.size()) return;
    if (p->layers[layerIndex].layerGroupId == groupId) return;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.pages[m_activePageIndex].layers[layerIndex].layerGroupId = groupId;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setLayerGroupVisibility(const QString &groupId, bool visible)
{
    const PageNode *p = activePage();
    if (!p || groupId.isEmpty()) return;
    mutateWithUndo([&](ProjectDocument &doc) {
        for (LayerGroup &g : doc.pages[m_activePageIndex].layerGroups) {
            if (g.id == groupId) {
                g.visible = visible;
                break;
            }
        }
    });
    Q_EMIT documentChanged();
}

void StudioSession::setLayerGroupOpacity(const QString &groupId, qreal opacity)
{
    const PageNode *p = activePage();
    if (!p || groupId.isEmpty()) return;
    const qreal clamped = qBound(0.0, opacity, 1.0);
    mutateWithUndo([&](ProjectDocument &doc) {
        for (LayerGroup &g : doc.pages[m_activePageIndex].layerGroups) {
            if (g.id == groupId) {
                g.opacity = clamped;
                break;
            }
        }
    });
    Q_EMIT documentChanged();
}

bool StudioSession::paintLayerMaskStroke(
    int layerIndex,
    const QString &blobsRoot,
    const QPointF &pageNormA,
    const QPointF &pageNormB,
    qreal radiusNorm,
    bool reveal)
{
    const PageNode *p = activePage();
    if (!p || layerIndex < 0 || layerIndex >= p->layers.size() || blobsRoot.trimmed().isEmpty()) return false;
    const int mw = 512;
    const int mh = 736;
    QImage maskImg;
    const QString existing = p->layers[layerIndex].maskBlobId;
    if (!existing.isEmpty()) {
        const QString exPath = QFileInfo(existing).isAbsolute() ? existing : QDir(blobsRoot).filePath(existing);
        maskImg = Render3D::WicImageCodec::loadFromFile(exPath);
    }
    if (maskImg.isNull() || maskImg.width() != mw || maskImg.height() != mh) {
        maskImg = QImage(mw, mh, QImage::Format_RGBA8888);
        maskImg.fill(Qt::white); // white = fully visible
    } else {
        maskImg = maskImg.convertToFormat(QImage::Format_RGBA8888);
    }
    {
        QPainter mp(&maskImg);
        mp.setRenderHint(QPainter::Antialiasing, true);
        const qreal penW = qMax(2.0, radiusNorm * 2.0 * mw);
        QPen pen(reveal ? Qt::white : Qt::black, penW, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        mp.setPen(pen);
        mp.drawLine(QPointF(pageNormA.x() * mw, pageNormA.y() * mh),
                    QPointF(pageNormB.x() * mw, pageNormB.y() * mh));
        mp.end();
    }
    QByteArray pngBytes;
    if (!Render3D::WicImageCodec::encodePng(maskImg, &pngBytes)) return false;
    const QString blobName = QString::fromLatin1(QCryptographicHash::hash(pngBytes, QCryptographicHash::Sha256).toHex())
        + QStringLiteral(".png");
    QDir().mkpath(blobsRoot);
    const QString fullPath = QDir(blobsRoot).filePath(blobName);
    if (!QFileInfo::exists(fullPath)) {
        QSaveFile out(fullPath);
        if (!out.open(QIODevice::WriteOnly) || out.write(pngBytes) != pngBytes.size() || !out.commit()) {
            return false;
        }
    }
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.pages[m_activePageIndex].layers[layerIndex].maskBlobId = blobName;
    });
    Q_EMIT documentChanged();
    return true;
}


void StudioSession::insertArmedMaterialAt(const QPointF &normalizedPoint)
{
    const MaterialCard *materialPtr = armedMaterial();
    if (!materialPtr) return;
    const MaterialCard material = *materialPtr;
    const int panelIndex = panelIndexAt(normalizedPoint);
    if (panelIndex < 0 || m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) return;

    if (material.category.contains("Panel template", Qt::CaseInsensitive)) {
        applyPanelTemplate(material.name);
        clearArmedMaterial();
        return;
    }

    if (material.category.contains("Balloon", Qt::CaseInsensitive) || material.category.contains("SFX", Qt::CaseInsensitive)) {
        addBalloonToActivePanel(normalizedPoint);
        mutateWithUndo([&](ProjectDocument &doc) {
            PanelNode &panel = doc.pages[m_activePageIndex].panels[m_activePanelIndex];
            if (m_activeBalloonIndex >= 0 && m_activeBalloonIndex < panel.balloons.size()) {
                panel.balloons[m_activeBalloonIndex].styleName = material.name;
                panel.balloons[m_activeBalloonIndex].text = defaultTextForBalloonStyle(material.name);
            }
        }, false);
        clearArmedMaterial();
        return;
    }

    const PanelNode &p0 = m_document.pages[m_activePageIndex].panels[panelIndex];
    const QRectF panelRect = p0.normalizedRect;
    qreal widthFactor = 0.22;
    qreal heightFactor = 0.15;
    if (material.category.contains("Background module", Qt::CaseInsensitive)) {
        widthFactor = 0.42; heightFactor = 0.18;
    } else if (material.category.contains("Background", Qt::CaseInsensitive)) {
        widthFactor = 0.50; heightFactor = 0.22;
    } else if (material.category.contains("Effect", Qt::CaseInsensitive)) {
        widthFactor = 0.18; heightFactor = 0.10;
    }
    const qreal objectWidth = panelRect.width() * widthFactor;
    const qreal objectHeight = panelRect.height() * heightFactor;
    const qreal marginX = panelRect.width() * 0.04;
    const qreal marginY = panelRect.height() * 0.06;
    qreal left = qBound(panelRect.left() + marginX, normalizedPoint.x() - objectWidth * 0.5, panelRect.right() - objectWidth - marginX);
    qreal top = qBound(panelRect.top() + marginY, normalizedPoint.y() - objectHeight * 0.5, panelRect.bottom() - objectHeight - marginY);

    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &page = doc.pages[m_activePageIndex];
        PanelNode &panel = page.panels[panelIndex];
        SceneObjectNode object;
        object.category = material.category;
        object.normalizedRect = QRectF(left, top, objectWidth, objectHeight);
        object.layerName = layerNameForMaterialCategory(material.category);
        object.sourceName = material.name;
        panel.objects.append(object);
        renumberObjects(panel);
        m_activePanelIndex = panelIndex;
        m_activeBalloonIndex = -1;
        m_activeObjectIndex = panel.objects.size() - 1;
        doc.history.append(QString("Placed %1 into %2 on %3").arg(material.name, panel.label, page.title));
    });
    clearArmedMaterial();
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::insertObjectAtPanel(int panelIndex, const SceneObjectNode &object)
{
    const PageNode *p = activePage();
    if (!p || panelIndex < 0 || panelIndex >= p->panels.size()) return;
    const SceneObjectNode objCopy = object;
    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &page = doc.pages[m_activePageIndex];
        PanelNode &panel = page.panels[panelIndex];
        SceneObjectNode obj = objCopy;
        if (obj.id.isEmpty()) {
            obj.id = QString("obj-%1-%2").arg(QDateTime::currentMSecsSinceEpoch()).arg(panelIndex);
        }
        panel.objects.append(obj);
        renumberObjects(panel);
        m_activePanelIndex = panelIndex;
        m_activeObjectIndex = panel.objects.size() - 1;
        m_activeBalloonIndex = -1;
        doc.history.append(QString("Inserted object '%1' into %2").arg(obj.label, panel.label));
    });
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::applyPanelTemplate(const QString &templateName)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }

    if (m_panelTemplateLibrary != nullptr) {
        for (const PanelTemplate &entry : m_panelTemplateLibrary->all()) {
            if (entry.name == templateName) {
                applyPanelTemplateFromLibrary(entry.id);
                return;
            }
        }
    }

    QList<PanelNode> templatePanels = panelsForTemplate(templateName);
    if (templatePanels.isEmpty()) {
        return;
    }
    pushUndoSnapshot();
    PageNode &page = m_document.pages[m_activePageIndex];
    page.templateLabel = templateName;
    page.templateLibraryId = QString();
    page.templateCustomized = false;
    page.panels = templatePanels;
    renumberPanels(page);
    m_activePanelIndex = 0;
    m_activeBalloonIndex = -1;
    m_activeObjectIndex = -1;
    m_document.history.append(QString("Applied %1 panel template to %2").arg(templateName, page.title));
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

bool StudioSession::applyPanelTemplateByNameFallback(const QString &templateName)
{
    Q_UNUSED(templateName);
    return false;
}

void StudioSession::applyPanelTemplateFromLibrary(const QString &templateId)
{
    if (m_panelTemplateLibrary == nullptr) {
        return;
    }
    const PanelTemplate *entry = m_panelTemplateLibrary->byId(templateId);
    if (entry == nullptr) {
        return;
    }
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }

    pushUndoSnapshot();
    PageNode &page = m_document.pages[m_activePageIndex];
    page.templateLabel = entry->name;
    page.templateLibraryId = entry->id;
    page.templateCustomized = false;
    refillPanelsFromTemplate(*entry, false);
    m_document.history.append(QString("Applied %1 panel template to %2").arg(entry->name, page.title));

    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::refillPanelsFromTemplate(const PanelTemplate &templateEntry, bool customized)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }
    PageNode &page = m_document.pages[m_activePageIndex];

    for (PanelNode &panel : page.panels) {
        const QRectF pr = panel.normalizedRect.normalized();
        for (StrokeNode stroke : panel.strokes) {
            if (stroke.coordSpace != QLatin1String("pageNorm") && pr.width() > 1e-6 && pr.height() > 1e-6) {
                for (StrokePoint &pt : stroke.points) {
                    pt.position = StrokeGeometry::panelLocalToPageNorm(pt.position, pr);
                }
                stroke.coordSpace = QStringLiteral("pageNorm");
                stroke.normalizedRect = StrokeGeometry::localBBoxFromPoints(stroke.points, 0.005, 0.005);
            }
            page.looseStrokes.append(std::move(stroke));
        }
        for (const SpeechBalloonNode &balloon : panel.balloons) {
            page.looseBalloons.append(balloon);
        }
    }

    QList<PanelNode> basePanels = panelsForTemplateEntry(templateEntry);
    page.panels = applyGutterToPanels(basePanels, templateEntry.gutter, page.looseStrokes, page.looseBalloons);
    renumberPanels(page);
    page.templateCustomized = customized;
    m_activePanelIndex = 0;
    m_activeBalloonIndex = -1;
    m_activeObjectIndex = -1;
}

void StudioSession::moveSelectedPanelContentToLoose(int panelIndex)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }
    const PageNode &pc = m_document.pages[m_activePageIndex];
    if (panelIndex < 0 || panelIndex >= pc.panels.size()) {
        return;
    }
    const QRectF panelRect = pc.panels[panelIndex].normalizedRect;
    const QList<StrokeNode> srcStrokes = pc.panels[panelIndex].strokes;
    const QList<SpeechBalloonNode> srcBalloons = pc.panels[panelIndex].balloons;

    QList<StrokeNode> converted;
    converted.reserve(srcStrokes.size());
    for (const StrokeNode &stroke : srcStrokes) {
        StrokeNode ls = stroke;
        ls.coordSpace = QStringLiteral("pageNorm");
        for (StrokePoint &pt : ls.points) {
            pt.position = StrokeGeometry::panelLocalToPageNorm(pt.position, panelRect);
        }
        ls.normalizedRect = ls.points.isEmpty() ? QRectF() : StrokeGeometry::localBBoxFromPoints(ls.points, 0.01 * panelRect.width(), 0.01 * panelRect.height());
        converted.append(ls);
    }

    PageNode &page = m_document.pages[m_activePageIndex];
    for (const StrokeNode &ls : converted) {
        page.looseStrokes.append(ls);
    }
    for (const SpeechBalloonNode &balloon : srcBalloons) {
        page.looseBalloons.append(balloon);
    }
    PanelNode &targetPanel = page.panels[panelIndex];
    targetPanel.strokes.clear();
    targetPanel.balloons.clear();
}

void StudioSession::attachPanelTemplateLibrary(PanelTemplateLibrary *library)
{
    m_panelTemplateLibrary = library;
}

void StudioSession::attachBalloonStyleLibrary(BalloonStyleLibrary *library)
{
    m_balloonStyleLibrary = library;
}

bool StudioSession::applyBalloonStyleFromLibrary(const QString &id)
{
    if (m_balloonStyleLibrary == nullptr) {
        return false;
    }
    const BalloonStyle *style = m_balloonStyleLibrary->byId(id);
    if (style == nullptr) {
        return false;
    }
    const PageNode *page = activePage();
    const PanelNode *panel = activePanel();
    if (page == nullptr || panel == nullptr) {
        return false;
    }
    if (m_activeBalloonIndex < 0 || m_activeBalloonIndex >= panel->balloons.size()) {
        return false;
    }

    pushUndoSnapshot();
    PanelNode &p = m_document.pages[m_activePageIndex].panels[m_activePanelIndex];
    SpeechBalloonNode &b = p.balloons[m_activeBalloonIndex];
    b.styleLibraryId = style->id;
    b.styleName = style->name;
    b.styleCustomized = false;
    b.borderWidthOverride = -1.0;
    b.cornerRadiusOverride = -1.0;
    b.shapeOverride = -1;
    b.tailPositionOverride = -1;
    b.tailSizeOverride = -1.0;
    b.dashedOverrideSet = false;
    b.dashedOverride = false;
    b.fillColorOverride.clear();
    b.borderColorOverride.clear();
    m_document.history.append(QString("Applied %1 balloon style to %2/%3")
                                  .arg(style->name, page->title, p.label));
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
    return true;
}

bool StudioSession::applyBalloonStyleToAllOnPage(const QString &id)
{
    if (m_balloonStyleLibrary == nullptr) {
        return false;
    }
    const BalloonStyle *style = m_balloonStyleLibrary->byId(id);
    if (style == nullptr) {
        return false;
    }
    const PageNode *page = activePage();
    if (page == nullptr) {
        return false;
    }

    pushUndoSnapshot();
    PageNode &p = m_document.pages[m_activePageIndex];
    int count = 0;
    for (PanelNode &panel : p.panels) {
        for (SpeechBalloonNode &b : panel.balloons) {
            b.styleLibraryId = style->id;
            b.styleName = style->name;
            b.styleCustomized = false;
            b.borderWidthOverride = -1.0;
            b.cornerRadiusOverride = -1.0;
            b.shapeOverride = -1;
            b.tailPositionOverride = -1;
            b.tailSizeOverride = -1.0;
            b.dashedOverrideSet = false;
            b.dashedOverride = false;
            b.fillColorOverride.clear();
            b.borderColorOverride.clear();
            ++count;
        }
    }
    m_document.history.append(QString("Applied %1 balloon style to all (%2) on %3")
                                  .arg(style->name).arg(count).arg(p.title));
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
    return count > 0;
}

namespace {
void markBalloonCustomized(SpeechBalloonNode &b)
{
    b.styleCustomized = true;
}
}

void StudioSession::resetActiveBalloonStyleOverrides()
{
    SpeechBalloonNode *b = const_cast<SpeechBalloonNode *>(activeBalloon());
    if (b == nullptr) {
        return;
    }
    pushUndoSnapshot();
    PanelNode &p = m_document.pages[m_activePageIndex].panels[m_activePanelIndex];
    SpeechBalloonNode &target = p.balloons[m_activeBalloonIndex];
    target.borderWidthOverride = -1.0;
    target.cornerRadiusOverride = -1.0;
    target.shapeOverride = -1;
    target.tailPositionOverride = -1;
    target.tailSizeOverride = -1.0;
    target.dashedOverrideSet = false;
    target.dashedOverride = false;
    target.fillColorOverride.clear();
    target.borderColorOverride.clear();
    target.styleCustomized = false;
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonBorderWidth(qreal width)
{
    SpeechBalloonNode *b = const_cast<SpeechBalloonNode *>(activeBalloon());
    if (b == nullptr) return;
    pushUndoSnapshot();
    SpeechBalloonNode &target = m_document.pages[m_activePageIndex].panels[m_activePanelIndex].balloons[m_activeBalloonIndex];
    target.borderWidthOverride = qBound(0.001, width, 0.020);
    markBalloonCustomized(target);
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonCornerRadius(qreal radius)
{
    SpeechBalloonNode *b = const_cast<SpeechBalloonNode *>(activeBalloon());
    if (b == nullptr) return;
    pushUndoSnapshot();
    SpeechBalloonNode &target = m_document.pages[m_activePageIndex].panels[m_activePanelIndex].balloons[m_activeBalloonIndex];
    target.cornerRadiusOverride = qBound(0.0, radius, 0.30);
    markBalloonCustomized(target);
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonShape(BalloonShape shape)
{
    SpeechBalloonNode *b = const_cast<SpeechBalloonNode *>(activeBalloon());
    if (b == nullptr) return;
    pushUndoSnapshot();
    SpeechBalloonNode &target = m_document.pages[m_activePageIndex].panels[m_activePanelIndex].balloons[m_activeBalloonIndex];
    target.shapeOverride = static_cast<int>(shape);
    markBalloonCustomized(target);
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonTailPosition(BalloonTailPosition pos)
{
    SpeechBalloonNode *b = const_cast<SpeechBalloonNode *>(activeBalloon());
    if (b == nullptr) return;
    pushUndoSnapshot();
    SpeechBalloonNode &target = m_document.pages[m_activePageIndex].panels[m_activePanelIndex].balloons[m_activeBalloonIndex];
    target.tailPositionOverride = static_cast<int>(pos);
    markBalloonCustomized(target);
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonDashed(bool dashed)
{
    SpeechBalloonNode *b = const_cast<SpeechBalloonNode *>(activeBalloon());
    if (b == nullptr) return;
    pushUndoSnapshot();
    SpeechBalloonNode &target = m_document.pages[m_activePageIndex].panels[m_activePanelIndex].balloons[m_activeBalloonIndex];
    target.dashedOverride = dashed;
    target.dashedOverrideSet = true;
    markBalloonCustomized(target);
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonFillColor(const QString &color)
{
    SpeechBalloonNode *b = const_cast<SpeechBalloonNode *>(activeBalloon());
    if (b == nullptr) return;
    pushUndoSnapshot();
    SpeechBalloonNode &target = m_document.pages[m_activePageIndex].panels[m_activePanelIndex].balloons[m_activeBalloonIndex];
    target.fillColorOverride = color;
    markBalloonCustomized(target);
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonBorderColor(const QString &color)
{
    SpeechBalloonNode *b = const_cast<SpeechBalloonNode *>(activeBalloon());
    if (b == nullptr) return;
    pushUndoSnapshot();
    SpeechBalloonNode &target = m_document.pages[m_activePageIndex].panels[m_activePanelIndex].balloons[m_activeBalloonIndex];
    target.borderColorOverride = color;
    markBalloonCustomized(target);
    Q_EMIT documentChanged();
}

BalloonStyle StudioSession::saveCurrentBalloonStyleAsCustom(const QString &name, const QStringList &tags)
{
    if (m_balloonStyleLibrary == nullptr) {
        return BalloonStyle{};
    }
    const SpeechBalloonNode *b = activeBalloon();
    if (b == nullptr) {
        return BalloonStyle{};
    }
    const PageNode *page = activePage();
    if (page == nullptr) {
        return BalloonStyle{};
    }

    BalloonStyle source;
    if (!b->styleLibraryId.isEmpty()) {
        const BalloonStyle *existing = m_balloonStyleLibrary->byId(b->styleLibraryId);
        if (existing) {
            source = *existing;
        }
    }
    if (source.id.isEmpty()) {
        source.id = QStringLiteral("fallback-speech-v1");
        source.name = QStringLiteral("Speech (rounded)");
        source.category = QStringLiteral("Speech");
        source.shape = BalloonShape::Rounded;
        source.borderWidth = 0.004;
        source.cornerRadius = 0.03;
        source.tailPosition = BalloonTailPosition::Auto;
        source.tailSize = 0.10;
        source.dashed = false;
        source.fillColor = QStringLiteral("white");
        source.borderColor = QStringLiteral("black");
    }
    if (b->borderWidthOverride > 0) source.borderWidth = b->borderWidthOverride;
    if (b->cornerRadiusOverride >= 0) source.cornerRadius = b->cornerRadiusOverride;
    if (b->shapeOverride >= 0) source.shape = static_cast<BalloonShape>(b->shapeOverride);
    if (b->tailPositionOverride >= 0) source.tailPosition = static_cast<BalloonTailPosition>(b->tailPositionOverride);
    if (b->tailSizeOverride >= 0) source.tailSize = b->tailSizeOverride;
    if (b->dashedOverrideSet) source.dashed = b->dashedOverride;
    if (!b->fillColorOverride.isEmpty()) source.fillColor = b->fillColorOverride;
    if (!b->borderColorOverride.isEmpty()) source.borderColor = b->borderColorOverride;

    BalloonStyle saved = m_balloonStyleLibrary->saveAsCustom(source, name, tags);
    if (!saved.id.isEmpty()) {
        m_document.history.append(QString("Saved balloon style '%1' as custom").arg(name));
        Q_EMIT documentChanged();
    }
    return saved;
}

void StudioSession::attachScreentoneLibrary(ScreentoneLibrary *library)
{
    m_screentoneLibrary = library;
}

namespace {
void applyToneFromStyleToPanel(PanelNode &panel, const ScreentoneStyle &style, const QString &fallbackPresetName)
{
    panel.toneStyleLibraryId = style.id;
    panel.tonePreset = fallbackPresetName.isEmpty() ? style.name : fallbackPresetName;
    panel.toneCustomized = false;
    panel.toneDensity = -1.0;
    panel.toneAngle = -1.0;
    panel.toneScale = -1.0;
    panel.toneColor.clear();
}
}

bool StudioSession::applyScreentoneFromLibrary(const QString &id)
{
    if (m_screentoneLibrary == nullptr) return false;
    const ScreentoneStyle *style = m_screentoneLibrary->byId(id);
    if (style == nullptr) return false;
    const PageNode *page = activePage();
    if (page == nullptr) return false;
    if (m_activePanelIndex < 0 || m_activePanelIndex >= page->panels.size()) return false;

    pushUndoSnapshot();
    PanelNode &panel = m_document.pages[m_activePageIndex].panels[m_activePanelIndex];
    applyToneFromStyleToPanel(panel, *style, QString());
    m_document.history.append(QString("Applied %1 screentone to %2/%3")
                                  .arg(style->name, page->title, panel.label));
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
    return true;
}

bool StudioSession::applyScreentoneToAllOnPage(const QString &id)
{
    if (m_screentoneLibrary == nullptr) return false;
    const ScreentoneStyle *style = m_screentoneLibrary->byId(id);
    if (style == nullptr) return false;
    const PageNode *page = activePage();
    if (page == nullptr) return false;

    pushUndoSnapshot();
    PageNode &p = m_document.pages[m_activePageIndex];
    int count = 0;
    for (PanelNode &panel : p.panels) {
        applyToneFromStyleToPanel(panel, *style, QString());
        ++count;
    }
    m_document.history.append(QString("Applied %1 screentone to all (%2) on %3")
                                  .arg(style->name).arg(count).arg(p.title));
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
    return count > 0;
}

void StudioSession::resetActiveToneOverrides()
{
    const PanelNode *panel = activePanel();
    if (panel == nullptr) return;
    pushUndoSnapshot();
    PanelNode &target = m_document.pages[m_activePageIndex].panels[m_activePanelIndex];
    target.toneCustomized = false;
    target.toneDensity = -1.0;
    target.toneAngle = -1.0;
    target.toneScale = -1.0;
    target.toneColor.clear();
    Q_EMIT documentChanged();
}

void StudioSession::setActiveToneDensity(qreal density)
{
    const PanelNode *panel = activePanel();
    if (panel == nullptr) return;
    pushUndoSnapshot();
    PanelNode &target = m_document.pages[m_activePageIndex].panels[m_activePanelIndex];
    target.toneDensity = qBound(0.05, density, 1.0);
    target.toneCustomized = true;
    Q_EMIT documentChanged();
}

void StudioSession::setActiveToneAngle(qreal angle)
{
    const PanelNode *panel = activePanel();
    if (panel == nullptr) return;
    pushUndoSnapshot();
    PanelNode &target = m_document.pages[m_activePageIndex].panels[m_activePanelIndex];
    target.toneAngle = angle;
    target.toneCustomized = true;
    Q_EMIT documentChanged();
}

void StudioSession::setActiveToneScale(qreal scale)
{
    const PanelNode *panel = activePanel();
    if (panel == nullptr) return;
    pushUndoSnapshot();
    PanelNode &target = m_document.pages[m_activePageIndex].panels[m_activePanelIndex];
    target.toneScale = qBound(0.5, scale, 4.0);
    target.toneCustomized = true;
    Q_EMIT documentChanged();
}

void StudioSession::setActiveToneColor(const QString &color)
{
    const PanelNode *panel = activePanel();
    if (panel == nullptr) return;
    pushUndoSnapshot();
    PanelNode &target = m_document.pages[m_activePageIndex].panels[m_activePanelIndex];
    target.toneColor = color;
    target.toneCustomized = true;
    Q_EMIT documentChanged();
}

ScreentoneStyle StudioSession::saveCurrentToneAsCustom(const QString &name, const QStringList &tags)
{
    if (m_screentoneLibrary == nullptr) return ScreentoneStyle{};
    const PanelNode *panel = activePanel();
    if (panel == nullptr) return ScreentoneStyle{};
    const PageNode *page = activePage();
    if (page == nullptr) return ScreentoneStyle{};

    ScreentoneStyle source;
    if (!panel->toneStyleLibraryId.isEmpty()) {
        const ScreentoneStyle *existing = m_screentoneLibrary->byId(panel->toneStyleLibraryId);
        if (existing) source = *existing;
    }
    if (source.id.isEmpty()) {
        source.id = QStringLiteral("fallback-dots-v1");
        source.name = QStringLiteral("Light dots");
        source.category = QStringLiteral("Dots");
        source.pattern = ScreentonePattern::Dots;
        source.density = 0.35;
        source.angle = 0.0;
        source.scale = 1.0;
        source.color = QStringLiteral("#1a1410");
    }
    if (panel->toneDensity >= 0) source.density = panel->toneDensity;
    if (panel->toneAngle >= 0) source.angle = panel->toneAngle;
    if (panel->toneScale >= 0) source.scale = panel->toneScale;
    if (!panel->toneColor.isEmpty()) source.color = panel->toneColor;

    ScreentoneStyle saved = m_screentoneLibrary->saveAsCustom(source, name, tags);
    if (!saved.id.isEmpty()) {
        m_document.history.append(QString("Saved screentone '%1' as custom").arg(name));
        Q_EMIT documentChanged();
    }
    return saved;
}

void StudioSession::enterTemplateEditMode()
{
    if (m_templateEditMode) {
        return;
    }
    m_templateEditMode = true;
    m_activeTool = StudioTool::Select;
    Q_EMIT toolChanged();
    Q_EMIT documentChanged();
}

void StudioSession::exitTemplateEditMode()
{
    if (!m_templateEditMode) {
        return;
    }
    m_templateEditMode = false;
    Q_EMIT toolChanged();
    Q_EMIT documentChanged();
}

bool StudioSession::isTemplateEditMode() const
{
    return m_templateEditMode;
}

void StudioSession::markTemplateCustomized()
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }
    PageNode &page = m_document.pages[m_activePageIndex];
    if (!page.templateCustomized) {
        page.templateCustomized = true;
        Q_EMIT documentChanged();
    }
}

void StudioSession::setTemplateGutter(qreal gutter)
{
    if (!m_templateEditMode || m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }
    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &page = doc.pages[m_activePageIndex];
        QList<PanelNode> basePanels;
        for (const PanelNode &panel : page.panels) {
            basePanels.append(panel);
        }
        page.panels = applyGutterToPanels(basePanels, gutter, page.looseStrokes, page.looseBalloons);
        page.templateCustomized = true;
    });
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::addTemplatePanel(const QRectF &normalizedRect)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }
    if (!m_templateEditMode) {
        return;
    }
    pushUndoSnapshot();
    PageNode &page = m_document.pages[m_activePageIndex];

    PanelNode panel;
    panel.id = QString("panel-%1").arg(page.panels.size() + 1);
    panel.label = QString("Panel %1").arg(page.panels.size() + 1);
    panel.normalizedRect = clampRectToBounds(normalizedRect, QRectF(0.02, 0.02, 0.96, 0.96), 0.05, 0.05);
    panel.beat = "Custom panel beat pending.";
    panel.camera = "Camera pending.";
    panel.dialogue = "Dialogue pending.";
    panel.finishHint = "New panel from template edit mode.";
    page.panels.append(panel);

    page.templateCustomized = true;
    m_activePanelIndex = page.panels.size() - 1;
    m_activeBalloonIndex = -1;
    m_activeObjectIndex = -1;
    m_document.history.append(QString("Added new panel to %1").arg(page.title));
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::deleteActiveTemplatePanel()
{
    if (!m_templateEditMode || m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }
    const PageNode &pc = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= pc.panels.size() || pc.panels.size() <= 1) {
        return;
    }
    mutateWithUndo([&](ProjectDocument &doc) {
        moveSelectedPanelContentToLoose(m_activePanelIndex);
        PageNode &page = doc.pages[m_activePageIndex];
        const QString label = page.panels[m_activePanelIndex].label;
        page.panels.removeAt(m_activePanelIndex);
        renumberPanels(page);
        page.templateCustomized = true;
        m_activePanelIndex = qBound(0, m_activePanelIndex, page.panels.size() - 1);
        m_activeBalloonIndex = -1;
        m_activeObjectIndex = -1;
        doc.history.append(QString("Removed %1 from %2 (content preserved as loose)").arg(label, page.title));
    });
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

PanelTemplate StudioSession::saveCurrentAsCustom(const QString &name, const QStringList &tags)
{
    if (m_panelTemplateLibrary == nullptr) {
        return PanelTemplate{};
    }
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return PanelTemplate{};
    }
    PageNode &page = m_document.pages[m_activePageIndex];

    PanelTemplate base;
    base.name = name.trimmed().isEmpty() ? QStringLiteral("Custom layout") : name.trimmed();
    base.category = QStringLiteral("Custom");
    base.gutter = 0.02;
    for (int index = 0; index < page.panels.size(); ++index) {
        const PanelNode &panel = page.panels[index];
        PanelTemplatePanel tplPanel;
        tplPanel.id = QString("p%1").arg(index + 1);
        tplPanel.label = panel.label;
        tplPanel.normalizedRect = panel.normalizedRect;
        tplPanel.beat = panel.beat;
        tplPanel.camera = panel.camera;
        tplPanel.dialogue = panel.dialogue;
        tplPanel.finishHint = panel.finishHint;
        base.panels.append(tplPanel);
    }
    base.gutter = 0.02;

    PanelTemplate saved = m_panelTemplateLibrary->saveAsCustom(base, base.name, tags);
    if (!saved.id.isEmpty()) {
        page.templateLibraryId = saved.id;
        page.templateLabel = saved.name;
        page.templateCustomized = false;
        m_document.history.append(QString("Saved custom panel template '%1'").arg(saved.name));
        Q_EMIT documentChanged();
    }
    return saved;
}

void StudioSession::deleteSelection()
{
    const PageNode *pageCheck = activePage();
    if (!pageCheck || m_activePanelIndex < 0 || m_activePanelIndex >= pageCheck->panels.size()) {
        return;
    }
    bool changed = false;
    const int undoBefore = static_cast<int>(m_undoStack.size());
    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &page = doc.pages[m_activePageIndex];
        PanelNode &panel = page.panels[m_activePanelIndex];
        if (m_activeObjectIndex >= 0 && m_activeObjectIndex < panel.objects.size()) {
            if (isLayerLockedForItem(page, panel.objects[m_activeObjectIndex].layerId, panel.objects[m_activeObjectIndex].layerName)) {
                return;
            }
            const QString label = panel.objects[m_activeObjectIndex].sourceName;
            panel.objects.removeAt(m_activeObjectIndex);
            renumberObjects(panel);
            m_activeObjectIndex = -1;
            doc.history.append(QString("Removed %1 from %2 on %3").arg(label, panel.label, page.title));
            changed = true;
        } else if (m_activeBalloonIndex >= 0 && m_activeBalloonIndex < panel.balloons.size()) {
            if (isLayerLockedForItem(page, panel.balloons[m_activeBalloonIndex].layerId, QString())) {
                return;
            }
            const QString label = panel.balloons[m_activeBalloonIndex].label;
            panel.balloons.removeAt(m_activeBalloonIndex);
            renumberBalloons(panel);
            panel.dialogue = panel.balloons.isEmpty() ? QString("Dialogue pending.") : QString("%1 balloon(s) staged").arg(panel.balloons.size());
            m_activeBalloonIndex = -1;
            doc.history.append(QString("Removed %1 from %2 on %3").arg(label, panel.label, page.title));
            changed = true;
        } else if (page.panels.size() > 1) {
            const QString label = panel.label;
            page.panels.removeAt(m_activePanelIndex);
            renumberPanels(page);
            m_activePanelIndex = qBound(0, m_activePanelIndex, qMax(0, page.panels.size() - 1));
            m_activeBalloonIndex = -1;
            m_activeObjectIndex = -1;
            doc.history.append(QString("Removed %1 from %2").arg(label, page.title));
            changed = true;
        }
    });
    if (!changed) {
        if (m_undoStack.size() > undoBefore) {
            m_undoStack.removeLast();
        }
        return;
    }
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::resizeSelectedPanelTo(const QRectF &normalizedRect)
{
    const PageNode *p = activePage();
    if (!p || m_activePanelIndex < 0 || m_activePanelIndex >= p->panels.size()) return;
    const QRectF resized = clampRectToBounds(normalizedRect, QRectF(0.02, 0.02, 0.96, 0.96), 0.05, 0.05);
    if (p->panels[m_activePanelIndex].normalizedRect == resized) return;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.pages[m_activePageIndex].panels[m_activePanelIndex].normalizedRect = resized;
    });
    Q_EMIT documentChanged();
}

void StudioSession::resizeSelectedBalloonTo(const QRectF &normalizedRect)
{
    const PageNode *lp = activePage();
    if (lp && m_activePanelIndex >= 0 && m_activePanelIndex < lp->panels.size() && m_activeBalloonIndex >= 0
        && m_activeBalloonIndex < lp->panels[m_activePanelIndex].balloons.size()
        && isLayerLockedForItem(*lp, lp->panels[m_activePanelIndex].balloons[m_activeBalloonIndex].layerId, QString())) return;

    const PageNode *p = activePage();
    if (!p || m_activePanelIndex < 0 || m_activePanelIndex >= p->panels.size()) return;
    const PanelNode &pn = p->panels[m_activePanelIndex];
    if (m_activeBalloonIndex < 0 || m_activeBalloonIndex >= pn.balloons.size()) return;
    const QRectF resized = clampRectToBounds(normalizedRect, pn.normalizedRect, 0.04, 0.03, 0.01);
    const QPointF oldTail = pn.balloons[m_activeBalloonIndex].tailAnchor;
    const qreal tailX = qBound(pn.normalizedRect.left(), oldTail.x(), pn.normalizedRect.right());
    const qreal tailY = qBound(pn.normalizedRect.top(), oldTail.y(), pn.normalizedRect.bottom());
    const QPointF newTail(tailX, tailY);
    if (pn.balloons[m_activeBalloonIndex].normalizedRect == resized && oldTail == newTail) return;
    mutateWithUndo([&](ProjectDocument &doc) {
        SpeechBalloonNode &b = doc.pages[m_activePageIndex].panels[m_activePanelIndex].balloons[m_activeBalloonIndex];
        b.normalizedRect = resized;
        b.tailAnchor = newTail;
    });
    Q_EMIT documentChanged();
}

void StudioSession::resizeSelectedObjectTo(const QRectF &normalizedRect)
{
    const PageNode *lp = activePage();
    if (lp && m_activePanelIndex >= 0 && m_activePanelIndex < lp->panels.size() && m_activeObjectIndex >= 0
        && m_activeObjectIndex < lp->panels[m_activePanelIndex].objects.size()
        && isLayerLockedForItem(*lp, lp->panels[m_activePanelIndex].objects[m_activeObjectIndex].layerId, lp->panels[m_activePanelIndex].objects[m_activeObjectIndex].layerName)) return;

    const PageNode *p = activePage();
    if (!p || m_activePanelIndex < 0 || m_activePanelIndex >= p->panels.size()) return;
    const PanelNode &pn = p->panels[m_activePanelIndex];
    if (m_activeObjectIndex < 0 || m_activeObjectIndex >= pn.objects.size()) return;
    const QRectF resized = clampRectToBounds(normalizedRect, pn.normalizedRect, 0.04, 0.03, 0.01);
    if (pn.objects[m_activeObjectIndex].normalizedRect == resized) return;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.pages[m_activePageIndex].panels[m_activePanelIndex].objects[m_activeObjectIndex].normalizedRect = resized;
    });
    Q_EMIT documentChanged();
}

void StudioSession::nudgeSelection(const QPointF &delta)
{
    if (activeObject() != nullptr) {
        moveSelectedObjectBy(delta);
        return;
    }
    if (activeBalloon() != nullptr) {
        moveSelectedBalloonBy(delta);
    }
}

void StudioSession::moveSelectedBalloonTailTo(const QPointF &normalizedPoint)
{
    const PageNode *p = activePage();
    if (!p || m_activePanelIndex < 0 || m_activePanelIndex >= p->panels.size()) return;
    const PanelNode &pn = p->panels[m_activePanelIndex];
    if (m_activeBalloonIndex < 0 || m_activeBalloonIndex >= pn.balloons.size()) return;
    const QPointF movedTail(
        qBound(pn.normalizedRect.left(), normalizedPoint.x(), pn.normalizedRect.right()),
        qBound(pn.normalizedRect.top(), normalizedPoint.y(), pn.normalizedRect.bottom()));
    if (pn.balloons[m_activeBalloonIndex].tailAnchor == movedTail) return;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.pages[m_activePageIndex].panels[m_activePanelIndex].balloons[m_activeBalloonIndex].tailAnchor = movedTail;
    });
    Q_EMIT documentChanged();
}

void StudioSession::bringSelectedObjectForward()
{
    const PageNode *p = activePage();
    if (!p || m_activePanelIndex < 0 || m_activePanelIndex >= p->panels.size()) return;
    const PanelNode &pn = p->panels[m_activePanelIndex];
    if (m_activeObjectIndex < 0 || m_activeObjectIndex >= pn.objects.size() - 1) return;
    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &page = doc.pages[m_activePageIndex];
        PanelNode &panel = page.panels[m_activePanelIndex];
        const QString sourceName = panel.objects[m_activeObjectIndex].sourceName;
        panel.objects.move(m_activeObjectIndex, m_activeObjectIndex + 1);
        ++m_activeObjectIndex;
        renumberObjects(panel);
        doc.history.append(QString("Brought %1 forward in %2 on %3").arg(sourceName, panel.label, page.title));
    });
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::sendSelectedObjectBackward()
{
    const PageNode *p = activePage();
    if (!p || m_activePanelIndex < 0 || m_activePanelIndex >= p->panels.size()) return;
    const PanelNode &pn = p->panels[m_activePanelIndex];
    if (m_activeObjectIndex <= 0 || m_activeObjectIndex >= pn.objects.size()) return;
    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &page = doc.pages[m_activePageIndex];
        PanelNode &panel = page.panels[m_activePanelIndex];
        const QString sourceName = panel.objects[m_activeObjectIndex].sourceName;
        panel.objects.move(m_activeObjectIndex, m_activeObjectIndex - 1);
        --m_activeObjectIndex;
        renumberObjects(panel);
        doc.history.append(QString("Sent %1 backward in %2 on %3").arg(sourceName, panel.label, page.title));
    });
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::moveSelectedObjectBy(const QPointF &delta)
{
    const PageNode *lp = activePage();
    if (lp && m_activePanelIndex >= 0 && m_activePanelIndex < lp->panels.size() && m_activeObjectIndex >= 0
        && m_activeObjectIndex < lp->panels[m_activePanelIndex].objects.size()
        && isLayerLockedForItem(*lp, lp->panels[m_activePanelIndex].objects[m_activeObjectIndex].layerId, lp->panels[m_activePanelIndex].objects[m_activeObjectIndex].layerName)) return;

    const PageNode *p = activePage();
    if (!p || m_activePanelIndex < 0 || m_activePanelIndex >= p->panels.size()) return;
    const PanelNode &pn = p->panels[m_activePanelIndex];
    if (m_activeObjectIndex < 0 || m_activeObjectIndex >= pn.objects.size()) return;
    QRectF moved = pn.objects[m_activeObjectIndex].normalizedRect.translated(delta);
    const qreal minX = pn.normalizedRect.left() + 0.01;
    const qreal minY = pn.normalizedRect.top() + 0.01;
    const qreal maxX = pn.normalizedRect.right() - moved.width() - 0.01;
    const qreal maxY = pn.normalizedRect.bottom() - moved.height() - 0.01;
    moved.moveLeft(qBound(minX, moved.left(), maxX));
    moved.moveTop(qBound(minY, moved.top(), maxY));
    if (moved == pn.objects[m_activeObjectIndex].normalizedRect) return;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.pages[m_activePageIndex].panels[m_activePanelIndex].objects[m_activeObjectIndex].normalizedRect = moved;
    });
    Q_EMIT documentChanged();
}

void StudioSession::moveSelectedBalloonBy(const QPointF &delta)
{
    const PageNode *lp = activePage();
    if (lp && m_activePanelIndex >= 0 && m_activePanelIndex < lp->panels.size() && m_activeBalloonIndex >= 0
        && m_activeBalloonIndex < lp->panels[m_activePanelIndex].balloons.size()
        && isLayerLockedForItem(*lp, lp->panels[m_activePanelIndex].balloons[m_activeBalloonIndex].layerId, QString())) return;

    const PageNode *p = activePage();
    if (!p || m_activePanelIndex < 0 || m_activePanelIndex >= p->panels.size()) return;
    const PanelNode &pn = p->panels[m_activePanelIndex];
    if (m_activeBalloonIndex < 0 || m_activeBalloonIndex >= pn.balloons.size()) return;
    const SpeechBalloonNode oldB = pn.balloons[m_activeBalloonIndex];
    QRectF moved = oldB.normalizedRect.translated(delta);
    const qreal minX = pn.normalizedRect.left() + 0.01;
    const qreal minY = pn.normalizedRect.top() + 0.01;
    const qreal maxX = pn.normalizedRect.right() - moved.width() - 0.01;
    const qreal maxY = pn.normalizedRect.bottom() - moved.height() - 0.01;
    moved.moveLeft(qBound(minX, moved.left(), maxX));
    moved.moveTop(qBound(minY, moved.top(), maxY));
    const QPointF offset = moved.topLeft() - oldB.normalizedRect.topLeft();
    if (offset.isNull()) return;
    const QPointF movedTail = oldB.tailAnchor + offset;
    const QPointF clampedTail(
        qBound(pn.normalizedRect.left(), movedTail.x(), pn.normalizedRect.right()),
        qBound(pn.normalizedRect.top(), movedTail.y(), pn.normalizedRect.bottom()));
    mutateWithUndo([&](ProjectDocument &doc) {
        SpeechBalloonNode &b = doc.pages[m_activePageIndex].panels[m_activePanelIndex].balloons[m_activeBalloonIndex];
        b.normalizedRect = moved;
        b.tailAnchor = clampedTail;
    });
    Q_EMIT documentChanged();
}

void StudioSession::updateSelectedText(const QString &text)
{
    const PageNode *p = activePage();
    if (!p || m_activePanelIndex < 0 || m_activePanelIndex >= p->panels.size()) return;
    const PanelNode &pn = p->panels[m_activePanelIndex];
    const bool hasBalloon = (m_activeBalloonIndex >= 0 && m_activeBalloonIndex < pn.balloons.size());
    if (hasBalloon) {
        if (pn.balloons[m_activeBalloonIndex].text == text) return;
        mutateWithUndo([&](ProjectDocument &doc) {
            PageNode &page = doc.pages[m_activePageIndex];
            SpeechBalloonNode &b = page.panels[m_activePanelIndex].balloons[m_activeBalloonIndex];
            const QString label = b.label;
            b.text = text;
            doc.history.append(QString("Edited %1 on %2").arg(label, page.title));
        });
    } else {
        if (pn.dialogue == text) return;
        mutateWithUndo([&](ProjectDocument &doc) {
            PageNode &page = doc.pages[m_activePageIndex];
            PanelNode &panel = page.panels[m_activePanelIndex];
            panel.dialogue = text;
            doc.history.append(QString("Updated dialogue note for %1 on %2").arg(panel.label, page.title));
        });
    }
    Q_EMIT documentChanged();
}

void StudioSession::pinSnapshot(const QString &snapshotId)
{
    if (snapshotId.isEmpty()) {
        return;
    }

    for (const SnapshotCard &card : m_document.snapshots) {
        if (card.label == snapshotId) {
            return;
        }
    }

    pushUndoSnapshot();
    SnapshotCard card;
    card.label = snapshotId;
    card.state = QStringLiteral("pinned");
    m_document.snapshots.append(card);
    m_document.history.append(QString("Pinned snapshot '%1'").arg(snapshotId));
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::removeSnapshotCard(const QString &snapshotId)
{
    if (snapshotId.isEmpty()) {
        return;
    }

    for (int index = m_document.snapshots.size() - 1; index >= 0; --index) {
        if (m_document.snapshots[index].label == snapshotId) {
            pushUndoSnapshot();
            m_document.snapshots.removeAt(index);
            m_document.history.append(QString("Removed snapshot '%1' from list").arg(snapshotId));
            Q_EMIT documentChanged();
            Q_EMIT selectionChanged();
            return;
        }
    }
}

void StudioSession::selectPage(int index)
{
    if (index < 0 || index >= m_document.pages.size() || index == m_activePageIndex) {
        return;
    }

    m_activePageIndex = index;
    m_activePanelIndex = 0;
    m_activeBalloonIndex = -1;
    m_activeObjectIndex = -1;

    Q_EMIT selectionChanged();
}

void StudioSession::selectPanel(int index)
{
    const PageNode *page = activePage();
    if (page == nullptr || index < 0 || index >= page->panels.size()) {
        return;
    }

    if (index == m_activePanelIndex && m_activeBalloonIndex == -1) {
        const bool hadObjectSelection = m_activeObjectIndex != -1;
        m_activeObjectIndex = -1;
        if (hadObjectSelection) {
            Q_EMIT selectionChanged();
        }
        return;
    }

    m_activePanelIndex = index;
    m_activeBalloonIndex = -1;
    m_activeObjectIndex = -1;
    Q_EMIT selectionChanged();
}

void StudioSession::selectBalloon(int panelIndex, int balloonIndex)
{
    const PageNode *page = activePage();
    if (page == nullptr || panelIndex < 0 || panelIndex >= page->panels.size()) {
        return;
    }

    const PanelNode &panel = page->panels[panelIndex];
    if (balloonIndex < 0 || balloonIndex >= panel.balloons.size()) {
        return;
    }

    if (m_activePanelIndex == panelIndex && m_activeBalloonIndex == balloonIndex) {
        return;
    }

    m_activePanelIndex = panelIndex;
    m_activeBalloonIndex = balloonIndex;
    m_activeObjectIndex = -1;
    Q_EMIT selectionChanged();
}

void StudioSession::selectObject(int panelIndex, int objectIndex)
{
    const PageNode *page = activePage();
    if (page == nullptr || panelIndex < 0 || panelIndex >= page->panels.size()) {
        return;
    }

    const PanelNode &panel = page->panels[panelIndex];
    if (objectIndex < 0 || objectIndex >= panel.objects.size()) {
        return;
    }

    if (m_activePanelIndex == panelIndex && m_activeObjectIndex == objectIndex) {
        return;
    }

    m_activePanelIndex = panelIndex;
    m_activeBalloonIndex = -1;
    m_activeObjectIndex = objectIndex;
    Q_EMIT selectionChanged();
}

void StudioSession::selectPanelAt(const QPointF &normalizedPoint)
{
    const int index = panelIndexAt(normalizedPoint);
    if (index >= 0) {
        selectPanel(index);
    }
}


void StudioSession::beginStroke(const QString &tool, const QColor &color, qreal baseWidth, const QString &layerName, qreal pressureCurve)
{
    const PageNode *pg = activePage();
    const QString effectiveLayer = layerName.isEmpty() ? m_strokeLayerName : layerName;
    if (pg && isLayerLockedForItem(*pg, QString(), effectiveLayer)) {
        m_inProgressStroke = StrokeNode{};
        return;
    }
    m_inProgressStroke = StrokeNode{};
    m_inProgressStroke.id = QStringLiteral("stroke-%1").arg(QDateTime::currentMSecsSinceEpoch());
    m_inProgressStroke.tool = tool;
    m_inProgressStroke.color = color;
    m_inProgressStroke.baseWidth = qMax(0.5, baseWidth);
    m_inProgressStroke.widthMm = StrokeGeometry::legacyPxToMm(baseWidth);
    m_inProgressStroke.pressureCurve = qMax(0.1, qMin(5.0, pressureCurve));
    if (!m_document.toolState.brushPresets.isEmpty()
        && m_document.toolState.activeBrushPresetIndex >= 0
        && m_document.toolState.activeBrushPresetIndex < m_document.toolState.brushPresets.size()) {
        const BrushPreset &bp = m_document.toolState.brushPresets[m_document.toolState.activeBrushPresetIndex];
        m_inProgressStroke.opacity = qBound(0.05, bp.opacity * bp.flow, 1.0);
        m_inProgressStroke.pressureSize = bp.pressureSize;
        m_inProgressStroke.pressureOpacity = bp.pressureOpacity || bp.pressureFlow;
        if (bp.maxWidth > 0.05) {
            m_inProgressStroke.minWidthFactor = qBound(0.05, bp.minWidth / bp.maxWidth, 1.0);
        }
        m_inProgressStroke.analogGrain = qBound(0.0, bp.analogGrain, 1.0);
        m_inProgressStroke.brushPresetId = bp.id;
    }
    m_inProgressStroke.layerName = effectiveLayer;
    m_inProgressStroke.coordSpace = QStringLiteral("panelNorm");
    if (pg) {
        for (const LayerNode &l : pg->layers) {
            if (l.name.compare(effectiveLayer, Qt::CaseInsensitive) == 0) {
                m_inProgressStroke.layerId = l.id;
                m_inProgressStroke.layerName = l.name;
                break;
            }
        }
    }
}

void StudioSession::appendStrokePoint(const QPointF &normalizedPoint, qreal pressure)
{
    if (m_inProgressStroke.id.isEmpty()) {
        return;
    }
    const qreal clampedPressure = qBound(0.05, pressure, 1.0);
    m_inProgressStroke.points.append(StrokePoint(normalizedPoint, clampedPressure));
    if (m_inProgressStroke.points.size() == 1) {
        m_inProgressStroke.normalizedRect = QRectF(normalizedPoint, normalizedPoint);
    } else {
        const QPointF &p = normalizedPoint;
        if (p.x() < m_inProgressStroke.normalizedRect.left()) {
            m_inProgressStroke.normalizedRect.setLeft(p.x());
        }
        if (p.x() > m_inProgressStroke.normalizedRect.right()) {
            m_inProgressStroke.normalizedRect.setRight(p.x());
        }
        if (p.y() < m_inProgressStroke.normalizedRect.top()) {
            m_inProgressStroke.normalizedRect.setTop(p.y());
        }
        if (p.y() > m_inProgressStroke.normalizedRect.bottom()) {
            m_inProgressStroke.normalizedRect.setBottom(p.y());
        }
    }
}

StrokeNode StudioSession::endStroke()
{
    if (m_inProgressStroke.id.isEmpty() || m_inProgressStroke.points.isEmpty()) {
        m_inProgressStroke = StrokeNode{};
        return m_inProgressStroke;
    }
    const PageNode *pageCheck = activePage();
    if (!pageCheck || m_activePanelIndex < 0 || m_activePanelIndex >= pageCheck->panels.size()) {
        m_inProgressStroke = StrokeNode{};
        return m_inProgressStroke;
    }

    StrokeNode working = m_inProgressStroke;
    working.coordSpace = QStringLiteral("panelNorm");
    const PanelNode &panelConst = pageCheck->panels[m_activePanelIndex];

    if (working.tool == QLatin1String("Eraser") && m_vectorEraseMode) {
        const qreal radius = std::clamp(working.baseWidth * 0.0022, 0.006, 0.035);
        /* Partition panel strokes so Vector Eraser NEVER modifies locked, hidden, or other-layer strokes */
        const LayerNode *activeLayer = nullptr;
        for (const LayerNode &ln : pageCheck->layers) {
            if (ln.name == working.layerName) { activeLayer = &ln; break; }
        }
        const bool activeLayerEditable = !activeLayer || (activeLayer->visible && !activeLayer->locked);
        VectorEraseResult panelRes;
        QList<StrokeNode> mergedPanel;
        if (activeLayerEditable) {
            QList<StrokeNode> editable;
            QList<StrokeNode> untouched;
            for (const StrokeNode &s : panelConst.strokes) {
                if (s.layerName == working.layerName) {
                    editable.append(s);
                } else {
                    untouched.append(s);
                }
            }
            panelRes = VectorEraser::eraseAtIntersection(editable, working, radius);
            if (panelRes.modified()) {
                mergedPanel = untouched;
                mergedPanel.append(editable);
            }
        }
        /* Always check loose strokes independently with page-normalized radius */
        StrokeNode eraserPage = working;
        for (StrokePoint &pt : eraserPage.points) {
            pt.position = StrokeGeometry::panelLocalToPageNorm(pt.position, panelConst.normalizedRect);
        }
        const qreal prScale = qMax(panelConst.normalizedRect.width(), panelConst.normalizedRect.height());
        const qreal looseRadius = std::clamp(radius * (prScale > 0.05 ? prScale : 0.5), 0.004, 0.025);
        QList<StrokeNode> editableLoose;
        QList<StrokeNode> untouchedLoose;
        for (const StrokeNode &s : pageCheck->looseStrokes) {
            if (activeLayerEditable && s.layerName == working.layerName) {
                editableLoose.append(s);
            } else {
                untouchedLoose.append(s);
            }
        }
        const VectorEraseResult looseRes = activeLayerEditable
            ? VectorEraser::eraseAtIntersection(editableLoose, eraserPage, looseRadius)
            : VectorEraseResult{};
        if (panelRes.modified() || looseRes.modified()) {
            mutateWithUndo([&](ProjectDocument &doc) {
                if (panelRes.modified()) {
                    PanelNode &target = doc.pages[m_activePageIndex].panels[m_activePanelIndex];
                    target.strokes = mergedPanel;
                }
                if (looseRes.modified()) {
                    QList<StrokeNode> mergedLoose = untouchedLoose;
                    mergedLoose.append(editableLoose);
                    doc.pages[m_activePageIndex].looseStrokes = mergedLoose;
                }
                doc.history.append(QStringLiteral("Vector erase on %1 (removed=%2 trimmed=%3 split=%4)")
                    .arg(panelConst.label)
                    .arg(panelRes.strokesRemoved + looseRes.strokesRemoved)
                    .arg(panelRes.strokesTrimmed + looseRes.strokesTrimmed)
                    .arg(panelRes.strokesSplit + looseRes.strokesSplit));
            });
        }
        m_inProgressStroke = StrokeNode{};
        Q_EMIT documentChanged();
        return working;
    }

    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &page = doc.pages[m_activePageIndex];
        bool layerExists = false;
        QString foundLayerId;
        for (const LayerNode &layer : page.layers) {
            if (layer.name == working.layerName) {
                layerExists = true;
                foundLayerId = layer.id;
                break;
            }
        }
        if (!layerExists) {
            LayerNode nl;
            nl.name = working.layerName;
            nl.visible = true;
            nl.id = QStringLiteral("layer-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(12);
            foundLayerId = nl.id;
            page.layers.append(nl);
        }
        PanelNode &panel = page.panels[m_activePanelIndex];
        StrokeNode toAdd = working;
        toAdd.layerId = foundLayerId;
        toAdd.coordSpace = QStringLiteral("panelNorm");
        const qreal panelMmW = panel.normalizedRect.width() * doc.pageSpec.trimWidthMm;
        const qreal panelMmH = panel.normalizedRect.height() * doc.pageSpec.trimHeightMm;
        const qreal padX = (toAdd.widthMm > 0.0 && panelMmW > 1e-4) ? (0.5 * toAdd.widthMm / panelMmW) : 0.005;
        const qreal padY = (toAdd.widthMm > 0.0 && panelMmH > 1e-4) ? (0.5 * toAdd.widthMm / panelMmH) : 0.005;
        toAdd.normalizedRect = StrokeGeometry::localBBoxFromPoints(toAdd.points, padX, padY);
        panel.strokes.append(toAdd);
        doc.history.append(QString("Drew %1 stroke on %2 with %3 (%4 pts)")
            .arg(toAdd.tool, panel.label, toAdd.layerName)
            .arg(toAdd.points.size()));
    });
    m_inProgressStroke = StrokeNode{};
    Q_EMIT documentChanged();
    return working;
}

void StudioSession::cancelStroke()
{
    m_inProgressStroke = StrokeNode{};
}

bool StudioSession::deleteStrokeAt(int pageIndex, int panelIndex, int strokeIndex)
{
    if (pageIndex < 0 || pageIndex >= m_document.pages.size()) {
        return false;
    }
    const PageNode &page = m_document.pages[pageIndex];
    if (panelIndex < 0 || panelIndex >= page.panels.size()) {
        return false;
    }
    const PanelNode &panel = page.panels[panelIndex];
    if (strokeIndex < 0 || strokeIndex >= panel.strokes.size()) {
        return false;
    }
    captureUndoPoint();
    PanelNode &detachedPanel = m_document.pages[pageIndex].panels[panelIndex];
    const StrokeNode removed = detachedPanel.strokes.takeAt(strokeIndex);
    m_document.history.append(QString("Erased %1 stroke on %2 (%3 pts)")
        .arg(removed.tool, detachedPanel.label)
        .arg(removed.points.size()));
    Q_EMIT documentChanged();
    return true;
}

int StudioSession::simplifyStroke(int pageIndex, int panelIndex, int strokeIndex, qreal tolerance)
{
    if (pageIndex < 0 || pageIndex >= m_document.pages.size() || tolerance <= 0.0) return 0;
    const PageNode &page = m_document.pages[pageIndex];
    if (panelIndex < 0 || panelIndex >= page.panels.size()) return 0;
    const PanelNode &panel = page.panels[panelIndex];
    if (strokeIndex < 0 || strokeIndex >= panel.strokes.size() || panel.strokes[strokeIndex].points.size() < 3) return 0;
    const StrokeNode original = panel.strokes[strokeIndex];
    const StrokeNode reduced = StrokeEngine::simplifyStroke(original, tolerance);
    const int removed = original.points.size() - reduced.points.size();
    if (removed <= 0) return 0;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.pages[pageIndex].panels[panelIndex].strokes[strokeIndex] = reduced;
    });
    Q_EMIT documentChanged();
    return removed;
}

int StudioSession::simplifyActivePanelStrokes(qreal tolerance)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size() || tolerance <= 0.0) return 0;
    const PageNode &pc = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= pc.panels.size()) return 0;
    int totalRemoved = 0;
    int affectedStrokes = 0;
    QVector<QPair<int, int>> candidates;
    const int pi = m_activePanelIndex;
    for (int si = 0; si < pc.panels[pi].strokes.size(); ++si) {
        const StrokeNode &st = pc.panels[pi].strokes[si];
        if (st.points.size() < 3) continue;
        const QList<StrokePoint> reduced = StrokeEngine::simplify(st.points, tolerance);
        if (st.points.size() - reduced.size() > 0) {
            totalRemoved += (st.points.size() - reduced.size());
            ++affectedStrokes;
            candidates.append({pi, si});
        }
    }
    if (totalRemoved == 0) return 0;
    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &page = doc.pages[m_activePageIndex];
        for (const auto &c : candidates) {
            StrokeNode &st = page.panels[c.first].strokes[c.second];
            st = StrokeEngine::simplifyStroke(st, tolerance);
        }
        doc.history.append(QString("Simplified %1 stroke(s) on page %2, removed %3 point(s) (tol=%4)")
            .arg(affectedStrokes).arg(m_activePageIndex + 1).arg(totalRemoved).arg(tolerance, 0, 'f', 4));
    });
    Q_EMIT documentChanged();
    return totalRemoved;
}

const StrokeNode &StudioSession::inProgressStroke() const
{
    return m_inProgressStroke;
}

void StudioSession::setStrokeTool(StudioTool tool)
{
    QString strokeToolName;
    switch (tool) {
    case StudioTool::Pencil:
        strokeToolName = QStringLiteral("Pencil");
        break;
    case StudioTool::Ink:
        strokeToolName = QStringLiteral("Ink");
        break;
    case StudioTool::Eraser:
        strokeToolName = QStringLiteral("Eraser");
        break;
    default:
        return;
    }
    if (!m_inProgressStroke.id.isEmpty()) {
        m_inProgressStroke.tool = strokeToolName;
    }
}

void StudioSession::setStrokeColor(const QColor &color)
{
    if (!color.isValid()) {
        return;
    }
    m_strokeColor = color;
    if (!m_inProgressStroke.id.isEmpty()) {
        m_inProgressStroke.color = color;
    }
}

void StudioSession::setStrokeWidth(qreal width)
{
    m_strokeWidth = qMax(0.5, width);
    if (!m_inProgressStroke.id.isEmpty()) {
        m_inProgressStroke.baseWidth = m_strokeWidth;
    }
}

void StudioSession::setStrokeLayerName(const QString &layerName)
{
    if (layerName.isEmpty()) {
        return;
    }
    m_strokeLayerName = layerName;
    if (!m_inProgressStroke.id.isEmpty()) {
        m_inProgressStroke.layerName = layerName;
    }
}

// Brush presets
QList<BrushPreset> StudioSession::brushPresets() const
{
    return m_document.toolState.brushPresets;
}

int StudioSession::activeBrushPresetIndex() const
{
    return m_document.toolState.activeBrushPresetIndex;
}

void StudioSession::setActiveBrushPresetIndex(int index)
{
    if (index < 0 || index >= m_document.toolState.brushPresets.size()) {
        return;
    }
    m_document.toolState.activeBrushPresetIndex = index;
    const BrushPreset &preset = m_document.toolState.brushPresets[index];
    m_strokeColor = preset.color;
    m_strokeWidth = preset.baseWidth;
    if (!m_inProgressStroke.id.isEmpty()) {
        m_inProgressStroke.tool = preset.tool;
        m_inProgressStroke.color = preset.color;
        m_inProgressStroke.baseWidth = preset.baseWidth;
        m_inProgressStroke.pressureCurve = preset.pressureCurve;
    }
}

void StudioSession::addBrushPreset(const BrushPreset &preset)
{
    m_document.toolState.brushPresets.append(preset);
}

void StudioSession::removeBrushPreset(int index)
{
    if (index < 0 || index >= m_document.toolState.brushPresets.size()) {
        return;
    }
    m_document.toolState.brushPresets.removeAt(index);
    if (m_document.toolState.activeBrushPresetIndex >= m_document.toolState.brushPresets.size()) {
        m_document.toolState.activeBrushPresetIndex = qMax(0, m_document.toolState.brushPresets.size() - 1);
    }
}

void StudioSession::updateBrushPreset(int index, const BrushPreset &preset)
{
    if (index < 0 || index >= m_document.toolState.brushPresets.size()) {
        return;
    }
    m_document.toolState.brushPresets[index] = preset;
}

BrushPreset StudioSession::activeBrushPreset() const
{
    const int index = m_document.toolState.activeBrushPresetIndex;
    if (index >= 0 && index < m_document.toolState.brushPresets.size()) {
        return m_document.toolState.brushPresets[index];
    }
    return BrushPreset{};
}

// Selection
namespace
{

QJsonObject clipRectToJson(const QRectF &r)
{
    return QJsonObject{{"x", r.x()}, {"y", r.y()}, {"width", r.width()}, {"height", r.height()}};
}

QRectF clipRectFromJson(const QJsonObject &o)
{
    return QRectF(o["x"].toDouble(), o["y"].toDouble(), o["width"].toDouble(), o["height"].toDouble());
}

bool clipItemInSelection(const SelectionState &sel, const QRectF &itemRect)
{
    const QRectF r = sel.normalizedRect.normalized();
    if (sel.mode == SelectionMode::Lasso && sel.normalizedPath.size() >= 3) {
        QPainterPath path;
        path.moveTo(sel.normalizedPath.first());
        for (int i = 1; i < sel.normalizedPath.size(); ++i) {
            path.lineTo(sel.normalizedPath[i]);
        }
        path.closeSubpath();
        return path.intersects(itemRect) || path.contains(itemRect.center());
    }
    return r.intersects(itemRect);
}

QRectF strokePageNormBBox(const StrokeNode &st, const QRectF &panelNormRect)
{
    QRectF local = st.normalizedRect.isValid() && !st.normalizedRect.isEmpty()
        ? st.normalizedRect
        : StrokeGeometry::localBBoxFromPoints(st.points, 0.005, 0.005);
    if (local.width() < 0.004 || local.height() < 0.004) {
        local.adjust(-0.005, -0.005, 0.005, 0.005);
    }
    return StrokeGeometry::panelBBoxToPageNorm(local, panelNormRect);
}

void collectTargetItemIds(
    const ProjectDocument &doc,
    int pageIdx,
    int defaultPanelIdx,
    const SelectionState &sel,
    int activeObjIdx,
    int activeBalloonIdx,
    bool skipLocked,
    int &outPanelIdx,
    QStringList &sIds,
    QStringList &oIds,
    QStringList &bIds)
{
    sIds.clear(); oIds.clear(); bIds.clear();
    outPanelIdx = defaultPanelIdx;
    if (pageIdx < 0 || pageIdx >= doc.pages.size()) return;
    const PageNode &page = doc.pages[pageIdx];
    int panelIdx = (sel.active && sel.selectionPanelIndex >= 0 && sel.selectionPanelIndex < page.panels.size())
        ? sel.selectionPanelIndex : defaultPanelIdx;
    if (panelIdx < 0 || panelIdx >= page.panels.size()) return;
    const PanelNode &panel = page.panels[panelIdx];

    if (sel.active && sel.closed) {
        for (const StrokeNode &st : panel.strokes) {
            if (skipLocked && isLayerLockedForItem(page, st.layerId, st.layerName)) continue;
            if (clipItemInSelection(sel, strokePageNormBBox(st, panel.normalizedRect))) sIds.append(st.id);
        }
        for (const SceneObjectNode &o : panel.objects) {
            if (skipLocked && isLayerLockedForItem(page, o.layerId, o.layerName)) continue;
            if (clipItemInSelection(sel, o.normalizedRect)) oIds.append(o.id);
        }
        for (const SpeechBalloonNode &b : panel.balloons) {
            if (skipLocked && isLayerLockedForItem(page, b.layerId, QString())) continue;
            if (clipItemInSelection(sel, b.normalizedRect)) bIds.append(b.id);
        }
        if (!sIds.isEmpty() || !oIds.isEmpty() || !bIds.isEmpty()) {
            outPanelIdx = panelIdx;
            return;
        }
    }

    /* Single-item fallback when user has clicked an object/balloon rather than marquee-selected */
    if (activeObjIdx >= 0 && activeObjIdx < panel.objects.size()) {
        const SceneObjectNode &o = panel.objects[activeObjIdx];
        if (!skipLocked || !isLayerLockedForItem(page, o.layerId, o.layerName)) oIds.append(o.id);
    } else if (activeBalloonIdx >= 0 && activeBalloonIdx < panel.balloons.size()) {
        const SpeechBalloonNode &b = panel.balloons[activeBalloonIdx];
        if (!skipLocked || !isLayerLockedForItem(page, b.layerId, QString())) bIds.append(b.id);
    }
    outPanelIdx = panelIdx;
}

QJsonObject strokeClipToJson(const StrokeNode &s)
{
    QJsonArray pts;
    for (const StrokePoint &p : s.points) {
        pts.append(QJsonObject{{"x", p.position.x()}, {"y", p.position.y()}, {"pressure", p.pressure}});
    }
    return QJsonObject{
        {"tool", s.tool}, {"brushPresetId", s.brushPresetId}, {"layerName", s.layerName}, {"color", s.color.name(QColor::HexArgb)},
        {"baseWidth", s.baseWidth}, {"widthMm", s.widthMm}, {"pressureCurve", s.pressureCurve},
        {"opacity", s.opacity}, {"pressureSize", s.pressureSize},
        {"pressureOpacity", s.pressureOpacity}, {"minWidthFactor", s.minWidthFactor},
        {"analogGrain", s.analogGrain},
        {"points", pts}
    };
}

StrokeNode strokeClipFromJson(const QJsonObject &o)
{
    StrokeNode s;
    s.tool = o["tool"].toString(QStringLiteral("Ink"));
    s.brushPresetId = o["brushPresetId"].toString();
    s.layerName = o["layerName"].toString(QStringLiteral("Drawing"));
    s.color = QColor(o["color"].toString(QStringLiteral("#1a1410")));
    s.baseWidth = o["baseWidth"].toDouble(2.0);
    s.widthMm = o["widthMm"].toDouble(0.0);
    s.pressureCurve = o["pressureCurve"].toDouble(1.0);
    s.opacity = o["opacity"].toDouble(1.0);
    s.pressureSize = o["pressureSize"].toBool(true);
    s.pressureOpacity = o["pressureOpacity"].toBool(false);
    s.minWidthFactor = o["minWidthFactor"].toDouble(0.25);
    s.analogGrain = qBound(0.0, o["analogGrain"].toDouble(0.0), 1.0);
    for (const QJsonValue &v : o["points"].toArray()) {
        const QJsonObject p = v.toObject();
        s.points.append(StrokePoint(QPointF(p["x"].toDouble(), p["y"].toDouble()), p["pressure"].toDouble(1.0)));
    }
    s.coordSpace = QStringLiteral("panelNorm");
    s.normalizedRect = StrokeGeometry::localBBoxFromPoints(s.points, 0.01, 0.01);
    return s;
}

QJsonObject objectClipToJson(const SceneObjectNode &o)
{
    QJsonObject j = clipRectToJson(o.normalizedRect);
    j["label"] = o.label; j["category"] = o.category; j["layerName"] = o.layerName;
    j["sourceName"] = o.sourceName; j["depth"] = o.depth; j["rotation"] = o.rotation;
    j["scale"] = o.scale; j["opacity"] = o.opacity; j["materialAssetId"] = o.materialAssetId;
    return j;
}

SceneObjectNode objectClipFromJson(const QJsonObject &j)
{
    SceneObjectNode o;
    o.label = j["label"].toString(); o.category = j["category"].toString();
    o.layerName = j["layerName"].toString(QStringLiteral("Drawing"));
    o.normalizedRect = clipRectFromJson(j);
    o.sourceName = j["sourceName"].toString(); o.depth = j["depth"].toInt();
    o.rotation = j["rotation"].toDouble(); o.scale = j["scale"].toDouble(1.0);
    o.opacity = j["opacity"].toDouble(1.0); o.materialAssetId = j["materialAssetId"].toString();
    return o;
}

QJsonObject balloonClipToJson(const SpeechBalloonNode &b)
{
    QJsonObject j = clipRectToJson(b.normalizedRect);
    j["label"] = b.label; j["text"] = b.text; j["tailX"] = b.tailAnchor.x(); j["tailY"] = b.tailAnchor.y();
    j["styleName"] = b.styleName; j["styleLibraryId"] = b.styleLibraryId; j["styleCustomized"] = b.styleCustomized;
    j["borderWidthOverride"] = b.borderWidthOverride; j["cornerRadiusOverride"] = b.cornerRadiusOverride;
    j["shapeOverride"] = b.shapeOverride; j["tailPositionOverride"] = b.tailPositionOverride;
    j["tailSizeOverride"] = b.tailSizeOverride; j["dashedOverride"] = b.dashedOverride; j["dashedOverrideSet"] = b.dashedOverrideSet;
    j["fillColorOverride"] = b.fillColorOverride; j["borderColorOverride"] = b.borderColorOverride;
    j["textStyleLibraryId"] = b.textStyleLibraryId; j["textCustomized"] = b.textCustomized;
    j["textFontFamilyOverride"] = b.textFontFamilyOverride; j["textFontSizeOverride"] = b.textFontSizeOverride;
    j["textBoldOverride"] = b.textBoldOverride; j["textBoldOverrideSet"] = b.textBoldOverrideSet;
    j["textItalicOverride"] = b.textItalicOverride; j["textItalicOverrideSet"] = b.textItalicOverrideSet;
    j["textColorOverride"] = b.textColorOverride; j["textLetterSpacingOverride"] = b.textLetterSpacingOverride;
    j["rubyEnabled"] = b.rubyEnabled; j["rubyText"] = b.rubyText;
    j["textOutlineWidth"] = b.textOutlineWidth; j["textOutlineColor"] = b.textOutlineColor;
    j["autoFitText"] = b.autoFitText; j["verticalText"] = b.verticalText;
    return j;
}

SpeechBalloonNode balloonClipFromJson(const QJsonObject &j)
{
    SpeechBalloonNode b;
    b.label = j["label"].toString(); b.text = j["text"].toString();
    b.normalizedRect = clipRectFromJson(j); b.tailAnchor = QPointF(j["tailX"].toDouble(), j["tailY"].toDouble());
    b.styleName = j["styleName"].toString(); b.styleLibraryId = j["styleLibraryId"].toString();
    b.styleCustomized = j["styleCustomized"].toBool(false);
    b.borderWidthOverride = j["borderWidthOverride"].toDouble(-1.0); b.cornerRadiusOverride = j["cornerRadiusOverride"].toDouble(-1.0);
    b.shapeOverride = j["shapeOverride"].toInt(-1); b.tailPositionOverride = j["tailPositionOverride"].toInt(-1);
    b.tailSizeOverride = j["tailSizeOverride"].toDouble(-1.0); b.dashedOverride = j["dashedOverride"].toBool(false);
    b.dashedOverrideSet = j["dashedOverrideSet"].toBool(false);
    b.fillColorOverride = j["fillColorOverride"].toString(); b.borderColorOverride = j["borderColorOverride"].toString();
    b.textStyleLibraryId = j["textStyleLibraryId"].toString(); b.textCustomized = j["textCustomized"].toBool(false);
    b.textFontFamilyOverride = j["textFontFamilyOverride"].toString(); b.textFontSizeOverride = j["textFontSizeOverride"].toInt(-1);
    b.textBoldOverride = j["textBoldOverride"].toBool(false); b.textBoldOverrideSet = j["textBoldOverrideSet"].toBool(false);
    b.textItalicOverride = j["textItalicOverride"].toBool(false); b.textItalicOverrideSet = j["textItalicOverrideSet"].toBool(false);
    b.textColorOverride = j["textColorOverride"].toString(); b.textLetterSpacingOverride = j["textLetterSpacingOverride"].toDouble(-999.0);
    b.rubyEnabled = j["rubyEnabled"].toBool(false); b.rubyText = j["rubyText"].toString();
    b.textOutlineWidth = j["textOutlineWidth"].toDouble(0.0); b.textOutlineColor = j["textOutlineColor"].toString();
    b.autoFitText = j["autoFitText"].toBool(false); b.verticalText = j["verticalText"].toBool(false);
    return b;
}

int deleteItemsByIdLists(ProjectDocument &doc, int pageIdx, int panelIdx,
                         const QStringList &sIds, const QStringList &oIds, const QStringList &bIds)
{
    if (pageIdx < 0 || pageIdx >= doc.pages.size()) return 0;
    PageNode &page = doc.pages[pageIdx];
    if (panelIdx < 0 || panelIdx >= page.panels.size()) return 0;
    PanelNode &panel = page.panels[panelIdx];
    int removed = 0;
    for (int i = panel.strokes.size() - 1; i >= 0; --i) {
        if (sIds.contains(panel.strokes[i].id)
            && !isLayerLockedForItem(page, panel.strokes[i].layerId, panel.strokes[i].layerName)) {
            panel.strokes.removeAt(i);
            ++removed;
        }
    }
    for (int i = panel.objects.size() - 1; i >= 0; --i) {
        if (oIds.contains(panel.objects[i].id)
            && !isLayerLockedForItem(page, panel.objects[i].layerId, panel.objects[i].layerName)) {
            panel.objects.removeAt(i);
            ++removed;
        }
    }
    for (int i = panel.balloons.size() - 1; i >= 0; --i) {
        if (bIds.contains(panel.balloons[i].id)
            && !isLayerLockedForItem(page, panel.balloons[i].layerId, QString())) {
            panel.balloons.removeAt(i);
            ++removed;
        }
    }
    return removed;
}

} // namespace

void StudioSession::beginSelection(SelectionMode mode, const QPointF &normalizedPoint)
{
    m_document.toolState.selectionState = SelectionState{};
    m_document.toolState.selectionState.active = true;
    m_document.toolState.selectionState.mode = mode;
    m_document.toolState.selectionState.normalizedPath.append(normalizedPoint);
    m_document.toolState.selectionState.normalizedRect = QRectF(normalizedPoint, QSizeF(0, 0));
}

void StudioSession::updateSelection(const QPointF &normalizedPoint)
{
    if (!m_document.toolState.selectionState.active) {
        return;
    }
    m_document.toolState.selectionState.normalizedPath.append(normalizedPoint);
    m_document.toolState.selectionState.normalizedRect = QPolygonF(m_document.toolState.selectionState.normalizedPath).boundingRect();
}

void StudioSession::endSelection()
{
    if (!m_document.toolState.selectionState.active) {
        return;
    }
    SelectionState sel = m_document.toolState.selectionState;
    sel.closed = true;
    sel.normalizedRect = QPolygonF(sel.normalizedPath).boundingRect();
    int targetPanel = -1;
    QStringList sIds, oIds, bIds;
    collectTargetItemIds(m_document, m_activePageIndex, m_activePanelIndex, sel, -1, -1, true,
                         targetPanel, sIds, oIds, bIds);
    sel.selectionPanelIndex = targetPanel;
    sel.selectedStrokeIds = sIds;
    sel.selectedObjectIds = oIds;
    sel.selectedBalloonIds = bIds;
    m_document.toolState.selectionState = sel;
    Q_EMIT selectionChanged();
}

void StudioSession::clearSelection()
{
    m_document.toolState.selectionState = SelectionState{};
    Q_EMIT selectionChanged();
}

bool StudioSession::hasSelection() const
{
    return m_document.toolState.selectionState.active && m_document.toolState.selectionState.closed;
}

SelectionState StudioSession::selectionState() const
{
    return m_document.toolState.selectionState;
}

void StudioSession::moveSelection(const QPointF &normalizedOffset)
{
    const SelectionState sel = m_document.toolState.selectionState;
    if (!hasSelection()) return;
    const qreal dx = normalizedOffset.x();
    const qreal dy = normalizedOffset.y();
    if (qAbs(dx) < 1e-9 && qAbs(dy) < 1e-9) return;

    int targetPanel = -1;
    QStringList sIds, oIds, bIds;
    collectTargetItemIds(m_document, m_activePageIndex, m_activePanelIndex, sel, -1, -1, false,
                         targetPanel, sIds, oIds, bIds);
    if (sIds.isEmpty() && oIds.isEmpty() && bIds.isEmpty()) return;

    const int pageIdx = m_activePageIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        if (pageIdx < 0 || pageIdx >= doc.pages.size() || targetPanel < 0 || targetPanel >= doc.pages[pageIdx].panels.size()) return;
        PageNode &page = doc.pages[pageIdx];
        PanelNode &panel = page.panels[targetPanel];
        const qreal pw = qMax(1e-6, panel.normalizedRect.width());
        const qreal ph = qMax(1e-6, panel.normalizedRect.height());
        for (StrokeNode &st : panel.strokes) {
            if (sIds.contains(st.id) && !isLayerLockedForItem(page, st.layerId, st.layerName)) {
                for (StrokePoint &pt : st.points) {
                    pt.position.rx() += dx / pw;
                    pt.position.ry() += dy / ph;
                }
                st.normalizedRect.translate(dx / pw, dy / ph);
            }
        }
        for (SceneObjectNode &o : panel.objects) {
            if (oIds.contains(o.id) && !isLayerLockedForItem(page, o.layerId, o.layerName)) {
                o.normalizedRect.translate(dx, dy);
            }
        }
        for (SpeechBalloonNode &b : panel.balloons) {
            if (bIds.contains(b.id) && !isLayerLockedForItem(page, b.layerId, QString())) {
                b.normalizedRect.translate(dx, dy);
                b.tailAnchor += QPointF(dx, dy);
            }
        }
        SelectionState &tsel = doc.toolState.selectionState;
        tsel.normalizedRect.translate(dx, dy);
        for (int i = 0; i < tsel.normalizedPath.size(); ++i) {
            tsel.normalizedPath[i] += QPointF(dx, dy);
        }
    });
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::deleteSelectedRegion()
{
    if (!hasSelection()) return;
    int targetPanel = -1;
    QStringList sIds, oIds, bIds;
    collectTargetItemIds(m_document, m_activePageIndex, m_activePanelIndex, m_document.toolState.selectionState, -1, -1, false,
                         targetPanel, sIds, oIds, bIds);
    if (sIds.isEmpty() && oIds.isEmpty() && bIds.isEmpty()) return;
    const int pageIdx = m_activePageIndex;
    int removed = 0;
    const int undoBefore = static_cast<int>(m_undoStack.size());
    mutateWithUndo([&](ProjectDocument &doc) {
        removed = deleteItemsByIdLists(doc, pageIdx, targetPanel, sIds, oIds, bIds);
        doc.toolState.selectionState = SelectionState{};
    });
    if (removed == 0) {
        while (m_undoStack.size() > undoBefore) m_undoStack.removeLast();
        return;
    }
    m_activeObjectIndex = -1;
    m_activeBalloonIndex = -1;
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

QJsonObject StudioSession::serializeSelectionForClipboard() const
{
    int targetPanel = -1;
    QStringList sIds, oIds, bIds;
    collectTargetItemIds(m_document, m_activePageIndex, m_activePanelIndex, m_document.toolState.selectionState,
                         m_activeObjectIndex, m_activeBalloonIndex, false,
                         targetPanel, sIds, oIds, bIds);
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()
        || targetPanel < 0 || targetPanel >= m_document.pages[m_activePageIndex].panels.size()) {
        return QJsonObject();
    }
    const PanelNode &panel = m_document.pages[m_activePageIndex].panels[targetPanel];
    QJsonArray stArr, obArr, baArr;
    for (const StrokeNode &st : panel.strokes) if (sIds.contains(st.id)) stArr.append(strokeClipToJson(st));
    for (const SceneObjectNode &o : panel.objects) if (oIds.contains(o.id)) obArr.append(objectClipToJson(o));
    for (const SpeechBalloonNode &b : panel.balloons) if (bIds.contains(b.id)) baArr.append(balloonClipToJson(b));
    if (stArr.isEmpty() && obArr.isEmpty() && baArr.isEmpty()) return QJsonObject();
    return QJsonObject{
        {"type", QStringLiteral("crow-studio-selection/1")},
        {"sourcePanelRect", clipRectToJson(panel.normalizedRect)},
        {"strokes", stArr},
        {"objects", obArr},
        {"balloons", baArr}
    };
}

int StudioSession::pasteFromClipboardJson(const QJsonObject &payload)
{
    if (payload["type"].toString() != QLatin1String("crow-studio-selection/1")) return 0;
    if (!activePanel() || m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) return 0;

    QList<StrokeNode> strokes;
    QList<SceneObjectNode> objects;
    QList<SpeechBalloonNode> balloons;
    for (const QJsonValue &v : payload["strokes"].toArray()) strokes.append(strokeClipFromJson(v.toObject()));
    for (const QJsonValue &v : payload["objects"].toArray()) objects.append(objectClipFromJson(v.toObject()));
    for (const QJsonValue &v : payload["balloons"].toArray()) balloons.append(balloonClipFromJson(v.toObject()));
    if (strokes.isEmpty() && objects.isEmpty() && balloons.isEmpty()) return 0;

    const int pageIdx = m_activePageIndex;
    const int panelIdx = m_activePanelIndex;
    SelectionState pastedSel;
    pastedSel.active = true;
    pastedSel.closed = true;
    pastedSel.mode = SelectionMode::Rect;
    pastedSel.selectionPanelIndex = panelIdx;
    bool bboxInit = false;
    QRectF unionRect;

    auto newUuid = []() { return QUuid::createUuid().toString(QUuid::WithoutBraces); };

    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &page = doc.pages[pageIdx];
        PanelNode &panel = page.panels[panelIdx];
        auto layerIdForName = [&](const QString &lname) -> QString {
            for (const LayerNode &l : page.layers) {
                if (l.name.compare(lname, Qt::CaseInsensitive) == 0) return l.id;
            }
            return QString();
        };

        for (StrokeNode st : strokes) {
            for (StrokePoint &pt : st.points) pt.position += QPointF(0.035, 0.035);
            st.id = newUuid();
            st.layerId = layerIdForName(st.layerName);
            st.coordSpace = QStringLiteral("panelNorm");
            st.normalizedRect = StrokeGeometry::localBBoxFromPoints(st.points, 0.01, 0.01);
            panel.strokes.append(st);
            pastedSel.selectedStrokeIds.append(st.id);
            const QRectF pnRect = StrokeGeometry::panelBBoxToPageNorm(st.normalizedRect, panel.normalizedRect);
            unionRect = bboxInit ? unionRect.united(pnRect) : pnRect;
            bboxInit = true;
        }
        for (SceneObjectNode o : objects) {
            o.id = newUuid();
            o.layerId = layerIdForName(o.layerName);
            o.normalizedRect.translate(0.035, 0.035);
            panel.objects.append(o);
            pastedSel.selectedObjectIds.append(o.id);
            unionRect = bboxInit ? unionRect.united(o.normalizedRect) : o.normalizedRect;
            bboxInit = true;
        }
        for (SpeechBalloonNode b : balloons) {
            b.id = newUuid();
            b.layerId = layerIdForName(b.layerId.isEmpty() ? QStringLiteral("Dialogue") : b.layerId);
            b.normalizedRect.translate(0.03, 0.03);
            b.tailAnchor += QPointF(0.03, 0.03);
            panel.balloons.append(b);
            pastedSel.selectedBalloonIds.append(b.id);
            unionRect = bboxInit ? unionRect.united(b.normalizedRect) : b.normalizedRect;
            bboxInit = true;
        }
        pastedSel.normalizedRect = unionRect.normalized();
        pastedSel.normalizedPath = {unionRect.topLeft(), unionRect.bottomRight()};
        doc.toolState.selectionState = pastedSel;
        doc.history.append(QStringLiteral("Pasted %1 clipboard item(s)").arg(strokes.size() + objects.size() + balloons.size()));
    });

    m_activeObjectIndex = -1;
    m_activeBalloonIndex = -1;
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
    return static_cast<int>(strokes.size() + objects.size() + balloons.size());
}

bool StudioSession::copySelectionToClipboard(QString *errorOut) const
{
    const QJsonObject payload = serializeSelectionForClipboard();
    if (payload.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("Nothing selected to copy.");
        return false;
    }
    if (!qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        if (errorOut) *errorOut = QStringLiteral("Clipboard requires a QGuiApplication instance.");
        return false;
    }
    auto *mime = new QMimeData();
    const QByteArray bytes = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    mime->setData(QStringLiteral("application/x-crow-studio-selection"), bytes);

    /* Also attach a rendered PNG preview so pasting into external apps yields the visual selection. */
    PageNode previewPage;
    PanelNode previewPanel;
    previewPanel.normalizedRect = QRectF(0.0, 0.0, 1.0, 1.0);
    previewPanel.strokes.clear();
    for (const QJsonValue &v : payload["strokes"].toArray()) previewPanel.strokes.append(strokeClipFromJson(v.toObject()));
    for (const QJsonValue &v : payload["objects"].toArray()) previewPanel.objects.append(objectClipFromJson(v.toObject()));
    for (const QJsonValue &v : payload["balloons"].toArray()) previewPanel.balloons.append(balloonClipFromJson(v.toObject()));
    previewPage.panels = {previewPanel};
    QImage preview(512, 512, QImage::Format_ARGB32);
    preview.fill(Qt::white);
    PageRenderOptions ro;
    ro.burnText = false;
    {
        QPainter p(&preview);
        if (previewPage.panels[0].balloons.isEmpty() || !qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
            ro.burnText = false;
        }
        ro.layerMask = PageLayerManualArt;
        PageRenderer::renderPage(p, previewPage, QRectF(0, 0, 512, 512), ro);
    }
    if (!preview.isNull()) {
        mime->setImageData(preview);
    }
    QGuiApplication::clipboard()->setMimeData(mime);
    return true;
}

bool StudioSession::cutSelectionToClipboard(QString *errorOut)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) return false;
    int targetPanel = -1;
    QStringList sIds, oIds, bIds;
    collectTargetItemIds(m_document, m_activePageIndex, m_activePanelIndex, m_document.toolState.selectionState,
                         m_activeObjectIndex, m_activeBalloonIndex, false,
                         targetPanel, sIds, oIds, bIds);
    if (sIds.isEmpty() && oIds.isEmpty() && bIds.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("Nothing selected to cut.");
        return false;
    }
    if (!copySelectionToClipboard(errorOut)) {
        return false;
    }
    const int pageIdx = m_activePageIndex;
    int removed = 0;
    mutateWithUndo([&](ProjectDocument &doc) {
        removed = deleteItemsByIdLists(doc, pageIdx, targetPanel, sIds, oIds, bIds);
        doc.toolState.selectionState = SelectionState{};
    });
    m_activeObjectIndex = -1;
    m_activeBalloonIndex = -1;
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
    return removed > 0;
}

bool StudioSession::adjustStrokeWidth(int panelIndex, int strokeIndex, qreal newWidthMm)
{
    const PageNode *pg = activePage();
    if (!pg || panelIndex < 0 || panelIndex >= pg->panels.size()) return false;
    const PanelNode &pn = pg->panels[panelIndex];
    if (strokeIndex < 0 || strokeIndex >= pn.strokes.size()) return false;
    if (isLayerLockedForItem(*pg, pn.strokes[strokeIndex].layerId, pn.strokes[strokeIndex].layerName)) return false;
    const qreal clampedMm = qBound(0.05, newWidthMm, 25.0);
    mutateWithUndo([&](ProjectDocument &doc) {
        StrokeNode &st = doc.pages[m_activePageIndex].panels[panelIndex].strokes[strokeIndex];
        st.widthMm = clampedMm;
        st.baseWidth = qMax(0.5, clampedMm * 5.0);
    });
    Q_EMIT documentChanged();
    return true;
}

bool StudioSession::moveStrokeControlPoint(int panelIndex, int strokeIndex, int pointIndex, const QPointF &newPanelNormPos, qreal newPressure)
{
    const PageNode *pg = activePage();
    if (!pg || panelIndex < 0 || panelIndex >= pg->panels.size()) return false;
    const PanelNode &pn = pg->panels[panelIndex];
    if (strokeIndex < 0 || strokeIndex >= pn.strokes.size()) return false;
    if (pointIndex < 0 || pointIndex >= pn.strokes[strokeIndex].points.size()) return false;
    if (isLayerLockedForItem(*pg, pn.strokes[strokeIndex].layerId, pn.strokes[strokeIndex].layerName)) return false;
    mutateActivePageWithDeltaUndo([&](PageNode &pgRef) {
        StrokeNode &st = pgRef.panels[panelIndex].strokes[strokeIndex];
        st.points[pointIndex].position = newPanelNormPos;
        if (newPressure >= 0.0) {
            st.points[pointIndex].pressure = qBound(0.05, newPressure, 1.0);
        }
        st.normalizedRect = StrokeGeometry::localBBoxFromPoints(st.points, 0.005, 0.005);
    });
    Q_EMIT documentChanged();
    return true;
}

int StudioSession::duplicateSelection(const QPointF &offset)
{
    const QJsonObject payload = serializeSelectionForClipboard();
    if (payload.isEmpty()) return 0;
    beginUndoGesture();
    const int n = pasteFromClipboardJson(payload);
    if (n > 0 && (qAbs(offset.x()) > 1e-6 || qAbs(offset.y()) > 1e-6)) {
        moveSelection(offset);
    }
    endUndoGesture();
    return n;
}

bool StudioSession::magicWandSelectAt(const QImage &renderedPage, const QPointF &pageNormPoint, qreal tolerance)
{
    if (renderedPage.isNull() || renderedPage.width() < 4 || renderedPage.height() < 4) return false;
    const QImage img = (renderedPage.format() == QImage::Format_ARGB32)
        ? renderedPage : renderedPage.convertToFormat(QImage::Format_ARGB32);
    const int w = img.width();
    const int h = img.height();
    const int sx = qBound(0, qRound(pageNormPoint.x() * (w - 1)), w - 1);
    const int sy = qBound(0, qRound(pageNormPoint.y() * (h - 1)), h - 1);
    const QRgb seed = img.pixel(sx, sy);
    const int sr = qRed(seed), sg = qGreen(seed), sb = qBlue(seed);
    const int tol255 = qBound(1, qRound(qBound(0.01, tolerance, 1.0) * 255.0), 255);

    QImage mask(w, h, QImage::Format_Grayscale8);
    mask.fill(0);
    QVector<uchar> visited(static_cast<qsizetype>(w) * h, 0);
    QQueue<QPoint> q;
    q.enqueue(QPoint(sx, sy));
    visited[sy * w + sx] = 1;

    int minX = sx, maxX = sx, minY = sy, maxY = sy;
    int filledCount = 0;
    const int dx4[4] = {-1, 1, 0, 0};
    const int dy4[4] = {0, 0, -1, 1};
    while (!q.isEmpty()) {
        const QPoint p = q.dequeue();
        mask.scanLine(p.y())[p.x()] = 255;
        ++filledCount;
        minX = qMin(minX, p.x()); maxX = qMax(maxX, p.x());
        minY = qMin(minY, p.y()); maxY = qMax(maxY, p.y());
        for (int k = 0; k < 4; ++k) {
            const int nx = p.x() + dx4[k];
            const int ny = p.y() + dy4[k];
            if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
            const int idx = ny * w + nx;
            if (visited[idx]) continue;
            const QRgb c = img.pixel(nx, ny);
            if (qAbs(qRed(c) - sr) <= tol255 && qAbs(qGreen(c) - sg) <= tol255 && qAbs(qBlue(c) - sb) <= tol255) {
                visited[idx] = 1;
                q.enqueue(QPoint(nx, ny));
            }
        }
    }
    if (filledCount <= 0) return false;

    const QRectF normRect(
        static_cast<qreal>(minX) / w,
        static_cast<qreal>(minY) / h,
        qMax(1.0 / w, static_cast<qreal>(maxX - minX + 1) / w),
        qMax(1.0 / h, static_cast<qreal>(maxY - minY + 1) / h));
    SelectionState sel;
    sel.active = true;
    sel.closed = true;
    sel.mode = SelectionMode::MagicWand;
    sel.normalizedRect = normRect;
    sel.normalizedPath = {normRect.topLeft(), normRect.topRight(), normRect.bottomRight(), normRect.bottomLeft()};
    sel.pixelMask = mask;
    int targetPanel = -1;
    QStringList sIds, oIds, bIds;
    collectTargetItemIds(m_document, m_activePageIndex, m_activePanelIndex, sel, -1, -1, true,
                         targetPanel, sIds, oIds, bIds);
    sel.selectionPanelIndex = targetPanel;
    sel.selectedStrokeIds = sIds;
    sel.selectedObjectIds = oIds;
    sel.selectedBalloonIds = bIds;
    m_document.toolState.selectionState = sel;
    Q_EMIT selectionChanged();
    return true;
}

bool StudioSession::applyFreeTransformToSelection(qreal scaleX, qreal scaleY, qreal rotationDeg, const QPointF &translateNorm)
{
    if (!hasSelection() || !activePage()) return false;
    const SelectionState sel = m_document.toolState.selectionState;
    const QPointF pivot = sel.normalizedRect.center();
    QTransform xf;
    xf.translate(pivot.x() + translateNorm.x(), pivot.y() + translateNorm.y());
    xf.rotate(rotationDeg);
    xf.scale(qBound(0.05, scaleX, 20.0), qBound(0.05, scaleY, 20.0));
    xf.translate(-pivot.x(), -pivot.y());

    int touched = 0;
    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &pg = doc.pages[m_activePageIndex];
        for (PanelNode &pn : pg.panels) {
            const QRectF pr = pn.normalizedRect;
            const qreal pw = qMax(1e-6, pr.width());
            const qreal ph = qMax(1e-6, pr.height());
            for (StrokeNode &st : pn.strokes) {
                if (!sel.selectedStrokeIds.contains(st.id)) continue;
                if (isLayerLockedForItem(pg, st.layerId, st.layerName)) continue;
                const bool panelLocal = (st.coordSpace == QLatin1String("panelNorm"));
                for (StrokePoint &pt : st.points) {
                    const QPointF pagePt = panelLocal
                        ? QPointF(pr.left() + pt.position.x() * pw, pr.top() + pt.position.y() * ph)
                        : pt.position;
                    const QPointF xPt = xf.map(pagePt);
                    pt.position = panelLocal
                        ? QPointF((xPt.x() - pr.left()) / pw, (xPt.y() - pr.top()) / ph)
                        : xPt;
                }
                st.normalizedRect = StrokeGeometry::localBBoxFromPoints(st.points, 0.005, 0.005);
                ++touched;
            }
            for (SceneObjectNode &o : pn.objects) {
                if (!sel.selectedObjectIds.contains(o.id)) continue;
                if (isLayerLockedForItem(pg, o.layerId, o.layerName)) continue;
                const QPointF nc = xf.map(o.normalizedRect.center());
                const qreal nw = o.normalizedRect.width() * qAbs(scaleX);
                const qreal nh = o.normalizedRect.height() * qAbs(scaleY);
                o.normalizedRect = QRectF(nc.x() - nw * 0.5, nc.y() - nh * 0.5, nw, nh);
                o.rotation += rotationDeg;
                ++touched;
            }
            for (SpeechBalloonNode &b : pn.balloons) {
                if (!sel.selectedBalloonIds.contains(b.id)) continue;
                if (isLayerLockedForItem(pg, b.layerId, QStringLiteral("Dialogue"))) continue;
                const QPointF nc = xf.map(b.normalizedRect.center());
                const qreal nw = b.normalizedRect.width() * qAbs(scaleX);
                const qreal nh = b.normalizedRect.height() * qAbs(scaleY);
                b.normalizedRect = QRectF(nc.x() - nw * 0.5, nc.y() - nh * 0.5, nw, nh);
                b.tailAnchor = xf.map(b.tailAnchor);
                ++touched;
            }
        }
        for (QPointF &p : doc.toolState.selectionState.normalizedPath) {
            p = xf.map(p);
        }
        doc.toolState.selectionState.normalizedRect = QPolygonF(doc.toolState.selectionState.normalizedPath).boundingRect();
    });
    if (touched > 0) {
        Q_EMIT selectionChanged();
        Q_EMIT documentChanged();
    }
    return touched > 0;
}

int StudioSession::pasteFromClipboard()
{
    if (!qobject_cast<QGuiApplication *>(QCoreApplication::instance())) return 0;
    const QMimeData *md = QGuiApplication::clipboard()->mimeData();
    if (!md || !md->hasFormat(QStringLiteral("application/x-crow-studio-selection"))) return 0;
    const QJsonDocument doc = QJsonDocument::fromJson(md->data(QStringLiteral("application/x-crow-studio-selection")));
    if (!doc.isObject()) return 0;
    return pasteFromClipboardJson(doc.object());
}

// Fill
void StudioSession::setFillColor(const QColor &color)
{
    if (color.isValid()) {
        m_document.toolState.fillConfig.color = color;
    }
}

void StudioSession::setFillTolerance(qreal tolerance)
{
    m_document.toolState.fillConfig.tolerance = qBound(0.0, tolerance, 1.0);
}

FillConfig StudioSession::fillConfig() const
{
    return m_document.toolState.fillConfig;
}

void StudioSession::fillActivePanel(const QColor &color)
{
    if (!color.isValid() || m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) return;
    const PageNode &pc = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= pc.panels.size()) return;
    mutateWithUndo([&](ProjectDocument &doc) {
        PanelNode &panel = doc.pages[m_activePageIndex].panels[m_activePanelIndex];
        StrokeNode fillStroke;
        fillStroke.id = QStringLiteral("fill-%1").arg(QDateTime::currentMSecsSinceEpoch());
        fillStroke.tool = QStringLiteral("Fill");
        fillStroke.color = color;
        fillStroke.baseWidth = 0.0;
        fillStroke.layerName = QStringLiteral("Drawing");
        fillStroke.points = {StrokePoint(QPointF(0.0, 0.0), 1.0), StrokePoint(QPointF(1.0, 1.0), 1.0)};
        fillStroke.normalizedRect = QRectF(0.0, 0.0, 1.0, 1.0);
        panel.strokes.append(fillStroke);
        doc.history.append(QString("Filled panel %1 with %2").arg(panel.label, color.name()));
    });
    Q_EMIT documentChanged();
}

void StudioSession::fillSelection(const QColor &color)
{
    if (!color.isValid() || !hasSelection()) return;
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) return;
    const PageNode &pc = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= pc.panels.size()) return;
    const QRectF pr = pc.panels[m_activePanelIndex].normalizedRect;
    const QRectF selRect = m_document.toolState.selectionState.normalizedRect.intersected(pr);
    const qreal pw = std::max(1.0e-4, pr.width());
    const qreal ph = std::max(1.0e-4, pr.height());
    const QRectF localRect((selRect.left() - pr.left()) / pw, (selRect.top() - pr.top()) / ph, selRect.width() / pw, selRect.height() / ph);
    mutateWithUndo([&](ProjectDocument &doc) {
        PanelNode &panel = doc.pages[m_activePageIndex].panels[m_activePanelIndex];
        StrokeNode fillStroke;
        fillStroke.id = QStringLiteral("fill-%1").arg(QDateTime::currentMSecsSinceEpoch());
        fillStroke.tool = QStringLiteral("Fill");
        fillStroke.color = color;
        fillStroke.baseWidth = 0.0;
        fillStroke.layerName = QStringLiteral("Drawing");
        fillStroke.points = {StrokePoint(localRect.topLeft(), 1.0), StrokePoint(localRect.bottomRight(), 1.0)};
        fillStroke.normalizedRect = localRect;
        panel.strokes.append(fillStroke);
        doc.history.append(QString("Filled selection with %1").arg(color.name()));
    });
    Q_EMIT documentChanged();
}

void StudioSession::addGradientToActivePanel(
    const QPointF &startPanelLocal,
    const QPointF &endPanelLocal,
    const QColor &color)
{
    if (!color.isValid() || m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }
    PageNode &page = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= page.panels.size()) {
        return;
    }
    pushUndoSnapshot();
    PanelNode &panel = m_document.pages[m_activePageIndex].panels[m_activePanelIndex];
    StrokeNode gradStroke;
    gradStroke.id = QStringLiteral("grad-%1").arg(QDateTime::currentMSecsSinceEpoch());
    gradStroke.tool = QStringLiteral("Gradient");
    gradStroke.color = color;
    gradStroke.baseWidth = 0.0;
    gradStroke.layerName = QStringLiteral("Drawing");
    gradStroke.points = {
        StrokePoint(startPanelLocal, 1.0),
        StrokePoint(endPanelLocal, 1.0)
    };
    gradStroke.normalizedRect = QRectF(0.0, 0.0, 1.0, 1.0);
    panel.strokes.append(gradStroke);
    m_document.history.prepend(QStringLiteral("Added linear gradient on %1").arg(panel.label));
    Q_EMIT documentChanged();
}

void StudioSession::setViewShowBleed(bool visible)
{
    if (m_document.view.showBleed == visible) {
        return;
    }
    pushUndoSnapshot();
    m_document.view.showBleed = visible;
    Q_EMIT documentChanged();
}

void StudioSession::setViewShowSafe(bool visible)
{
    if (m_document.view.showSafe == visible) {
        return;
    }
    pushUndoSnapshot();
    m_document.view.showSafe = visible;
    Q_EMIT documentChanged();
}

void StudioSession::setViewShowHeading(bool visible)
{
    if (m_document.view.showHeading == visible) {
        return;
    }
    pushUndoSnapshot();
    m_document.view.showHeading = visible;
    Q_EMIT documentChanged();
}

void StudioSession::setViewShowRulers(bool visible)
{
    if (m_document.view.showRulers == visible) {
        return;
    }
    pushUndoSnapshot();
    m_document.view.showRulers = visible;
    Q_EMIT documentChanged();
}

void StudioSession::setViewShowGuides(bool visible)
{
    if (m_document.view.showGuides == visible) {
        return;
    }
    pushUndoSnapshot();
    m_document.view.showGuides = visible;
    Q_EMIT documentChanged();
}

void StudioSession::setViewShowPanelFrames(bool visible)
{
    if (m_document.view.showPanelFrames == visible) {
        return;
    }
    pushUndoSnapshot();
    m_document.view.showPanelFrames = visible;
    Q_EMIT documentChanged();
}

void StudioSession::setViewShowDialogue(bool visible)
{
    if (m_document.view.showDialogue == visible) {
        return;
    }
    pushUndoSnapshot();
    m_document.view.showDialogue = visible;
    Q_EMIT documentChanged();
}

void StudioSession::setViewShowTone(bool visible)
{
    if (m_document.view.showTone == visible) {
        return;
    }
    pushUndoSnapshot();
    m_document.view.showTone = visible;
    Q_EMIT documentChanged();
}

void StudioSession::setViewShowCastLabels(bool visible)
{
    if (m_document.view.showCastLabels == visible) {
        return;
    }
    pushUndoSnapshot();
    m_document.view.showCastLabels = visible;
    Q_EMIT documentChanged();
}

void StudioSession::setViewShowGrid(bool visible)
{
    if (m_document.view.showGrid == visible) {
        return;
    }
    pushUndoSnapshot();
    m_document.view.showGrid = visible;
    Q_EMIT documentChanged();
}

void StudioSession::setGridSpacing(qreal spacing)
{
    spacing = qMax(0.01, qMin(0.5, spacing));
    if (qFuzzyCompare(m_document.view.gridSpacing, spacing)) {
        return;
    }
    pushUndoSnapshot();
    m_document.view.gridSpacing = spacing;
    Q_EMIT documentChanged();
}

void StudioSession::setSnapToGrid(bool enabled)
{
    if (m_document.view.snapToGrid == enabled) {
        return;
    }
    pushUndoSnapshot();
    m_document.view.snapToGrid = enabled;
    Q_EMIT documentChanged();
}

void StudioSession::setSnapToPanels(bool enabled)
{
    if (m_document.view.snapToPanels == enabled) {
        return;
    }
    pushUndoSnapshot();
    m_document.view.snapToPanels = enabled;
    Q_EMIT documentChanged();
}

void StudioSession::setSnapToGuides(bool enabled)
{
    if (m_document.view.snapToGuides == enabled) {
        return;
    }
    pushUndoSnapshot();
    m_document.view.snapToGuides = enabled;
    Q_EMIT documentChanged();
}

void StudioSession::setCanvasRotation(qreal degrees)
{
    degrees = qBound(-180.0, degrees, 180.0);
    if (qFuzzyCompare(m_document.view.canvasRotation, degrees)) {
        return;
    }
    pushUndoSnapshot();
    m_document.view.canvasRotation = degrees;
    Q_EMIT documentChanged();
}

void StudioSession::setCanvasFlippedH(bool flipped)
{
    if (m_document.view.canvasFlippedH == flipped) {
        return;
    }
    pushUndoSnapshot();
    m_document.view.canvasFlippedH = flipped;
    Q_EMIT documentChanged();
}

void StudioSession::setCanvasFlippedV(bool flipped)
{
    if (m_document.view.canvasFlippedV == flipped) {
        return;
    }
    pushUndoSnapshot();
    m_document.view.canvasFlippedV = flipped;
    Q_EMIT documentChanged();
}

void StudioSession::setSoftProofCmyk(bool enabled)
{
    if (m_document.view.softProofCmyk == enabled) {
        return;
    }
    m_document.view.softProofCmyk = enabled;
    Q_EMIT documentChanged();
}

void StudioSession::setGamutWarning(bool enabled)
{
    if (m_document.view.gamutWarning == enabled) {
        return;
    }
    m_document.view.gamutWarning = enabled;
    if (enabled && !m_document.view.softProofCmyk) {
        m_document.view.softProofCmyk = true;
    }
    Q_EMIT documentChanged();
}

void StudioSession::setSoftProofIccPath(const QString &iccPath)
{
    if (m_document.view.softProofIccPath == iccPath) {
        return;
    }
    m_document.view.softProofIccPath = iccPath;
    Q_EMIT documentChanged();
}

int StudioSession::countTextMatches(const QString &query, bool caseSensitive) const
{
    if (query.isEmpty()) return 0;
    const Qt::CaseSensitivity cs = caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive;
    int count = 0;
    for (const PageNode &pg : m_document.pages) {
        for (const PanelNode &pn : pg.panels) {
            for (const SpeechBalloonNode &b : pn.balloons) {
                count += b.text.count(query, cs);
            }
            for (const SceneObjectNode &o : pn.objects) {
                if (o.category.compare(QLatin1String("SFX"), Qt::CaseInsensitive) == 0) {
                    count += o.label.count(query, cs);
                }
            }
        }
    }
    return count;
}

int StudioSession::findReplaceText(const QString &query, const QString &replacement, bool caseSensitive, bool replaceAll)
{
    if (query.isEmpty()) return 0;
    const Qt::CaseSensitivity cs = caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive;
    if (countTextMatches(query, caseSensitive) == 0) return 0;

    int replaced = 0;
    mutateWithUndo([&](ProjectDocument &doc) {
        for (int pi = 0; pi < doc.pages.size(); ++pi) {
            PageNode &pg = doc.pages[pi];
            for (int pni = 0; pni < pg.panels.size(); ++pni) {
                PanelNode &pn = pg.panels[pni];
                for (int bi = 0; bi < pn.balloons.size(); ++bi) {
                    SpeechBalloonNode &b = pn.balloons[bi];
                    if (replaceAll) {
                        const int c = b.text.count(query, cs);
                        if (c > 0) {
                            b.text.replace(query, replacement, cs);
                            replaced += c;
                        }
                    } else if (replaced == 0) {
                        const int idx = b.text.indexOf(query, 0, cs);
                        if (idx >= 0) {
                            b.text.replace(idx, query.size(), replacement);
                            replaced = 1;
                            m_activePageIndex = pi;
                            m_activePanelIndex = pni;
                            return;
                        }
                    }
                }
                for (int oi = 0; oi < pn.objects.size(); ++oi) {
                    SceneObjectNode &o = pn.objects[oi];
                    if (o.category.compare(QLatin1String("SFX"), Qt::CaseInsensitive) != 0) continue;
                    if (replaceAll) {
                        const int c = o.label.count(query, cs);
                        if (c > 0) {
                            o.label.replace(query, replacement, cs);
                            replaced += c;
                        }
                    } else if (replaced == 0) {
                        const int idx = o.label.indexOf(query, 0, cs);
                        if (idx >= 0) {
                            o.label.replace(idx, query.size(), replacement);
                            replaced = 1;
                            m_activePageIndex = pi;
                            m_activePanelIndex = pni;
                            return;
                        }
                    }
                }
            }
        }
        if (replaced > 0) {
            doc.history.append(QStringLiteral("Replaced %1 occurrence(s) of '%2'").arg(replaced).arg(query));
        }
    }, true);
    if (replaced > 0) {
        Q_EMIT documentChanged();
    }
    return replaced;
}

DocumentStats StudioSession::documentStats() const
{
    DocumentStats stats;
    stats.totalPages = m_document.pages.size();
    stats.totalCharacters = m_document.cast.size();
    stats.totalMaterials = m_document.materials.size();
    for (const PageNode &page : m_document.pages) {
        stats.totalPanels += page.panels.size();
        stats.totalLayers += page.layers.size();
        for (const PanelNode &panel : page.panels) {
            stats.totalStrokes += panel.strokes.size();
            stats.totalBalloons += panel.balloons.size();
            stats.totalObjects += panel.objects.size();
            for (const SpeechBalloonNode &balloon : panel.balloons) {
                stats.wordCount += balloon.text.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts).size();
            }
        }
    }
    return stats;
}

void StudioSession::resetViewState()
{
    const StudioViewState defaults;
    if (m_document.view.showBleed == defaults.showBleed
        && m_document.view.showSafe == defaults.showSafe
        && m_document.view.showHeading == defaults.showHeading
        && m_document.view.showRulers == defaults.showRulers
        && m_document.view.showGuides == defaults.showGuides
        && m_document.view.showPanelFrames == defaults.showPanelFrames
        && m_document.view.showDialogue == defaults.showDialogue
        && m_document.view.showTone == defaults.showTone
        && m_document.view.showCastLabels == defaults.showCastLabels
        && m_document.view.showGrid == defaults.showGrid
        && m_document.view.snapToGrid == defaults.snapToGrid
        && m_document.view.snapToPanels == defaults.snapToPanels
        && m_document.view.snapToGuides == defaults.snapToGuides
        && qFuzzyCompare(m_document.view.canvasRotation, defaults.canvasRotation)
        && m_document.view.canvasFlippedH == defaults.canvasFlippedH
        && m_document.view.canvasFlippedV == defaults.canvasFlippedV) {
        return;
    }
    pushUndoSnapshot();
    m_document.view = defaults;
    Q_EMIT documentChanged();
}

void StudioSession::attachSfxLibrary(SfxLibrary *library)
{
    m_sfxLibrary = library;
}

int StudioSession::armedSfxShape() const
{
    if (m_armedMaterialIndex < 0 || m_armedMaterialIndex >= m_document.materials.size()) return -1;
    const auto &m = m_document.materials[m_armedMaterialIndex];
    if (m.sfxShapeOverride >= 0) return m.sfxShapeOverride;
    if (!m.sfxLibraryId.isEmpty() && m_sfxLibrary) {
        if (auto *s = m_sfxLibrary->byId(m.sfxLibraryId)) return static_cast<int>(s->shape);
    }
    return -1;
}

int StudioSession::activeSfxIndex() const
{
    if (m_armedMaterialIndex < 0 || m_armedMaterialIndex >= m_document.materials.size()) return -1;
    const auto &m = m_document.materials[m_armedMaterialIndex];
    if (m.category == "SFX preset") return m_armedMaterialIndex;
    return -1;
}

MaterialCard *StudioSession::activeSfx()
{
    const int idx = activeSfxIndex();
    if (idx < 0) return nullptr;
    return &m_document.materials[idx];
}

const MaterialCard *StudioSession::activeSfx() const
{
    const int idx = activeSfxIndex();
    if (idx < 0) return nullptr;
    return &m_document.materials[idx];
}

void StudioSession::selectSfx(int index)
{
    if (index < 0 || index >= m_document.materials.size()) return;
    if (m_document.materials[index].category != "SFX preset") return;
    m_armedMaterialIndex = index;
    Q_EMIT selectionChanged();
}

void StudioSession::addSfxMaterialFromLibrary(const QString &id)
{
    if (!m_sfxLibrary) return;
    const SfxStyle *s = m_sfxLibrary->byId(id);
    if (!s) return;
    pushUndoSnapshot();
    MaterialCard m;
    m.id = QString("mat-%1").arg(QDateTime::currentMSecsSinceEpoch());
    m.name = s->name;
    m.category = "SFX preset";
    m.source = s->source == SfxStyleSource::User ? "User library" : "Official library";
    m.sfxLibraryId = s->id;
    m.sfxCustomized = false;
    m.sfxShapeOverride = -1;
    m.sfxScaleOverride = -1.0;
    m.sfxRotationOverride = -360.0;
    m.createdAt = QDateTime::currentDateTime();
    m_document.materials.append(m);
    m_armedMaterialIndex = m_document.materials.size() - 1;
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

bool StudioSession::removeSfxMaterial(int index)
{
    if (index < 0 || index >= m_document.materials.size()) return false;
    if (m_document.materials[index].category != "SFX preset") return false;
    pushUndoSnapshot();
    m_document.materials.removeAt(index);
    if (m_armedMaterialIndex >= m_document.materials.size()) {
        m_armedMaterialIndex = m_document.materials.size() - 1;
    }
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
    return true;
}

bool StudioSession::applySfxFromLibraryToArmed(const QString &id)
{
    if (!activeSfx() || !m_sfxLibrary) return false;
    const SfxStyle *s = m_sfxLibrary->byId(id);
    if (!s) return false;
    const QString sname = s->name;
    const QString ssource = s->source == SfxStyleSource::User ? QStringLiteral("User library") : QStringLiteral("Official library");
    const int matIdx = m_armedMaterialIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        if (matIdx < 0 || matIdx >= doc.materials.size()) return;
        MaterialCard &m = doc.materials[matIdx];
        m.sfxLibraryId = id;
        m.name = sname;
        m.source = ssource;
        m.sfxCustomized = false;
        m.sfxShapeOverride = -1;
        m.sfxScaleOverride = -1.0;
        m.sfxRotationOverride = -360.0;
    });
    Q_EMIT documentChanged();
    return true;
}

void StudioSession::setActiveSfxShape(SfxShape shape)
{
    if (!activeSfx()) return;
    const int matIdx = m_armedMaterialIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        if (matIdx < 0 || matIdx >= doc.materials.size()) return;
        MaterialCard &m = doc.materials[matIdx];
        m.sfxShapeOverride = static_cast<int>(shape);
        m.sfxCustomized = true;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveSfxPrimaryColor(const QString &color)
{
    if (!activeSfx()) return;
    const int matIdx = m_armedMaterialIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        if (matIdx < 0 || matIdx >= doc.materials.size()) return;
        MaterialCard &m = doc.materials[matIdx];
        m.sfxPrimaryColorOverride = color;
        m.sfxCustomized = true;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveSfxAccentColor(const QString &color)
{
    if (!activeSfx()) return;
    const int matIdx = m_armedMaterialIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        if (matIdx < 0 || matIdx >= doc.materials.size()) return;
        MaterialCard &m = doc.materials[matIdx];
        m.sfxAccentColorOverride = color;
        m.sfxCustomized = true;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveSfxScale(qreal scale)
{
    if (!activeSfx()) return;
    const int matIdx = m_armedMaterialIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        if (matIdx < 0 || matIdx >= doc.materials.size()) return;
        MaterialCard &m = doc.materials[matIdx];
        m.sfxScaleOverride = scale;
        m.sfxCustomized = true;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveSfxRotation(qreal rotation)
{
    if (!activeSfx()) return;
    const int matIdx = m_armedMaterialIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        if (matIdx < 0 || matIdx >= doc.materials.size()) return;
        MaterialCard &m = doc.materials[matIdx];
        m.sfxRotationOverride = rotation;
        m.sfxCustomized = true;
    });
    Q_EMIT documentChanged();
}

void StudioSession::resetActiveSfxOverrides()
{
    if (!activeSfx()) return;
    const int matIdx = m_armedMaterialIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        MaterialCard &m = doc.materials[matIdx];
        m.sfxCustomized = false;
        m.sfxShapeOverride = -1;
        m.sfxPrimaryColorOverride.clear();
        m.sfxAccentColorOverride.clear();
        m.sfxScaleOverride = -1.0;
        m.sfxRotationOverride = -360.0;
    });
    Q_EMIT documentChanged();
}

SfxStyle StudioSession::saveCurrentSfxAsCustom(const QString &name, const QStringList &tags)
{
    if (!m_sfxLibrary) return SfxStyle{};
    auto *m = activeSfx();
    SfxStyle src;
    if (m && !m->sfxLibraryId.isEmpty()) {
        const SfxStyle *found = m_sfxLibrary->byId(m->sfxLibraryId);
        if (found) src = *found;
    }
    if (m) {
        if (m->sfxShapeOverride >= 0) src.shape = static_cast<SfxShape>(m->sfxShapeOverride);
        if (!m->sfxPrimaryColorOverride.isEmpty()) src.primaryColor = m->sfxPrimaryColorOverride;
        if (!m->sfxAccentColorOverride.isEmpty()) src.accentColor = m->sfxAccentColorOverride;
        if (m->sfxScaleOverride > 0.0) src.scale = m->sfxScaleOverride;
        if (m->sfxRotationOverride >= -180.0) src.rotation = m->sfxRotationOverride;
    }
    if (src.id.isEmpty()) src.id = "fallback-impact-v1";
    if (src.shape == SfxShape::ImpactBurst && src.id != "fallback-impact-v1" && src.id != "impact-burst-v1") {
    }
    SfxStyle saved = m_sfxLibrary->saveAsCustom(src, name, tags);
    if (m) {
        const int matIdx = m_armedMaterialIndex;
        mutateWithUndo([&](ProjectDocument &doc) {
            if (matIdx < 0 || matIdx >= doc.materials.size()) return;
            MaterialCard &mc = doc.materials[matIdx];
            mc.sfxLibraryId = saved.id;
            mc.name = saved.name;
            mc.source = "User library";
            mc.sfxCustomized = false;
            mc.sfxShapeOverride = -1;
            mc.sfxPrimaryColorOverride.clear();
            mc.sfxAccentColorOverride.clear();
            mc.sfxScaleOverride = -1.0;
            mc.sfxRotationOverride = -360.0;
        });
        Q_EMIT documentChanged();
    }
    return saved;
}

void StudioSession::attachTextStyleLibrary(TextStyleLibrary *library)
{
    m_textStyleLibrary = library;
}

bool StudioSession::applyTextStyleFromLibrary(const QString &id)
{
    if (!activeBalloon() || !m_textStyleLibrary || !m_textStyleLibrary->byId(id)) return false;
    const int pageIdx = m_activePageIndex, panelIdx = m_activePanelIndex, balloonIdx = m_activeBalloonIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        SpeechBalloonNode &b = doc.pages[pageIdx].panels[panelIdx].balloons[balloonIdx];
        b.textStyleLibraryId = id;
        b.textCustomized = false;
        b.textFontFamilyOverride.clear();
        b.textFontSizeOverride = -1;
        b.textBoldOverride = false; b.textBoldOverrideSet = false;
        b.textItalicOverride = false; b.textItalicOverrideSet = false;
        b.textColorOverride.clear();
        b.textLetterSpacingOverride = -999.0;
    });
    Q_EMIT documentChanged();
    return true;
}

void StudioSession::resetActiveBalloonTextOverrides()
{
    if (!activeBalloon()) return;
    const int pageIdx = m_activePageIndex, panelIdx = m_activePanelIndex, balloonIdx = m_activeBalloonIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        SpeechBalloonNode &b = doc.pages[pageIdx].panels[panelIdx].balloons[balloonIdx];
        b.textCustomized = false;
        b.textFontFamilyOverride.clear();
        b.textFontSizeOverride = -1;
        b.textBoldOverride = false; b.textBoldOverrideSet = false;
        b.textItalicOverride = false; b.textItalicOverrideSet = false;
        b.textColorOverride.clear();
        b.textLetterSpacingOverride = -999.0;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonTextFamily(const QString &family)
{
    if (!activeBalloon()) return;
    const int pageIdx = m_activePageIndex, panelIdx = m_activePanelIndex, bIdx = m_activeBalloonIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        if (pageIdx < 0 || pageIdx >= doc.pages.size()) return;
        PageNode &page = doc.pages[pageIdx];
        if (panelIdx < 0 || panelIdx >= page.panels.size()) return;
        PanelNode &panel = page.panels[panelIdx];
        if (bIdx < 0 || bIdx >= panel.balloons.size()) return;
        SpeechBalloonNode &b = panel.balloons[bIdx];
        b.textFontFamilyOverride = family;
            b.textCustomized = true;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonTextSize(int size)
{
    if (!activeBalloon()) return;
    const int pageIdx = m_activePageIndex, panelIdx = m_activePanelIndex, bIdx = m_activeBalloonIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        if (pageIdx < 0 || pageIdx >= doc.pages.size()) return;
        PageNode &page = doc.pages[pageIdx];
        if (panelIdx < 0 || panelIdx >= page.panels.size()) return;
        PanelNode &panel = page.panels[panelIdx];
        if (bIdx < 0 || bIdx >= panel.balloons.size()) return;
        SpeechBalloonNode &b = panel.balloons[bIdx];
        b.textFontSizeOverride = size;
            b.textCustomized = true;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonTextBold(bool bold)
{
    if (!activeBalloon()) return;
    const int pageIdx = m_activePageIndex, panelIdx = m_activePanelIndex, bIdx = m_activeBalloonIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        if (pageIdx < 0 || pageIdx >= doc.pages.size()) return;
        PageNode &page = doc.pages[pageIdx];
        if (panelIdx < 0 || panelIdx >= page.panels.size()) return;
        PanelNode &panel = page.panels[panelIdx];
        if (bIdx < 0 || bIdx >= panel.balloons.size()) return;
        SpeechBalloonNode &b = panel.balloons[bIdx];
        b.textBoldOverride = bold;
            b.textBoldOverrideSet = true;
            b.textCustomized = true;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonTextItalic(bool italic)
{
    if (!activeBalloon()) return;
    const int pageIdx = m_activePageIndex, panelIdx = m_activePanelIndex, bIdx = m_activeBalloonIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        if (pageIdx < 0 || pageIdx >= doc.pages.size()) return;
        PageNode &page = doc.pages[pageIdx];
        if (panelIdx < 0 || panelIdx >= page.panels.size()) return;
        PanelNode &panel = page.panels[panelIdx];
        if (bIdx < 0 || bIdx >= panel.balloons.size()) return;
        SpeechBalloonNode &b = panel.balloons[bIdx];
        b.textItalicOverride = italic;
            b.textItalicOverrideSet = true;
            b.textCustomized = true;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonTextColor(const QString &color)
{
    if (!activeBalloon()) return;
    const int pageIdx = m_activePageIndex, panelIdx = m_activePanelIndex, bIdx = m_activeBalloonIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        if (pageIdx < 0 || pageIdx >= doc.pages.size()) return;
        PageNode &page = doc.pages[pageIdx];
        if (panelIdx < 0 || panelIdx >= page.panels.size()) return;
        PanelNode &panel = page.panels[panelIdx];
        if (bIdx < 0 || bIdx >= panel.balloons.size()) return;
        SpeechBalloonNode &b = panel.balloons[bIdx];
        b.textColorOverride = color;
            b.textCustomized = true;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonTextLetterSpacing(qreal spacing)
{
    if (!activeBalloon()) return;
    const int pageIdx = m_activePageIndex, panelIdx = m_activePanelIndex, bIdx = m_activeBalloonIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        if (pageIdx < 0 || pageIdx >= doc.pages.size()) return;
        PageNode &page = doc.pages[pageIdx];
        if (panelIdx < 0 || panelIdx >= page.panels.size()) return;
        PanelNode &panel = page.panels[panelIdx];
        if (bIdx < 0 || bIdx >= panel.balloons.size()) return;
        SpeechBalloonNode &b = panel.balloons[bIdx];
        b.textLetterSpacingOverride = spacing;
            b.textCustomized = true;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonRubyText(const QString &text)
{
    if (!activeBalloon()) return;
    const int pageIdx = m_activePageIndex, panelIdx = m_activePanelIndex, bIdx = m_activeBalloonIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        if (pageIdx < 0 || pageIdx >= doc.pages.size()) return;
        PageNode &page = doc.pages[pageIdx];
        if (panelIdx < 0 || panelIdx >= page.panels.size()) return;
        PanelNode &panel = page.panels[panelIdx];
        if (bIdx < 0 || bIdx >= panel.balloons.size()) return;
        SpeechBalloonNode &b = panel.balloons[bIdx];
        b.rubyText = text;
            b.textCustomized = true;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonRubyEnabled(bool enabled)
{
    if (!activeBalloon()) return;
    const int pageIdx = m_activePageIndex, panelIdx = m_activePanelIndex, bIdx = m_activeBalloonIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        if (pageIdx < 0 || pageIdx >= doc.pages.size()) return;
        PageNode &page = doc.pages[pageIdx];
        if (panelIdx < 0 || panelIdx >= page.panels.size()) return;
        PanelNode &panel = page.panels[panelIdx];
        if (bIdx < 0 || bIdx >= panel.balloons.size()) return;
        SpeechBalloonNode &b = panel.balloons[bIdx];
        b.rubyEnabled = enabled;
            b.textCustomized = true;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonTextOutline(qreal width, const QString &color)
{
    if (!activeBalloon()) return;
    const int pageIdx = m_activePageIndex, panelIdx = m_activePanelIndex, bIdx = m_activeBalloonIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        SpeechBalloonNode &b = doc.pages[pageIdx].panels[panelIdx].balloons[bIdx];
        b.textOutlineWidth = qMax(0.0, width);
        b.textOutlineColor = color;
        b.textCustomized = true;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonAutoFit(bool enabled)
{
    if (!activeBalloon()) return;
    const int pageIdx = m_activePageIndex, panelIdx = m_activePanelIndex, bIdx = m_activeBalloonIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        if (pageIdx < 0 || pageIdx >= doc.pages.size()) return;
        PageNode &page = doc.pages[pageIdx];
        if (panelIdx < 0 || panelIdx >= page.panels.size()) return;
        PanelNode &panel = page.panels[panelIdx];
        if (bIdx < 0 || bIdx >= panel.balloons.size()) return;
        SpeechBalloonNode &b = panel.balloons[bIdx];
        b.autoFitText = enabled;
            b.textCustomized = true;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonVerticalText(bool enabled)
{
    if (!activeBalloon()) return;
    const int pageIdx = m_activePageIndex, panelIdx = m_activePanelIndex, bIdx = m_activeBalloonIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        if (pageIdx < 0 || pageIdx >= doc.pages.size()) return;
        PageNode &page = doc.pages[pageIdx];
        if (panelIdx < 0 || panelIdx >= page.panels.size()) return;
        PanelNode &panel = page.panels[panelIdx];
        if (bIdx < 0 || bIdx >= panel.balloons.size()) return;
        SpeechBalloonNode &b = panel.balloons[bIdx];
        b.verticalText = enabled;
            b.textCustomized = true;
    });
    Q_EMIT documentChanged();
}

TextStyle StudioSession::saveCurrentTextStyleAsCustom(const QString &name, const QStringList &tags)
{
    if (!m_textStyleLibrary) return TextStyle{};
    const SpeechBalloonNode *balloon = activeBalloon();
    if (!balloon) return TextStyle{};
    TextStyle src;
    if (!balloon->textStyleLibraryId.isEmpty()) {
        const TextStyle *found = m_textStyleLibrary->byId(balloon->textStyleLibraryId);
        if (found) src = *found;
    }
    if (src.id.isEmpty()) src.id = "fallback-standard-speech-v1";
    if (!balloon->textFontFamilyOverride.isEmpty()) src.fontFamily = balloon->textFontFamilyOverride;
    if (balloon->textFontSizeOverride > 0) src.fontSize = balloon->textFontSizeOverride;
    if (balloon->textBoldOverrideSet) src.bold = balloon->textBoldOverride;
    if (balloon->textItalicOverrideSet) src.italic = balloon->textItalicOverride;
    if (!balloon->textColorOverride.isEmpty()) src.color = balloon->textColorOverride;
    if (balloon->textLetterSpacingOverride > -999.0) src.letterSpacing = balloon->textLetterSpacingOverride;

    TextStyle saved = m_textStyleLibrary->saveAsCustom(src, name, tags);
    const int pageIdx = m_activePageIndex;
    const int panelIdx = m_activePanelIndex;
    const int balloonIdx = m_activeBalloonIndex;
    if (pageIdx >= 0 && pageIdx < m_document.pages.size()) {
        PageNode &page = m_document.pages[pageIdx];
        if (panelIdx >= 0 && panelIdx < page.panels.size()) {
            PanelNode &panel = page.panels[panelIdx];
            if (balloonIdx >= 0 && balloonIdx < panel.balloons.size()) {
                mutateWithUndo([&](ProjectDocument &doc) {
                SpeechBalloonNode &b = doc.pages[pageIdx].panels[panelIdx].balloons[balloonIdx];
                b.textStyleLibraryId = saved.id;
                b.textCustomized = false;
                b.textFontFamilyOverride.clear();
                b.textFontSizeOverride = -1;
                b.textBoldOverride = false;
                b.textBoldOverrideSet = false;
                b.textItalicOverride = false;
                b.textItalicOverrideSet = false;
                b.textColorOverride.clear();
                b.textLetterSpacingOverride = -999.0;
                });
                Q_EMIT documentChanged();
            }
        }
    }
    return saved;
}

void StudioSession::attachCastLibrary(CastLibrary *library)
{
    m_castLibrary = library;
}

int StudioSession::activeCharacterIndex() const
{
    return m_activeCharacterIndex;
}

const CharacterCard *StudioSession::activeCharacter() const
{
    if (m_activeCharacterIndex < 0 || m_activeCharacterIndex >= m_document.cast.size())
        return nullptr;
    return &m_document.cast[m_activeCharacterIndex];
}

CharacterCard *StudioSession::activeCharacter()
{
    if (m_activeCharacterIndex < 0 || m_activeCharacterIndex >= m_document.cast.size())
        return nullptr;
    return &m_document.cast[m_activeCharacterIndex];
}

void StudioSession::selectCharacter(int index)
{
    if (index < -1 || index >= m_document.cast.size()) {
        m_activeCharacterIndex = -1;
    } else {
        m_activeCharacterIndex = index;
    }
    Q_EMIT documentChanged();
}

int StudioSession::addBlankCharacter(const QString &name, const QString &role)
{
    pushUndoSnapshot();
    CharacterCard c;
    c.id = QString("char-%1-%2").arg(QDateTime::currentMSecsSinceEpoch()).arg(m_document.cast.size() + 1);
    c.name = name;
    c.role = role;
    c.approvalState = CharacterApprovalState::Concept;
    c.currentVersion = 1;
    c.createdAt = QDateTime::currentDateTime();
    c.updatedAt = c.createdAt;
    c.source = QStringLiteral("User");
    m_document.cast.append(c);
    m_activeCharacterIndex = m_document.cast.size() - 1;
    Q_EMIT documentChanged();
    return m_activeCharacterIndex;
}

int StudioSession::addCharacterFromLibrary(const QString &libraryId)
{
    if (!m_castLibrary) {
        Q_EMIT characterApprovalRejected(CharacterApprovalState::Concept,
            QStringLiteral("Cast library not attached."));
        return -1;
    }
    const CastLibraryEntry *entry = m_castLibrary->byId(libraryId);
    if (!entry) {
        Q_EMIT characterApprovalRejected(CharacterApprovalState::Concept,
            QStringLiteral("Library entry not found: %1").arg(libraryId));
        return -1;
    }
    pushUndoSnapshot();
    CharacterCard c;
    c.id = QString("char-%1-%2").arg(QDateTime::currentMSecsSinceEpoch()).arg(m_document.cast.size() + 1);
    c.name = entry->name;
    c.role = entry->role;
    c.conceptText = entry->conceptText;
    c.structuredPromptText = entry->structuredPromptText;
    c.negativePromptText = entry->negativePromptText;
    c.approvalState = CharacterApprovalState::Concept;
    c.currentVersion = 1;
    c.referenceImageRefs = entry->defaultReferenceImageHints;
    c.styleAnchors = entry->defaultStyleAnchors;
    c.createdAt = QDateTime::currentDateTime();
    c.updatedAt = c.createdAt;
    c.source = QStringLiteral("Library");
    c.tags = entry->tags.join(", ");
    m_document.cast.append(c);
    m_activeCharacterIndex = m_document.cast.size() - 1;
    Q_EMIT documentChanged();
    return m_activeCharacterIndex;
}

bool StudioSession::removeCharacter(int index)
{
    if (index < 0 || index >= m_document.cast.size()) return false;
    pushUndoSnapshot();
    m_document.cast.removeAt(index);
    if (m_activeCharacterIndex == index) m_activeCharacterIndex = -1;
    else if (m_activeCharacterIndex > index) --m_activeCharacterIndex;
    Q_EMIT documentChanged();
    return true;
}

void StudioSession::setActiveCharacterName(const QString &name)
{
    const CharacterCard *cur = activeCharacter();
    if (!cur || cur->name == name) return;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.cast[idx].name = name;
        doc.cast[idx].updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveCharacterRole(const QString &role)
{
    const CharacterCard *cur = activeCharacter();
    if (!cur || cur->role == role) return;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.cast[idx].role = role;
        doc.cast[idx].updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveCharacterConceptText(const QString &text)
{
    const CharacterCard *cur = activeCharacter();
    if (!cur || cur->conceptText == text) return;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.cast[idx].conceptText = text;
        doc.cast[idx].updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveCharacterStructuredPrompt(const QString &text)
{
    const CharacterCard *cur = activeCharacter();
    if (!cur || cur->structuredPromptText == text) return;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.cast[idx].structuredPromptText = text;
        doc.cast[idx].updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveCharacterNegativePrompt(const QString &text)
{
    const CharacterCard *cur = activeCharacter();
    if (!cur || cur->negativePromptText == text) return;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.cast[idx].negativePromptText = text;
        doc.cast[idx].updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveCharacterReferenceImageRefs(const QStringList &refs)
{
    const CharacterCard *cur = activeCharacter();
    if (!cur || cur->referenceImageRefs == refs) return;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.cast[idx].referenceImageRefs = refs;
        doc.cast[idx].updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveCharacterStyleAnchors(const QStringList &anchors)
{
    const CharacterCard *cur = activeCharacter();
    if (!cur || cur->styleAnchors == anchors) return;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.cast[idx].styleAnchors = anchors;
        doc.cast[idx].updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
}

void StudioSession::addActiveCharacterReferenceImageRef(const QString &ref)
{
    const CharacterCard *cur = activeCharacter();
    if (!cur || ref.isEmpty()) return;
    if (cur->referenceImageRefs.contains(ref)) return;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.cast[idx].referenceImageRefs.append(ref);
        doc.cast[idx].updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
}

void StudioSession::removeActiveCharacterReferenceImageRef(const QString &ref)
{
    const CharacterCard *cur = activeCharacter();
    if (!cur || ref.isEmpty()) return;
    if (!cur->referenceImageRefs.contains(ref)) return;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.cast[idx].referenceImageRefs.removeAll(ref);
        doc.cast[idx].updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
}

void StudioSession::addActiveCharacterStyleAnchor(const QString &anchor)
{
    const CharacterCard *cur = activeCharacter();
    if (!cur || anchor.isEmpty()) return;
    if (cur->styleAnchors.contains(anchor)) return;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.cast[idx].styleAnchors.append(anchor);
        doc.cast[idx].updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
}

void StudioSession::removeActiveCharacterStyleAnchor(const QString &anchor)
{
    const CharacterCard *cur = activeCharacter();
    if (!cur || anchor.isEmpty()) return;
    if (!cur->styleAnchors.contains(anchor)) return;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.cast[idx].styleAnchors.removeAll(anchor);
        doc.cast[idx].updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
}

bool StudioSession::transitionActiveCharacterTo(CharacterApprovalState target, const QString &lockNotes, const QString &approvedBy)
{
    const CharacterCard *c0 = activeCharacter();
    if (!c0) {
        Q_EMIT characterApprovalRejected(target, QStringLiteral("No active character."));
        return false;
    }
    const CharacterApprovalState current = c0->approvalState;
    if (current == target) return true;

    auto reject = [this, target](const QString &reason) {
        Q_EMIT characterApprovalRejected(target, reason);
        return false;
    };

    if (current == CharacterApprovalState::Concept && target == CharacterApprovalState::Draft) {
    } else if (current == CharacterApprovalState::Draft && target == CharacterApprovalState::Approved) {
        if (c0->structuredPromptText.trimmed().isEmpty()) return reject(QStringLiteral("Approval requires non-empty structured prompt."));
    } else if (current == CharacterApprovalState::Approved && target == CharacterApprovalState::Locked) {
        if (lockNotes.trimmed().isEmpty()) return reject(QStringLiteral("Lock requires non-empty lock notes."));
    } else if (current == CharacterApprovalState::Approved && target == CharacterApprovalState::Draft) {
    } else if (current == CharacterApprovalState::Locked && target == CharacterApprovalState::Approved) {
    } else {
        return reject(QStringLiteral("Invalid transition: %1 -> %2").arg(characterApprovalStateName(current)).arg(characterApprovalStateName(target)));
    }

    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        CharacterCard &c = doc.cast[idx];
        if (current == CharacterApprovalState::Locked && target == CharacterApprovalState::Approved) {
            CharacterVersion snapshot;
            snapshot.id = QString("%1-v%2").arg(c.id).arg(c.currentVersion);
            snapshot.version = c.currentVersion;
            snapshot.conceptText = c.conceptText;
            snapshot.structuredPromptText = c.structuredPromptText;
            snapshot.negativePromptText = c.negativePromptText;
            snapshot.approvalState = c.approvalState;
            snapshot.providerArtifactId = c.history.isEmpty() ? QString() : c.history.last().providerArtifactId;
            snapshot.createdAt = c.updatedAt.isValid() ? c.updatedAt : QDateTime::currentDateTime();
            snapshot.notes = QStringLiteral("Auto-snapshot before re-approval");
            c.history.append(snapshot);
            c.currentVersion += 1;
            c.lockRecord = CharacterLockRecord{};
        }
        c.approvalState = target;
        if (target == CharacterApprovalState::Approved) {
            c.lockRecord.approvedBy = approvedBy.isEmpty() ? QStringLiteral("user") : approvedBy;
            c.lockRecord.approvedAt = QDateTime::currentDateTime();
        }
        if (target == CharacterApprovalState::Locked) {
            c.lockRecord.lockNotes = lockNotes;
            c.lockRecord.version = c.currentVersion;
            c.lockRecord.approvedAt = QDateTime::currentDateTime();
        }
        c.updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
    return true;
}

bool StudioSession::generatePoseBank()
{
    const CharacterCard *c0 = activeCharacter();
    if (!c0) {
        Q_EMIT characterApprovalRejected(CharacterApprovalState::Concept, QStringLiteral("No active character."));
        return false;
    }
    if (c0->approvalState != CharacterApprovalState::Approved && c0->approvalState != CharacterApprovalState::Locked) {
        Q_EMIT characterApprovalRejected(c0->approvalState, QStringLiteral("Pose bank generation requires Approved or Locked state."));
        return false;
    }
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        CharacterCard &c = doc.cast[idx];
        provider::ProviderArtifactRef ref;
        ref.id = QString("pose-bank-%1-%2").arg(c.id).arg(QDateTime::currentMSecsSinceEpoch());
        ref.providerFamily = QStringLiteral("stub-local-mock");
        ref.artifactKind = QStringLiteral("pose-bank");
        ref.schemaId = QStringLiteral("pose-bank-v1");
        ref.blobId = QString("blob-%1").arg(ref.id);
        ref.providerVersion = QStringLiteral("local-1");
        ref.createdAt = QDateTime::currentDateTime();
        CharacterVersion version;
        version.id = QString("%1-pose-%2").arg(c.id).arg(c.currentVersion);
        version.version = c.currentVersion;
        version.conceptText = c.conceptText;
        version.structuredPromptText = c.structuredPromptText;
        version.negativePromptText = c.negativePromptText;
        version.approvalState = c.approvalState;
        version.providerArtifactId = ref.id;
        version.createdAt = QDateTime::currentDateTime();
        version.notes = QStringLiteral("Stub pose bank (no cloud call)");
        c.history.append(version);
        if (!c.lockRecord.linkedProviderArtifactIds.contains(ref.id)) c.lockRecord.linkedProviderArtifactIds.append(ref.id);
        c.updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
    return true;
}

bool StudioSession::naturalizePoseForActive()
{
    const CharacterCard *c0 = activeCharacter();
    if (!c0 || (c0->approvalState != CharacterApprovalState::Approved && c0->approvalState != CharacterApprovalState::Locked)) {
        return false;
    }
    const PanelNode *panel0 = activePanel();
    if (!panel0 || panel0->strokes.isEmpty()) return false;
    const QString charId = c0->id;
    const int charIdx = m_activeCharacterIndex;
    const int pIdx = m_activePageIndex, pnIdx = m_activePanelIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        CharacterCard &c = doc.cast[charIdx];
        PanelNode &panel = doc.pages[pIdx].panels[pnIdx];
        const size_t charHash = static_cast<size_t>(qHash(charId));
        qreal styleFactor = 0.86 + (charHash % 30 + 1) / 100.0;
        if (qFuzzyCompare(styleFactor, 1.0)) styleFactor = 1.03;
        int pressureSpikesClamped = 0;
        for (StrokeNode &stroke : panel.strokes) {
            if (stroke.points.size() < 3) {
                stroke.baseWidth *= styleFactor;
                continue;
            }
            for (int i = 1; i < stroke.points.size() - 1; ++i) {
                const qreal prev = stroke.points[i - 1].pressure;
                const qreal cur = stroke.points[i].pressure;
                const qreal next = stroke.points[i + 1].pressure;
                const qreal median = qMax(qMin(prev, cur), qMin(qMax(prev, cur), next));
                if (qAbs(cur - median) > 0.4) {
                    stroke.points[i].pressure = median;
                    ++pressureSpikesClamped;
                }
            }
            stroke.baseWidth *= styleFactor;
        }
        CharacterVersion version;
        version.id = QString("%1-nat-%2").arg(c.id).arg(QDateTime::currentMSecsSinceEpoch());
        version.version = c.currentVersion;
        version.conceptText = c.conceptText;
        version.structuredPromptText = c.structuredPromptText;
        version.negativePromptText = c.negativePromptText;
        version.approvalState = c.approvalState;
        version.createdAt = QDateTime::currentDateTime();
        version.notes = QStringLiteral("Local naturalization pass on active panel (style factor %1, %2 pressure spike(s) clamped)")
            .arg(styleFactor, 0, 'f', 3).arg(pressureSpikesClamped);
        c.history.append(version);
        c.updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
    return true;
}

bool StudioSession::revertActiveCharacterToVersion(int version)
{
    const CharacterCard *c0 = activeCharacter();
    if (!c0) return false;
    CharacterVersion found;
    bool ok = false;
    for (const CharacterVersion &v : c0->history) {
        if (v.version == version) { found = v; ok = true; break; }
    }
    if (!ok) return false;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        CharacterCard &c = doc.cast[idx];
        c.conceptText = found.conceptText;
        c.structuredPromptText = found.structuredPromptText;
        c.negativePromptText = found.negativePromptText;
        c.approvalState = found.approvalState;
        c.currentVersion = found.version;
        c.updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
    return true;
}

CastLibraryEntry StudioSession::saveCurrentCharacterAsCustom(const QString &name, const QStringList &tags)
{
    CastLibraryEntry empty;
    CharacterCard *c = activeCharacter();
    if (!c || !m_castLibrary) return empty;
    if (c->approvalState != CharacterApprovalState::Approved && c->approvalState != CharacterApprovalState::Locked) {
        Q_EMIT characterApprovalRejected(c->approvalState,
            QStringLiteral("Save as custom requires Approved or Locked state."));
        return empty;
    }
    CastLibraryEntry src;
    src.name = name.isEmpty() ? c->name : name;
    src.role = c->role;
    src.category = c->role;
    src.conceptText = c->conceptText;
    src.structuredPromptText = c->structuredPromptText;
    src.negativePromptText = c->negativePromptText;
    src.defaultReferenceImageHints = c->referenceImageRefs;
    src.defaultStyleAnchors = c->styleAnchors;
    src.tags = tags;
    return m_castLibrary->saveAsCustom(src, src.name, tags);
}

void StudioSession::addAssistJob(const AssistJob &job)
{
    m_document.assistJobs.append(job);
    Q_EMIT assistJobAdded(job.id);
    Q_EMIT documentChanged();
}

void StudioSession::removeAssistJob(const QString &jobId)
{
    for (int i = 0; i < m_document.assistJobs.size(); ++i) {
        if (m_document.assistJobs[i].id == jobId) {
            m_document.assistJobs.removeAt(i);
            Q_EMIT assistJobRemoved(jobId);
            Q_EMIT documentChanged();
            return;
        }
    }
}

AssistJob *StudioSession::assistJobById(const QString &jobId)
{
    for (int i = 0; i < m_document.assistJobs.size(); ++i) {
        if (m_document.assistJobs[i].id == jobId) {
            return &m_document.assistJobs[i];
        }
    }
    return nullptr;
}

QList<AssistJob> StudioSession::assistJobs() const
{
    return m_document.assistJobs;
}

void StudioSession::persistAssistJobDurably(const QString &jobId) const
{
    if (m_projectDbPath.trimmed().isEmpty()) {
        return;
    }
    for (const AssistJob &j : m_document.assistJobs) {
        if (j.id == jobId) {
            CrowProjectDb::upsertAssistJob(m_projectDbPath, j);
            break;
        }
    }
}

void StudioSession::setProjectDbPath(const QString &crowDbPath)
{
    m_projectDbPath = crowDbPath;
}

void StudioSession::transitionAssistJobTo(const QString &jobId, AssistJobState newState)
{
    AssistJob *job = assistJobById(jobId);
    if (!job) return;

    const AssistJobState oldState = job->state;

    /* Named-enum 18-state Assist transition table (§36):
     * - Every state is named explicitly (no magic ints).
     * - Rejected NEVER transitions to RefundPending/Refunded (inference already consumed).
     * - CancelRequested can settle either to Cancelled or Offered (cancel race after completion). */
    auto isValidTransition = [](AssistJobState from, AssistJobState to) -> bool {
        using S = AssistJobState;
        switch (from) {
        case S::Draft:
            return to == S::CreditReservePending || to == S::Cancelled;
        case S::CreditReservePending:
            return to == S::CreditReserved || to == S::FailedRetryable
                || to == S::FailedTerminal || to == S::Cancelled;
        case S::CreditReserved:
            return to == S::DispatchPending || to == S::Cancelled || to == S::RefundPending;
        case S::DispatchPending:
            return to == S::Dispatched || to == S::FailedRetryable
                || to == S::FailedTerminal || to == S::Cancelled || to == S::ReconcilePending;
        case S::Dispatched:
            return to == S::Running || to == S::ReconcilePending
                || to == S::CancelRequested || to == S::FailedRetryable || to == S::FailedTerminal;
        case S::Running:
            return to == S::ReconcilePending || to == S::Succeeded
                || to == S::CancelRequested || to == S::FailedRetryable || to == S::FailedTerminal;
        case S::ReconcilePending:
            return to == S::Succeeded || to == S::FailedRetryable
                || to == S::FailedTerminal || to == S::RefundPending || to == S::Cancelled;
        case S::Succeeded:
            return to == S::Offered;
        case S::Offered:
            return to == S::Accepted || to == S::Rejected;
        case S::Accepted:
            return to == S::Reverted;
        case S::Rejected:
            return false; // §36: terminal, NEVER refundable
        case S::Reverted:
            return false;
        case S::CancelRequested:
            return to == S::Cancelled || to == S::Succeeded || to == S::Offered;
        case S::Cancelled:
            return to == S::RefundPending;
        case S::FailedRetryable:
            return to == S::Draft || to == S::RefundPending || to == S::ReconcilePending;
        case S::FailedTerminal:
            return to == S::RefundPending;
        case S::RefundPending:
            return to == S::Refunded || to == S::FailedRetryable;
        case S::Refunded:
            return to == S::FailedRetryable;
        }
        return false;
    };

    if (!isValidTransition(oldState, newState)) {
        Q_EMIT assistJobTransitionRejected(jobId,
            QStringLiteral("Invalid assist state transition from %1 to %2")
                .arg(assistJobStateName(oldState), assistJobStateName(newState)));
        return;
    }

    job->state = newState;
    job->updatedAt = QDateTime::currentDateTimeUtc();
    persistAssistJobDurably(jobId);
    Q_EMIT assistJobStateChanged(jobId, oldState, newState);
    Q_EMIT documentChanged();
}

void StudioSession::requestCreditsForJob(const QString &jobId)
{
    AssistJob *job = assistJobById(jobId);
    if (!job || job->state != AssistJobState::Draft) return;
    if (job->idempotencyKey.trimmed().isEmpty()) {
        job->idempotencyKey = QStringLiteral("idem-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(16);
    }

    CreditReservation res;
    res.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    res.jobId = jobId;
    res.amountCents = job->creditCostCents;
    res.currency = job->currency;
    res.reservedAt = QDateTime::currentDateTimeUtc();
    job->reservation = res;

    /* Durably persist CreditReservePending + idempotencyKey BEFORE calling gateway! */
    transitionAssistJobTo(jobId, AssistJobState::CreditReservePending);

    if (m_gatewayClient) {
        m_gatewayClient->reserveCredits(jobId, job->creditCostCents, job->currency, job->idempotencyKey);
    } else {
        onGatewayCreditsReserved(jobId, true, QString());
    }
}

void StudioSession::dispatchAssistJob(const QString &jobId, const QJsonObject &payload)
{
    AssistJob *job = assistJobById(jobId);
    if (!job || job->state != AssistJobState::CreditReserved) return;
    if (job->idempotencyKey.trimmed().isEmpty()) {
        job->idempotencyKey = QStringLiteral("idem-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(16);
    }

    transitionAssistJobTo(jobId, AssistJobState::DispatchPending);

    if (m_gatewayClient) {
        m_gatewayClient->dispatchJob(jobId, job->taskType, job->summary, job->idempotencyKey, payload);
    } else {
        onGatewayJobDispatched(jobId, true, QString());
    }
}

void StudioSession::reconcileAssistJob(const QString &jobId)
{
    AssistJob *job = assistJobById(jobId);
    if (!job) return;
    if (job->state != AssistJobState::Running
        && job->state != AssistJobState::Dispatched
        && job->state != AssistJobState::DispatchPending
        && job->state != AssistJobState::FailedRetryable
        && job->state != AssistJobState::ReconcilePending) {
        return;
    }

    if (job->state != AssistJobState::ReconcilePending) {
        transitionAssistJobTo(jobId, AssistJobState::ReconcilePending);
    }

    if (m_gatewayClient) {
        m_gatewayClient->reconcileJob(jobId);
    } else {
        onGatewayJobReconciled(jobId, QStringLiteral("Succeeded"), QString());
    }
}

void StudioSession::cancelAssistJob(const QString &jobId)
{
    AssistJob *job = assistJobById(jobId);
    if (!job) return;

    if (job->state == AssistJobState::CreditReserved) {
        transitionAssistJobTo(jobId, AssistJobState::Cancelled);
        refundAssistJob(jobId);
    } else if (job->state == AssistJobState::Running || job->state == AssistJobState::Dispatched) {
        transitionAssistJobTo(jobId, AssistJobState::CancelRequested);
        if (m_gatewayClient) {
            m_gatewayClient->cancelJob(jobId);
        } else {
            onGatewayJobCancelled(jobId, true, QString());
        }
    } else if (job->state == AssistJobState::DispatchPending || job->state == AssistJobState::CreditReservePending) {
        transitionAssistJobTo(jobId, AssistJobState::Cancelled);
        if (job->reservation.confirmed && !job->reservation.refunded) {
            refundAssistJob(jobId);
        }
    }
}

void StudioSession::refundAssistJob(const QString &jobId)
{
    AssistJob *job = assistJobById(jobId);
    if (!job) return;

    /* §36 Hard Guard: Rejected / Accepted / Reverted jobs NEVER refund consumed inference! */
    if (job->state == AssistJobState::Rejected
        || job->state == AssistJobState::Accepted
        || job->state == AssistJobState::Reverted) {
        Q_EMIT assistJobTransitionRejected(jobId,
            QStringLiteral("§36 Policy: %1 job cannot be refunded (inference already delivered).")
                .arg(assistJobStateName(job->state)));
        return;
    }

    if (job->state == AssistJobState::Cancelled
        || job->state == AssistJobState::FailedTerminal
        || job->state == AssistJobState::FailedRetryable
        || job->state == AssistJobState::CreditReserved) {
        transitionAssistJobTo(jobId, AssistJobState::RefundPending);
    }
    if (job->state != AssistJobState::RefundPending) return;

    if (m_gatewayClient) {
        m_gatewayClient->refundCredits(jobId);
    } else {
        onGatewayCreditsRefunded(jobId, true, QString());
    }
}

void StudioSession::acceptAssistRevision(const QString &jobId)
{
    AssistJob *job = assistJobById(jobId);
    if (!job || job->state != AssistJobState::Offered) return;

    job->offeredRevision.accepted = true;
    job->revisionHistory.append(job->offeredRevision);
    transitionAssistJobTo(jobId, AssistJobState::Accepted);
}

void StudioSession::rejectAssistRevision(const QString &jobId)
{
    AssistJob *job = assistJobById(jobId);
    if (!job || job->state != AssistJobState::Offered) return;

    /* §36: Reject transitions to terminal Rejected and NEVER refunds credits. */
    transitionAssistJobTo(jobId, AssistJobState::Rejected);
}

void StudioSession::revertAssistJob(const QString &jobId)
{
    AssistJob *job = assistJobById(jobId);
    if (!job || job->state != AssistJobState::Accepted) return;

    transitionAssistJobTo(jobId, AssistJobState::Reverted);
}

void StudioSession::retryAssistJob(const QString &jobId)
{
    AssistJob *job = assistJobById(jobId);
    if (!job || job->state != AssistJobState::FailedRetryable) return;

    job->retryCount++;
    /* Preserve idempotencyKey across retries so duplicate compute never occurs! */
    transitionAssistJobTo(jobId, AssistJobState::Draft);
}

void StudioSession::cleanupTerminalJobs()
{
    QList<QString> terminalIds;
    for (const AssistJob &job : m_document.assistJobs) {
        if (job.state == AssistJobState::Accepted || job.state == AssistJobState::Rejected ||
            job.state == AssistJobState::Reverted || job.state == AssistJobState::Refunded ||
            job.state == AssistJobState::Cancelled) {
            terminalIds.append(job.id);
        }
    }
    for (const QString &id : terminalIds) {
        removeAssistJob(id);
    }
}

int StudioSession::totalCreditsSpent() const
{
    int total = 0;
    for (const AssistJob &job : m_document.assistJobs) {
        if (job.state == AssistJobState::Accepted) {
            total += job.creditCostCents;
        }
    }
    return total;
}

int StudioSession::totalNonRefundedInferenceCents() const
{
    int total = 0;
    for (const AssistJob &job : m_document.assistJobs) {
        if ((job.state == AssistJobState::Accepted
             || job.state == AssistJobState::Rejected
             || job.state == AssistJobState::Reverted
             || job.state == AssistJobState::Offered)
            && !job.reservation.refunded) {
            total += job.creditCostCents;
        }
    }
    return total;
}

void StudioSession::setGatewayClient(AssistGatewayClient *client)
{
    if (m_gatewayClient == client) {
        return;
    }
    if (m_gatewayClient) {
        disconnect(m_gatewayClient, nullptr, this, nullptr);
    }
    m_gatewayClient = client;
    if (m_gatewayClient) {
        connect(m_gatewayClient, &AssistGatewayClient::creditsReserved,
                this, &StudioSession::onGatewayCreditsReserved);
        connect(m_gatewayClient, &AssistGatewayClient::jobDispatched,
                this, &StudioSession::onGatewayJobDispatched);
        connect(m_gatewayClient, &AssistGatewayClient::jobResultReady,
                this, &StudioSession::onGatewayJobResultReady);
        connect(m_gatewayClient, &AssistGatewayClient::jobReconciled,
                this, &StudioSession::onGatewayJobReconciled);
        connect(m_gatewayClient, &AssistGatewayClient::jobCancelled,
                this, &StudioSession::onGatewayJobCancelled);
        connect(m_gatewayClient, &AssistGatewayClient::creditsRefunded,
                this, &StudioSession::onGatewayCreditsRefunded);
    }
}

int StudioSession::reconcilePendingJobsOnStartup()
{
    int triggered = 0;
    QStringList toReconcile;
    QStringList toRefund;
    for (const AssistJob &job : m_document.assistJobs) {
        if (job.state == AssistJobState::DispatchPending
            || job.state == AssistJobState::Dispatched
            || job.state == AssistJobState::Running
            || job.state == AssistJobState::ReconcilePending) {
            toReconcile.append(job.id);
        } else if (job.state == AssistJobState::RefundPending) {
            toRefund.append(job.id);
        } else if (job.state == AssistJobState::CancelRequested) {
            if (m_gatewayClient) {
                m_gatewayClient->cancelJob(job.id);
                ++triggered;
            }
        }
    }
    for (const QString &jid : toReconcile) {
        reconcileAssistJob(jid);
        ++triggered;
    }
    for (const QString &jid : toRefund) {
        refundAssistJob(jid);
        ++triggered;
    }
    return triggered;
}

void StudioSession::onGatewayCreditsReserved(const QString &jobId, bool success, const QString &error)
{
    AssistJob *j = assistJobById(jobId);
    if (!j || j->state != AssistJobState::CreditReservePending) return;
    if (success) {
        j->reservation.confirmed = true;
        transitionAssistJobTo(jobId, AssistJobState::CreditReserved);
    } else {
        j->lastError = error;
        transitionAssistJobTo(jobId, AssistJobState::FailedTerminal);
    }
    Q_EMIT assistJobCreditsReserved(jobId, success, error);
}

void StudioSession::onGatewayJobDispatched(const QString &jobId, bool success, const QString &error)
{
    AssistJob *j = assistJobById(jobId);
    if (!j || j->state != AssistJobState::DispatchPending) return;
    if (success) {
        transitionAssistJobTo(jobId, AssistJobState::Dispatched);
        transitionAssistJobTo(jobId, AssistJobState::Running);
    } else {
        j->lastError = error;
        const bool isTimeout = error.contains(QLatin1String("timeout"), Qt::CaseInsensitive);
        if (isTimeout) {
            transitionAssistJobTo(jobId, AssistJobState::ReconcilePending);
        } else {
            transitionAssistJobTo(jobId, AssistJobState::FailedRetryable);
        }
    }
    Q_EMIT assistJobDispatched(jobId, success, error);
}

void StudioSession::onGatewayJobResultReady(const QString &jobId, const QJsonObject &resultPayload)
{
    AssistJob *j = assistJobById(jobId);
    if (!j) return;
    j->offeredRevision.id = QStringLiteral("rev-") + jobId;
    j->offeredRevision.jobId = jobId;
    j->offeredRevision.summary = QString::fromUtf8(QJsonDocument(resultPayload).toJson(QJsonDocument::Compact));
    j->offeredRevision.createdAt = QDateTime::currentDateTimeUtc();
    /* Durably persist result payload BEFORE state transitions to Succeeded/Offered! */
    persistAssistJobDurably(jobId);
}

void StudioSession::onGatewayJobReconciled(const QString &jobId, const QString &state, const QString &error)
{
    AssistJob *j = assistJobById(jobId);
    if (!j) return;
    if (j->state == AssistJobState::Running || j->state == AssistJobState::Dispatched) {
        transitionAssistJobTo(jobId, AssistJobState::ReconcilePending);
    }
    if (j->state != AssistJobState::ReconcilePending && j->state != AssistJobState::CancelRequested) {
        return;
    }

    if (state == QLatin1String("Succeeded")) {
        transitionAssistJobTo(jobId, AssistJobState::Succeeded);
        transitionAssistJobTo(jobId, AssistJobState::Offered);
        Q_EMIT assistJobRevisionOffered(jobId);
    } else if (state == QLatin1String("FailedRetryable")) {
        j->lastError = error;
        transitionAssistJobTo(jobId, AssistJobState::FailedRetryable);
    } else if (state == QLatin1String("Failed")) {
        j->lastError = error;
        if (j->state == AssistJobState::CancelRequested) {
            transitionAssistJobTo(jobId, AssistJobState::Cancelled);
        }
        transitionAssistJobTo(jobId, AssistJobState::RefundPending);
        if (j->state == AssistJobState::RefundPending) {
            if (m_gatewayClient) {
                m_gatewayClient->refundCredits(jobId);
            } else {
                onGatewayCreditsRefunded(jobId, true, QString());
            }
        }
    } else if (!error.isEmpty()) {
        j->lastError = error;
    }
    Q_EMIT assistJobReconciled(jobId, state);
}

void StudioSession::onGatewayJobCancelled(const QString &jobId, bool success, const QString &error)
{
    AssistJob *j = assistJobById(jobId);
    if (!j || j->state != AssistJobState::CancelRequested) return;
    if (success) {
        transitionAssistJobTo(jobId, AssistJobState::Cancelled);
        if (j->reservation.confirmed && !j->reservation.refunded) {
            refundAssistJob(jobId);
        }
    } else {
        /* Cancel race: provider already finished -> transition to Offered so user receives paid output! */
        j->lastError = error;
        transitionAssistJobTo(jobId, AssistJobState::Offered);
        Q_EMIT assistJobRevisionOffered(jobId);
    }
    Q_EMIT assistJobCancelled(jobId, success);
}

void StudioSession::onGatewayCreditsRefunded(const QString &jobId, bool success, const QString &error)
{
    AssistJob *j = assistJobById(jobId);
    if (!j || j->state != AssistJobState::RefundPending) return;
    if (success) {
        j->reservation.refunded = true;
        transitionAssistJobTo(jobId, AssistJobState::Refunded);
    } else {
        j->lastError = error;
    }
    Q_EMIT assistJobRefunded(jobId, success);
}

ReadingDirection StudioSession::readingDirection() const
{
    return m_document.readingDirection;
}

void StudioSession::setReadingDirection(ReadingDirection dir)
{
    if (m_document.readingDirection == dir) {
        return;
    }
    pushUndoSnapshot();
    m_document.readingDirection = dir;
    Q_EMIT documentChanged();
}

void StudioSession::loadCrowStudioStarterChapter()
{
    pushUndoSnapshot();
    m_document = makeCrowStudioStarterDocument();
    m_activePageIndex = 0;
    m_activePanelIndex = m_document.pages.isEmpty() || m_document.pages[0].panels.isEmpty() ? -1 : 0;
    m_activeBalloonIndex = -1;
    m_activeObjectIndex = -1;
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::captureUndoPoint(const QString &actionLabel)
{
    pushUndoSnapshot();
    if (!actionLabel.trimmed().isEmpty()) {
        m_document.history.prepend(actionLabel);
        if (m_document.history.size() > 64) {
            m_document.history.removeLast();
        }
    }
}

PanelScene3D StudioSession::activePanel3DScene() const
{
    const PanelNode *panel = activePanel();
    return panel ? panel->scene3d : PanelScene3D();
}

void StudioSession::enable3DOnActivePanel(const QString &vrmFilePath)
{
    if (!activePanel()) return;
    mutateWithUndo([&](ProjectDocument &doc) {
        PanelNode &panel = doc.pages[m_activePageIndex].panels[m_activePanelIndex];
        panel.scene3d.enabled = true;
        panel.scene3d.renderState = PanelRenderState::Live;
        if (doc.styleFormPack.locked) {
            const StyleFormPack &sp = doc.styleFormPack;
            panel.scene3d.lt.styleMode = sp.ltStyleMode;
            panel.scene3d.lt.lineThickness = sp.lineThickness;
            panel.scene3d.lt.screentoneDensity = sp.screentoneDensity;
            panel.scene3d.lt.screentonePitchPx = sp.screentonePitchPx;
            panel.scene3d.lt.screentoneAngleDeg = sp.screentoneAngleDeg;
            panel.scene3d.lt.toneBands = sp.toneBands;
            panel.scene3d.lt.enableFaceSdf = sp.enableFaceSdf;
            panel.scene3d.lt.enableHairAngelRing = sp.enableHairAngelRing;
            panel.scene3d.lt.crosshatchStrength = sp.crosshatchStrength;
        }
        if (panel.scene3d.characters.isEmpty()) {
            Panel3DCharacter ch;
            ch.id = QStringLiteral("char_primary");
            ch.displayName = QStringLiteral("Lead Character");
            ch.vrmFilePath = vrmFilePath.trimmed().isEmpty() ? QStringLiteral("builtin://mannequin") : vrmFilePath;
            ch.posePreset = QStringLiteral("Hero Confident");
            panel.scene3d.characters.append(ch);
        } else if (!vrmFilePath.trimmed().isEmpty()) {
            panel.scene3d.characters[0].vrmFilePath = vrmFilePath;
        }
        doc.history.prepend(QStringLiteral("Enabled 3D Stage on %1").arg(panel.label));
    });
    Q_EMIT documentChanged();
}

void StudioSession::updateActivePanel3DScene(const PanelScene3D &scene, bool pushUndo)
{
    if (!activePanel()) return;
    const PanelScene3D copy = scene;
    mutateActivePageWithDeltaUndo([&](PageNode &pgRef) {
        pgRef.panels[m_activePanelIndex].scene3d = copy;
    }, pushUndo);
    Q_EMIT documentChanged();
}

bool StudioSession::bakeActivePanel3D(Panel3DManager *manager, QString *errorOut)
{
    const PanelNode *p0 = activePanel();
    if (!p0 || !p0->scene3d.enabled || !manager) {
        if (errorOut) *errorOut = QStringLiteral("Active panel has no 3D stage enabled.");
        return false;
    }
    PanelScene3D workScene = p0->scene3d;
    const double ar = (p0->normalizedRect.height() > 0.01) ? (p0->normalizedRect.width() / p0->normalizedRect.height()) : 1.0;
    const int longEdge = 1200;
    const int bw = (ar >= 1.0) ? longEdge : qBound(512, qRound(longEdge * ar), 1800);
    const int bh = (ar >= 1.0) ? qBound(512, qRound(longEdge / ar), 1800) : longEdge;
    if (!manager->bakePanelToBlobs(workScene, bw, bh, errorOut)) {
        return false;
    }
    mutateWithUndo([&](ProjectDocument &doc) {
        PanelNode &panel = doc.pages[m_activePageIndex].panels[m_activePanelIndex];
        panel.scene3d = workScene;
        doc.history.prepend(QStringLiteral("Froze 3D LT Stage to Raster on %1").arg(panel.label));
    });
    Q_EMIT documentChanged();
    return true;
}

void StudioSession::returnActivePanel3DToLive(Panel3DManager *manager)
{
    const PanelNode *p0 = activePanel();
    if (!p0 || !p0->scene3d.enabled) return;
    PanelScene3D workScene = p0->scene3d;
    if (manager) {
        manager->returnPanelToLive(workScene);
    } else {
        workScene.renderState = PanelRenderState::Live;
    }
    mutateWithUndo([&](ProjectDocument &doc) {
        PanelNode &panel = doc.pages[m_activePageIndex].panels[m_activePanelIndex];
        panel.scene3d = workScene;
        doc.history.prepend(QStringLiteral("Returned %1 3D Stage to Live").arg(panel.label));
    });
    Q_EMIT documentChanged();
}

void StudioSession::clearActivePanel3D()
{
    const PanelNode *p0 = activePanel();
    if (!p0 || !p0->scene3d.enabled) return;
    mutateWithUndo([&](ProjectDocument &doc) {
        PanelNode &panel = doc.pages[m_activePageIndex].panels[m_activePanelIndex];
        panel.scene3d = PanelScene3D();
        doc.history.prepend(QStringLiteral("Cleared 3D Stage from %1").arg(panel.label));
    });
    Q_EMIT documentChanged();
}

void StudioSession::applyTwoCharStagingToActivePanel(const QString &primaryVrmPath, const QString &secondaryVrmPath)
{
    if (!activePanel()) return;
    mutateWithUndo([&](ProjectDocument &doc) {
        PanelNode &panel = doc.pages[m_activePageIndex].panels[m_activePanelIndex];
        panel.scene3d.enabled = true;
        panel.scene3d.renderState = PanelRenderState::Live;
        if (doc.styleFormPack.locked) {
            const StyleFormPack &sp = doc.styleFormPack;
            panel.scene3d.lt.styleMode = sp.ltStyleMode;
            panel.scene3d.lt.lineThickness = sp.lineThickness;
            panel.scene3d.lt.screentoneDensity = sp.screentoneDensity;
            panel.scene3d.lt.screentonePitchPx = sp.screentonePitchPx;
            panel.scene3d.lt.screentoneAngleDeg = sp.screentoneAngleDeg;
            panel.scene3d.lt.toneBands = sp.toneBands;
            panel.scene3d.lt.enableFaceSdf = sp.enableFaceSdf;
            panel.scene3d.lt.enableHairAngelRing = sp.enableHairAngelRing;
            panel.scene3d.lt.crosshatchStrength = sp.crosshatchStrength;
        }
        panel.scene3d.characters.clear();
        Panel3DCharacter c1;
        c1.id = QStringLiteral("char_a");
        c1.displayName = QStringLiteral("Character A");
        c1.vrmFilePath = primaryVrmPath.trimmed().isEmpty() ? QStringLiteral("builtin://mannequin") : primaryVrmPath;
        c1.posX = -0.42; c1.posZ = 0.08; c1.yawDeg = 32.0;
        c1.posePreset = QStringLiteral("Hero Confident");
        Panel3DCharacter c2;
        c2.id = QStringLiteral("char_b");
        c2.displayName = QStringLiteral("Character B");
        c2.vrmFilePath = secondaryVrmPath.trimmed().isEmpty() ? c1.vrmFilePath : secondaryVrmPath;
        c2.posX = 0.42; c2.posZ = -0.10; c2.yawDeg = -36.0;
        c2.posePreset = QStringLiteral("Over Shoulder");
        panel.scene3d.characters.append(c1);
        panel.scene3d.characters.append(c2);
        panel.scene3d.camera.preset = QStringLiteral("Three-Quarter");
        panel.scene3d.camera.distance = 2.10;
        panel.scene3d.camera.yawDeg = 14.0;
        doc.history.prepend(QStringLiteral("Applied 2-Character Staging to %1").arg(panel.label));
    });
    Q_EMIT documentChanged();
}

void StudioSession::flipActivePanelShotReverseShot()
{
    const PanelNode *p0 = activePanel();
    if (!p0 || !p0->scene3d.enabled) return;
    mutateWithUndo([&](ProjectDocument &doc) {
        PanelNode &panel = doc.pages[m_activePageIndex].panels[m_activePanelIndex];
        /* True reverse-angle reflection: orbit CAMERA 180° around the scene axis, keeping actors fixed. */
        double y = std::fmod(panel.scene3d.camera.yawDeg + 180.0 + 540.0, 360.0) - 180.0;
        panel.scene3d.camera.yawDeg = y;
        doc.history.prepend(QStringLiteral("Flipped Shot-Reverse-Shot camera on %1").arg(panel.label));
    });
    Q_EMIT documentChanged();
}

QString StudioSession::captureLookSnapshotFromPanel(int castIndex, int sceneCharIndex, const QString &notes)
{
    const PanelNode *pn = activePanel();
    if (!pn || castIndex < 0 || castIndex >= m_document.cast.size()
        || sceneCharIndex < 0 || sceneCharIndex >= pn->scene3d.characters.size()) {
        return QString();
    }
    const QString cardId = m_document.cast[castIndex].id;
    const QString versionTag = QStringLiteral("%1-v%2").arg(cardId).arg(m_document.cast[castIndex].lookHistory.size() + 1);

    Panel3DCharacter snap = pn->scene3d.characters[sceneCharIndex];
    snap.lookCharacterId = cardId;
    snap.characterVersionTag = versionTag;
    const QJsonObject lookJson = CrowCharProfile::characterToSnapshotJson(snap);

    mutateWithUndo([&](ProjectDocument &doc) {
        CharacterCard &card = doc.cast[castIndex];
        card.lookHistory.append(CharacterLookSnapshot{versionTag, lookJson, QDateTime::currentDateTime(), notes});
        card.vrmFilePath = snap.vrmFilePath;
        card.updatedAt = QDateTime::currentDateTime();
        Panel3DCharacter &sceneCh = doc.pages[m_activePageIndex].panels[m_activePanelIndex].scene3d.characters[sceneCharIndex];
        sceneCh.characterVersionTag = versionTag;
        sceneCh.lookCharacterId = cardId;
        doc.history.prepend(QStringLiteral("Captured Look snapshot %1 on %2").arg(versionTag, doc.cast[castIndex].name));
    });
    Q_EMIT documentChanged();
    return versionTag;
}

bool StudioSession::migratePanelCharacterLook(int sceneCharIndex, const QString &targetVersionTag)
{
    const PanelNode *pn = activePanel();
    if (!pn || sceneCharIndex < 0 || sceneCharIndex >= pn->scene3d.characters.size()) return false;
    const CharacterCard *card = CrowCharProfile::findLookCard(m_document, pn->scene3d.characters[sceneCharIndex]);
    if (!card || card->lookHistory.isEmpty()) return false;

    const CharacterLookSnapshot *target = nullptr;
    if (targetVersionTag.isEmpty()) {
        target = &card->lookHistory.last();
    } else {
        for (const CharacterLookSnapshot &ls : card->lookHistory) {
            if (ls.versionTag == targetVersionTag) { target = &ls; break; }
        }
    }
    if (!target) return false;

    const Panel3DCharacter snap = CrowCharProfile::characterFromSnapshotJson(target->lookJson);
    const QString resolvedTag = target->versionTag;
    const QString resolvedCardId = card->id;

    mutateWithUndo([&](ProjectDocument &doc) {
        Panel3DCharacter &dst = doc.pages[m_activePageIndex].panels[m_activePanelIndex].scene3d.characters[sceneCharIndex];
        /* Preserve stage placement AND custom posing/IK/VRMA/look-at; update only Look fields & pinned tag. */
        if (!snap.vrmFilePath.isEmpty()) dst.vrmFilePath = snap.vrmFilePath;
        if (!snap.crowCharPath.isEmpty()) dst.crowCharPath = snap.crowCharPath;
        if (!snap.displayName.isEmpty()) dst.displayName = snap.displayName;
        dst.hairTintHex = snap.hairTintHex;
        dst.hairTintStrength = snap.hairTintStrength;
        dst.clothTintHex = snap.clothTintHex;
        dst.clothTintStrength = snap.clothTintStrength;
        dst.skinTintHex = snap.skinTintHex;
        dst.skinTintStrength = snap.skinTintStrength;
        dst.outlineWidthScale = snap.outlineWidthScale;
        dst.lookCharacterId = resolvedCardId;
        dst.characterVersionTag = resolvedTag;
        doc.history.prepend(QStringLiteral("Migrated Look to %1 on %2")
            .arg(resolvedTag, doc.pages[m_activePageIndex].panels[m_activePanelIndex].label));
    });
    Q_EMIT documentChanged();
    return true;
}

QList<StageSetPreset> StudioSession::availableStageSets()
{
    QList<StageSetPreset> sets;

    StageSetPreset rooftop;
    rooftop.id = QStringLiteral("rooftop-showdown");
    rooftop.name = QStringLiteral("Rooftop Showdown Set");
    rooftop.lightYawDeg = 42.0;
    rooftop.lightPitchDeg = 28.0;
    rooftop.backdropMode = 1;
    StagePropItem fence;
    fence.id = QStringLiteral("ss_fence"); fence.propKey = QStringLiteral("rooftop_fence");
    fence.socketBone = QStringLiteral("floor"); fence.worldPos = QVector3D(0.0f, 0.0f, -1.35f);
    StagePropItem lamp1;
    lamp1.id = QStringLiteral("ss_lamp1"); lamp1.propKey = QStringLiteral("street_lamp");
    lamp1.socketBone = QStringLiteral("floor"); lamp1.worldPos = QVector3D(-1.5f, 0.0f, -0.9f);
    StagePropItem lamp2 = lamp1;
    lamp2.id = QStringLiteral("ss_lamp2"); lamp2.worldPos = QVector3D(1.5f, 0.0f, -0.9f);
    StagePropItem blade;
    blade.id = QStringLiteral("ss_katana"); blade.propKey = QStringLiteral("katana");
    blade.socketBone = QStringLiteral("rightHand"); blade.gripOffset = QVector3D(0.0f, 0.02f, 0.0f);
    rooftop.props = {fence, lamp1, lamp2, blade};
    sets.append(rooftop);

    StageSetPreset dojo;
    dojo.id = QStringLiteral("dojo-arena");
    dojo.name = QStringLiteral("Dojo Arena Set");
    dojo.lightYawDeg = 25.0;
    dojo.lightPitchDeg = 48.0;
    dojo.backdropMode = 0;
    StagePropItem t1, t2, t3;
    t1.id = QStringLiteral("ss_torii1"); t1.propKey = QStringLiteral("torii_gate"); t1.socketBone = QStringLiteral("floor"); t1.worldPos = QVector3D(-1.6f, 0.0f, -1.5f);
    t2 = t1; t2.id = QStringLiteral("ss_torii2"); t2.worldPos = QVector3D(1.6f, 0.0f, -1.5f);
    t3.id = QStringLiteral("ss_ped"); t3.propKey = QStringLiteral("manga_pedestal"); t3.socketBone = QStringLiteral("floor"); t3.worldPos = QVector3D(0.0f, 0.0f, -1.8f);
    dojo.props = {t1, t2, t3};
    sets.append(dojo);

    StageSetPreset cafe;
    cafe.id = QStringLiteral("cafe-interior");
    cafe.name = QStringLiteral("Manga Cafe Interior Set");
    cafe.lightYawDeg = -35.0;
    cafe.lightPitchDeg = 40.0;
    cafe.backdropMode = 2;
    StagePropItem d1, d2, ct;
    d1.id = QStringLiteral("ss_desk1"); d1.propKey = QStringLiteral("classroom_desk"); d1.socketBone = QStringLiteral("floor"); d1.worldPos = QVector3D(-0.75f, 0.0f, -0.35f);
    d2 = d1; d2.id = QStringLiteral("ss_desk2"); d2.worldPos = QVector3D(0.75f, 0.0f, -0.35f);
    ct.id = QStringLiteral("ss_cafe_t"); ct.propKey = QStringLiteral("cafe_table"); ct.socketBone = QStringLiteral("floor"); ct.worldPos = QVector3D(0.0f, 0.0f, 0.6f);
    cafe.props = {d1, d2, ct};
    sets.append(cafe);

    StageSetPreset shrine;
    shrine.id = QStringLiteral("shrine-dusk");
    shrine.name = QStringLiteral("Shrine Dusk Set");
    shrine.lightYawDeg = 60.0;
    shrine.lightPitchDeg = 20.0;
    shrine.backdropMode = 3;
    StagePropItem sg, lA, lB, arch;
    sg.id = QStringLiteral("ss_torii_big"); sg.propKey = QStringLiteral("torii_gate"); sg.socketBone = QStringLiteral("floor"); sg.worldPos = QVector3D(0.0f, 0.0f, -2.0f);
    lA.id = QStringLiteral("ss_slantern1"); lA.propKey = QStringLiteral("shrine_lantern"); lA.socketBone = QStringLiteral("floor"); lA.worldPos = QVector3D(-0.9f, 0.0f, -0.8f);
    lB = lA; lB.id = QStringLiteral("ss_slantern2"); lB.worldPos = QVector3D(0.9f, 0.0f, -0.8f);
    arch.id = QStringLiteral("ss_arch"); arch.propKey = QStringLiteral("cyber_arch"); arch.socketBone = QStringLiteral("floor"); arch.worldPos = QVector3D(0.0f, 0.0f, -3.5f);
    shrine.props = {sg, lA, lB, arch};
    sets.append(shrine);

    return sets;
}

bool StudioSession::applyStageSetToActivePanel(const QString &stageSetId)
{
    const QList<StageSetPreset> sets = availableStageSets();
    StageSetPreset found;
    bool hasFound = false;
    for (const StageSetPreset &s : sets) {
        if (s.id == stageSetId) { found = s; hasFound = true; break; }
    }
    if (!hasFound || !activePanel() || !activePanel()->scene3d.enabled) return false;

    mutateWithUndo([&](ProjectDocument &doc) {
        PanelNode &panel = doc.pages[m_activePageIndex].panels[m_activePanelIndex];
        panel.scene3d.props = found.props;
        /* Attach unassigned hand-socket props to lead character automatically */
        for (StagePropItem &p : panel.scene3d.props) {
            if (p.characterId.isEmpty() && p.socketBone.compare(QLatin1String("floor"), Qt::CaseInsensitive) != 0
                && !panel.scene3d.characters.isEmpty()) {
                p.characterId = panel.scene3d.characters.first().id;
            }
        }
        panel.scene3d.lt.lightYawDeg = found.lightYawDeg;
        panel.scene3d.lt.lightPitchDeg = found.lightPitchDeg;
        panel.scene3d.lt.backdropMode = found.backdropMode;
        doc.history.prepend(QStringLiteral("Applied StageSet '%1' to %2").arg(found.name, panel.label));
    });
    Q_EMIT documentChanged();
    return true;
}

void StudioSession::setWorldState(const WorldStateGraph &ws, bool pushUndo)
{
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.worldState = ws;
    }, pushUndo);
    Q_EMIT documentChanged();
}

void StudioSession::setOptInFeedbackEnabled(bool enabled)
{
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.worldState.optInFeedbackEnabled = enabled;
        doc.history.prepend(enabled
            ? QStringLiteral("Enabled opt-in local creative feedback log.")
            : QStringLiteral("Disabled opt-in local creative feedback log (private mode)."));
    }, false);
    Q_EMIT documentChanged();
}

bool StudioSession::applySurgicalDirectiveToActivePanel(const QString &directiveText, QString *summaryOut)
{
    const PanelNode *p0 = activePanel();
    if (!p0 || !p0->scene3d.enabled) {
        if (summaryOut) *summaryOut = QStringLiteral("Select an active 3D panel first.");
        return false;
    }
    CrowAi::SurgicalEditResult res;
    mutateWithUndo([&](ProjectDocument &doc) {
        CrowAi::MangaWorldEngine::syncWorldStateFromDocument(doc);
        PanelNode &cur = doc.pages[m_activePageIndex].panels[m_activePanelIndex];
        res = CrowAi::MangaWorldEngine::applySurgicalDirective(cur.scene3d, &doc.worldState, directiveText, 0);
        if (res.applied) {
            doc.history.prepend(QStringLiteral("Surgical directive on %1: %2").arg(cur.label, res.changedFields.join(QStringLiteral(", "))));
        }
    }, true);
    if (summaryOut) *summaryOut = res.summary;
    if (res.applied) {
        Q_EMIT documentChanged();
    }
    return res.applied;
}

CrowAi::ContinuityReport StudioSession::auditChapterContinuity() const
{
    return CrowAi::MangaWorldEngine::auditContinuity(m_document);
}

int StudioSession::autoFixChapterContinuity()
{
    int fixed = 0;
    mutateWithUndo([&](ProjectDocument &doc) {
        fixed = CrowAi::MangaWorldEngine::autoFixContinuity(doc);
        if (fixed > 0) {
            doc.history.prepend(QStringLiteral("Auto-fixed %1 World State continuity issue(s).").arg(fixed));
        }
    }, true);
    if (fixed > 0) {
        Q_EMIT documentChanged();
    }
    return fixed;
}

void StudioSession::loadAutonomousChapter(const CrowAi::ChapterGenerationSpec &spec)
{
    pushUndoSnapshot();
    m_document = CrowAi::MangaWorldEngine::generateAutonomousChapter(spec);
    m_activePageIndex = 0;
    m_activePanelIndex = m_document.pages.isEmpty() || m_document.pages[0].panels.isEmpty() ? -1 : 0;
    m_activeBalloonIndex = -1;
    m_activeObjectIndex = -1;
    m_document.history.prepend(QStringLiteral("Generated autonomous chapter '%1' (%2 pages, 0 continuity errors).")
        .arg(m_document.title).arg(m_document.pages.size()));
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

int StudioSession::extractActivePanel3DToVectorInk(Panel3DManager *mgr, QString *summaryOut)
{
    const PanelNode *p0 = activePanel();
    if (!p0 || !p0->scene3d.enabled || !mgr) {
        if (summaryOut) *summaryOut = QStringLiteral("Select an active 3D panel first.");
        return 0;
    }
    const auto instances = Panel3DManager::toRenderInstances(p0->scene3d, *mgr);
    const Render3D::Camera3DParams camParams = Panel3DManager::toRenderCamera(p0->scene3d.camera);
    const double aspect = std::max(0.25, p0->normalizedRect.width() / std::max(0.05, p0->normalizedRect.height()));
    const Render3D::CameraMatrices cam = Render3D::PoseEngine::computeCameraMatrices(instances, camParams, static_cast<float>(aspect));
    const float lyR = static_cast<float>(p0->scene3d.lt.lightYawDeg * 3.1415926535 / 180.0);
    const float lpR = static_cast<float>(p0->scene3d.lt.lightPitchDeg * 3.1415926535 / 180.0);
    const QVector3D lightDir(std::cos(lpR) * std::sin(lyR), std::sin(lpR), std::cos(lpR) * std::cos(lyR));
    const Render3D::LtRenderOutput cond = mgr->renderPanelConditioning(p0->scene3d, 512, 512);
    const auto res = Render3D::VectorLineArtExtractor::extractFromScene(
        instances, cam, lightDir, 512, 512, cond.depthMap);
    if (summaryOut) *summaryOut = res.summary;
    if (!res.success || res.strokes.isEmpty()) return 0;

    mutateActivePageWithDeltaUndo([&](PageNode &pg) {
        if (m_activePanelIndex >= 0 && m_activePanelIndex < pg.panels.size()) {
            pg.panels[m_activePanelIndex].strokes.append(res.strokes);
        }
    }, true);
    Q_EMIT documentChanged();
    return static_cast<int>(res.strokes.size());
}

CrowAi::VisualRefineResult StudioSession::runVisualSelfCriticOnActivePage(Panel3DManager *mgr)
{
    CrowAi::VisualRefineResult vr;
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return vr;
    }
    mutateWithUndo([&](ProjectDocument &doc) {
        vr = CrowAi::MangaVisualCritic::critiqueAndRefinePage(
            doc.pages[m_activePageIndex], &doc.worldState, mgr, 2);
        doc.history.prepend(QStringLiteral("Visual Critic refined %1: %2 -> %3 (%4 fixes)")
            .arg(doc.pages[m_activePageIndex].title)
            .arg(vr.scoreBefore).arg(vr.scoreAfter).arg(vr.fixesApplied));
    }, true);
    Q_EMIT documentChanged();
    return vr;
}

bool StudioSession::applyActivePanelBoneRotations(const QList<Panel3DBoneRotation> &rotations, const QString &historyNote)
{
    const PanelNode *p0 = activePanel();
    if (!p0 || !p0->scene3d.enabled || p0->scene3d.characters.isEmpty()) {
        return false;
    }
    const QList<Panel3DBoneRotation> rotsCopy = rotations;
    const QString noteCopy = historyNote;
    mutateWithUndo([&](ProjectDocument &doc) {
        PanelNode &cur = doc.pages[m_activePageIndex].panels[m_activePanelIndex];
        /* Never silently unbake a Baked panel; keep renderState so stale-bake badge alerts the artist. */
        cur.scene3d.characters[0].posePreset = QStringLiteral("T-Pose");
        cur.scene3d.characters[0].vrmaFilePath.clear();
        cur.scene3d.characters[0].boneRotations = rotsCopy;
        doc.history.prepend(QStringLiteral("%1 on %2").arg(noteCopy, cur.label));
    });
    Q_EMIT documentChanged();
    return true;
}

bool StudioSession::applyActivePanelAiFinish(Panel3DManager *manager, const QImage &aiImage, const QString &aiTag, QString *errorOut)
{
    const PanelNode *p0 = activePanel();
    if (!p0 || !p0->scene3d.enabled || manager == nullptr || aiImage.isNull()) {
        if (errorOut) *errorOut = QStringLiteral("No active 3D panel, manager, or valid AI image available.");
        return false;
    }
    const QString blobsDir = manager->projectBlobsRoot().isEmpty()
        ? QDir::temp().filePath(QStringLiteral("crow_studio_blobs"))
        : manager->projectBlobsRoot();
    const QString aiBlobName = Panel3DManager::writeContentAddressedPng(blobsDir, aiImage, errorOut);
    if (aiBlobName.isEmpty()) {
        return false;
    }
    const QString targetPanelId = p0->id;
    const QString targetPanelLabel = p0->label;
    const QString layerId = QStringLiteral("ai-finish-%1").arg(targetPanelId);
    const QString layerName = QStringLiteral("AI Finish - %1").arg(targetPanelLabel);
    const QString tagCopy = aiTag.trimmed().isEmpty() ? QStringLiteral("local_ai_finish") : aiTag.trimmed();

    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &pg = doc.pages[m_activePageIndex];
        PanelNode &panel = pg.panels[m_activePanelIndex];
        /* Preserve panel.scene3d.bakedInkBlobPath / bakedToneBlobPath untouched; record AI finish on its own provenance-tagged layer */
        panel.scene3d.aiProvenanceTag = tagCopy;
        int existingIdx = -1;
        for (int i = 0; i < pg.layers.size(); ++i) {
            if (pg.layers[i].id == layerId) { existingIdx = i; break; }
        }
        LayerNode aiLayer;
        aiLayer.id = layerId;
        aiLayer.name = layerName;
        aiLayer.visible = true;
        aiLayer.opacity = 1.0;
        aiLayer.blendMode = LayerBlendMode::Normal;
        aiLayer.rasterImagePath = aiBlobName;
        aiLayer.aiProvenanceTag = tagCopy;
        aiLayer.rasterPanelId = targetPanelId;
        if (existingIdx >= 0) {
            pg.layers[existingIdx] = aiLayer;
        } else {
            pg.layers.append(aiLayer);
        }
        doc.history.prepend(QStringLiteral("Accepted Local AI Finish (%1) on %2").arg(tagCopy, panel.label));
    });
    Q_EMIT documentChanged();
    return true;
}

bool StudioSession::smartFillActivePanelAt(const QPointF &pageNormPoint, const QColor &color, Panel3DManager *mgr, int gapCloseRadiusPx)
{
    if (!color.isValid() || m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return false;
    }
    const PageNode &pc = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= pc.panels.size()) {
        return false;
    }
    const PanelNode &panel = pc.panels[m_activePanelIndex];
    const QRectF pr = panel.normalizedRect;
    const qreal pw = std::max(1.0e-4, pr.width());
    const qreal ph = std::max(1.0e-4, pr.height());
    const qreal lx = std::clamp((pageNormPoint.x() - pr.left()) / pw, 0.0, 1.0);
    const qreal ly = std::clamp((pageNormPoint.y() - pr.top()) / ph, 0.0, 1.0);

    const int maxDim = 512;
    const int rw = (pw >= ph) ? maxDim : std::max(32, qRound(maxDim * (pw / ph)));
    const int rh = (ph > pw) ? maxDim : std::max(32, qRound(maxDim * (ph / pw)));
    QImage lineart(rw, rh, QImage::Format_RGBA8888);
    lineart.fill(Qt::white);
    QPainter lp(&lineart);
    if (panel.scene3d.enabled && mgr) {
        const auto r3d = mgr->renderPanelScene(panel.scene3d, rw, rh, false);
        if (r3d.success && !r3d.inkLayer.isNull()) {
            lp.drawImage(QRect(0, 0, rw, rh), r3d.inkLayer);
        }
    }
    for (const StrokeNode &sn : panel.strokes) {
        if (sn.tool == QLatin1String("Ink") || sn.tool == QLatin1String("Pencil")) {
            StrokeEngine::paintTo(lp, sn, QRectF(0, 0, rw, rh), 0.0);
        }
    }
    lp.end();

    const QPoint seedPx(std::clamp(qRound(lx * (rw - 1)), 0, rw - 1),
                        std::clamp(qRound(ly * (rh - 1)), 0, rh - 1));
    const QImage fillMask = StrokeEngine::smartGapClosingFill(lineart, seedPx, color, std::clamp(gapCloseRadiusPx, 1, 16), 1);

    qint64 filledPx = 0;
    const qint64 totalPx = static_cast<qint64>(rw) * static_cast<qint64>(rh);
    for (int y = 0; y < rh; ++y) {
        const uchar *row = fillMask.constScanLine(y);
        for (int x = 0; x < rw; ++x) {
            if (row[x * 4 + 3] > 20) ++filledPx;
        }
    }
    if (filledPx <= 16 || filledPx >= static_cast<qint64>(totalPx * 0.98)) {
        fillActivePanel(color);
        return false;
    }

    const QString blobsDir = (mgr && !mgr->projectBlobsRoot().isEmpty())
        ? mgr->projectBlobsRoot()
        : QDir::temp().filePath(QStringLiteral("crow_studio_blobs"));
    QString err;
    const QString blobName = Panel3DManager::writeContentAddressedPng(blobsDir, fillMask, &err);
    if (blobName.isEmpty()) {
        fillActivePanel(color);
        return false;
    }

    const QString targetPanelId = panel.id;
    const QString targetPanelLabel = panel.label;
    const QString shortTag = QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &pg = doc.pages[m_activePageIndex];
        LayerNode fillLayer;
        fillLayer.id = QStringLiteral("smart-fill-%1").arg(shortTag);
        fillLayer.name = QStringLiteral("Smart Fill - %1").arg(targetPanelLabel);
        fillLayer.visible = true;
        fillLayer.opacity = 1.0;
        fillLayer.blendMode = LayerBlendMode::Normal;
        fillLayer.rasterImagePath = blobName;
        fillLayer.rasterPanelId = targetPanelId;

        int insertIdx = static_cast<int>(pg.layers.size());
        for (int i = 0; i < pg.layers.size(); ++i) {
            if (pg.layers[i].name.compare(QLatin1String("Drawing"), Qt::CaseInsensitive) == 0) {
                insertIdx = i;
                break;
            }
        }
        pg.layers.insert(insertIdx, fillLayer);
        doc.history.prepend(QStringLiteral("Gap-Closing Smart Fill on %1 (%2 px)").arg(targetPanelLabel).arg(filledPx));
    });
    Q_EMIT documentChanged();
    return true;
}

bool StudioSession::importMangaPageImage(const QImage &pageImg, Panel3DManager *mgr, bool rtlReadingOrder, QString *summaryOut)
{
    const CrowAi::ImportedMangaPage imp = CrowAi::MangaPageImporter::importFromImage(pageImg, rtlReadingOrder);
    if (!imp.success) {
        if (summaryOut) *summaryOut = imp.summary;
        return false;
    }
    const QString blobsDir = (mgr && !mgr->projectBlobsRoot().isEmpty())
        ? mgr->projectBlobsRoot()
        : QDir::temp().filePath(QStringLiteral("crow_studio_blobs"));
    PageNode newPage = imp.page;
    for (int i = 0; i < imp.panelInkLayers.size() && i < newPage.panels.size(); ++i) {
        QString err;
        const QString blobName = Panel3DManager::writeContentAddressedPng(blobsDir, imp.panelInkLayers[i], &err);
        if (!blobName.isEmpty()) {
            LayerNode inkLayer;
            inkLayer.id = QStringLiteral("imp-ink-%1").arg(newPage.panels[i].id);
            inkLayer.name = QStringLiteral("Imported Ink - %1").arg(newPage.panels[i].label);
            inkLayer.visible = true;
            inkLayer.opacity = 1.0;
            inkLayer.blendMode = LayerBlendMode::Normal;
            inkLayer.rasterImagePath = blobName;
            inkLayer.rasterPanelId = newPage.panels[i].id;
            newPage.layers.append(inkLayer);
        }
    }
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.pages.append(newPage);
        m_activePageIndex = static_cast<int>(doc.pages.size()) - 1;
        m_activePanelIndex = newPage.panels.isEmpty() ? -1 : 0;
        m_activeBalloonIndex = -1;
        m_activeObjectIndex = -1;
        doc.history.prepend(imp.summary);
    });
    if (summaryOut) *summaryOut = imp.summary;
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
    return true;
}


void StudioSession::setActiveObjectDepth(int depth)
{
    const SceneObjectNode *o = activeObject();
    if (!o || o->depth == depth) return;
    const int pg = m_activePageIndex, pn = m_activePanelIndex, oi = m_activeObjectIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.pages[pg].panels[pn].objects[oi].depth = depth;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveObjectRotation(qreal degrees)
{
    const SceneObjectNode *o = activeObject();
    if (!o || qFuzzyCompare(o->rotation, degrees)) return;
    const int pg = m_activePageIndex, pn = m_activePanelIndex, oi = m_activeObjectIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.pages[pg].panels[pn].objects[oi].rotation = degrees;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveObjectScale(qreal scale)
{
    const SceneObjectNode *o = activeObject();
    if (!o || qFuzzyCompare(o->scale, scale)) return;
    const int pg = m_activePageIndex, pn = m_activePanelIndex, oi = m_activeObjectIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.pages[pg].panels[pn].objects[oi].scale = scale;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveObjectOpacity(qreal opacity)
{
    const SceneObjectNode *o = activeObject();
    const qreal clamped = qBound(0.0, opacity, 1.0);
    if (!o || qFuzzyCompare(o->opacity, clamped)) return;
    const int pg = m_activePageIndex, pn = m_activePanelIndex, oi = m_activeObjectIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.pages[pg].panels[pn].objects[oi].opacity = clamped;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActivePanelCompositionHint(const QString &hint)
{
    const PanelNode *p = activePanel();
    if (!p || p->compositionHint == hint) return;
    const int pg = m_activePageIndex, pn = m_activePanelIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.pages[pg].panels[pn].compositionHint = hint;
    });
    Q_EMIT documentChanged();
}

void StudioSession::addMaterialToLibrary(const MaterialAsset &asset, const MaterialCard &card)
{
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.materialAssets.append(asset);
        doc.materials.append(card);
    });
    Q_EMIT documentChanged();
}

PerspectiveRulerConfig StudioSession::activePagePerspectiveRuler() const
{
    const PageNode *p = activePage();
    return p ? p->perspectiveRuler : PerspectiveRulerConfig{};
}

void StudioSession::setActivePagePerspectiveRuler(const PerspectiveRulerConfig &cfg, bool pushUndo)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }
    if (pushUndo) {
        pushPageDeltaUndo(m_activePageIndex);
    }
    m_document.pages.detach();
    PerspectiveRulerConfig clean = cfg;
    clean.pointCount = std::clamp(clean.pointCount, 1, 3);
    clean.gridDensity = std::clamp(clean.gridDensity, 4, 24);
    m_document.pages[m_activePageIndex].perspectiveRuler = clean;
    Q_EMIT documentChanged();
}

void StudioSession::togglePerspectiveRuler(int pointCount)
{
    PerspectiveRulerConfig cur = activePagePerspectiveRuler();
    const int pc = std::clamp(pointCount, 1, 3);
    if (cur.enabled && cur.pointCount == pc) {
        cur.enabled = false;
    } else {
        cur.enabled = true;
        cur.pointCount = pc;
        if (pc == 1) {
            cur.vp1 = QPointF(0.50, cur.horizonY);
        } else if (cur.vp1 == cur.vp2) {
            cur.vp1 = QPointF(0.08, cur.horizonY);
            cur.vp2 = QPointF(0.92, cur.horizonY);
        }
    }
    setActivePagePerspectiveRuler(cur, true);
}

bool StudioSession::syncPerspectiveRulerTo3DCamera(Panel3DManager *mgr)
{
    const PanelNode *panel = activePanel();
    const PageNode *page = activePage();
    if (!panel || !page || !panel->scene3d.enabled || !mgr) {
        return false;
    }
    const auto instances = Panel3DManager::toRenderInstances(panel->scene3d, *mgr);
    const Render3D::Camera3DParams camParams = Panel3DManager::toRenderCamera(panel->scene3d.camera);
    const QRectF pRect = panel->normalizedRect;
    const double pageAspect = (m_document.pageSpec.trimHeightMm > 1.0)
        ? (m_document.pageSpec.trimWidthMm / m_document.pageSpec.trimHeightMm) : (182.0 / 257.0);
    const float panelAspect = static_cast<float>(std::max(0.15, (pRect.width() * pageAspect) / std::max(0.01, pRect.height())));
    const Render3D::CameraMatrices camMat = Render3D::PoseEngine::computeCameraMatrices(instances, camParams, panelAspect);
    const Render3D::ProjectedPerspectiveRuler proj = Render3D::PoseEngine::projectCameraToPerspectiveRuler(camMat, pRect);
    if (!proj.valid) {
        return false;
    }
    PerspectiveRulerConfig cfg = activePagePerspectiveRuler();
    cfg.enabled = true;
    cfg.pointCount = std::clamp(proj.mode, 1, 3);
    cfg.horizonY = proj.horizonY;
    cfg.vp1 = proj.vp1;
    cfg.vp2 = proj.vp2;
    cfg.vp3 = proj.vp3;
    cfg.snapStrokes = true;
    setActivePagePerspectiveRuler(cfg, true);
    return true;
}

QList<StyleFormPack> StudioSession::availableStyleFormPacks()
{
    StyleFormPack shonen;
    shonen.id = QStringLiteral("shonen-ink");
    shonen.name = QStringLiteral("Shonen Ink Classic");
    shonen.ltStyleMode = 0;
    shonen.lineThickness = 1.45;
    shonen.screentoneDensity = 0.55;
    shonen.screentonePitchPx = 5.0;
    shonen.screentoneAngleDeg = 45.0;
    shonen.toneBands = 3;
    shonen.enableFaceSdf = true;
    shonen.enableHairAngelRing = true;
    shonen.crosshatchStrength = 0.35;

    StyleFormPack seinen;
    seinen.id = QStringLiteral("seinen-noir");
    seinen.name = QStringLiteral("Seinen Noir Crosshatch");
    seinen.ltStyleMode = 0;
    seinen.lineThickness = 1.65;
    seinen.screentoneDensity = 0.72;
    seinen.screentonePitchPx = 4.5;
    seinen.screentoneAngleDeg = 30.0;
    seinen.toneBands = 4;
    seinen.enableFaceSdf = false;
    seinen.enableHairAngelRing = false;
    seinen.crosshatchStrength = 0.68;

    StyleFormPack shojo;
    shojo.id = QStringLiteral("shojo-pastel");
    shojo.name = QStringLiteral("Shojo Pastel Screentone");
    shojo.ltStyleMode = 0;
    shojo.lineThickness = 0.95;
    shojo.screentoneDensity = 0.36;
    shojo.screentonePitchPx = 4.0;
    shojo.screentoneAngleDeg = 60.0;
    shojo.toneBands = 2;
    shojo.enableFaceSdf = true;
    shojo.enableHairAngelRing = true;
    shojo.crosshatchStrength = 0.12;

    StyleFormPack webtoon;
    webtoon.id = QStringLiteral("webtoon-color");
    webtoon.name = QStringLiteral("Webtoon Full Color");
    webtoon.ltStyleMode = 2;
    webtoon.lineThickness = 1.10;
    webtoon.screentoneDensity = 0.25;
    webtoon.screentonePitchPx = 6.0;
    webtoon.screentoneAngleDeg = 45.0;
    webtoon.toneBands = 3;
    webtoon.enableFaceSdf = true;
    webtoon.enableHairAngelRing = true;
    webtoon.crosshatchStrength = 0.08;

    StyleFormPack wash;
    wash.id = QStringLiteral("editorial-wash");
    wash.name = QStringLiteral("Editorial Greyscale Wash");
    wash.ltStyleMode = 1;
    wash.lineThickness = 1.30;
    wash.screentoneDensity = 0.48;
    wash.screentonePitchPx = 5.5;
    wash.screentoneAngleDeg = 45.0;
    wash.toneBands = 5;
    wash.enableFaceSdf = true;
    wash.enableHairAngelRing = true;
    wash.crosshatchStrength = 0.22;

    return {shonen, seinen, shojo, webtoon, wash};
}

void StudioSession::applyStyleFormPack(const StyleFormPack &pack, bool applyToAllExistingPanels)
{
    const StyleFormPack packCopy = pack;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.styleFormPack = packCopy;
        if (applyToAllExistingPanels) {
            for (PageNode &pg : doc.pages) {
                for (PanelNode &pn : pg.panels) {
                    if (pn.scene3d.enabled && !pn.scene3d.overrideStylePack) {
                        pn.scene3d.lt.styleMode = packCopy.ltStyleMode;
                        pn.scene3d.lt.lineThickness = packCopy.lineThickness;
                        pn.scene3d.lt.screentoneDensity = packCopy.screentoneDensity;
                        pn.scene3d.lt.screentonePitchPx = packCopy.screentonePitchPx;
                        pn.scene3d.lt.screentoneAngleDeg = packCopy.screentoneAngleDeg;
                        pn.scene3d.lt.toneBands = packCopy.toneBands;
                        pn.scene3d.lt.enableFaceSdf = packCopy.enableFaceSdf;
                        pn.scene3d.lt.enableHairAngelRing = packCopy.enableHairAngelRing;
                        pn.scene3d.lt.crosshatchStrength = packCopy.crosshatchStrength;
                        /* Preserve PanelRenderState::Baked so frozen panels flag stale instead of silently unbaking. */
                    }
                }
            }
        }
        doc.history.prepend(QStringLiteral("%1 StyleFormPack '%2'")
            .arg(packCopy.locked ? QStringLiteral("Locked") : QStringLiteral("Applied"), packCopy.name));
    });
    Q_EMIT documentChanged();
}
