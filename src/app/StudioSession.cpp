#include "StudioSession.h"
#include "drawing/VectorEraser.h"
#include "Panel3DManager.h"
#include "AssistGatewayClient.h"
#include "MockAssistBroker.h"
#include "drawing/StrokeEngine.h"
#include "provider/ProviderTypes.h"

#include <QDateTime>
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
    for (int index = 0; index < page.panels.size(); ++index) {
        page.panels[index].id = QString("panel-%1").arg(index + 1);
        page.panels[index].label = QString("Panel %1").arg(index + 1);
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
        if (page->panels[index].normalizedRect.contains(normalizedPoint)) {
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

StudioSession::SessionSnapshot StudioSession::currentSnapshot() const
{
    SessionSnapshot snapshot;
    snapshot.document = m_document;
    snapshot.activePageIndex = m_activePageIndex;
    snapshot.activePanelIndex = m_activePanelIndex;
    snapshot.activeBalloonIndex = m_activeBalloonIndex;
    snapshot.activeObjectIndex = m_activeObjectIndex;
    return snapshot;
}

void StudioSession::restoreSnapshot(const SessionSnapshot &snapshot)
{
    m_document = snapshot.document;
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
    m_undoStack.append(currentSnapshot());
    while (m_undoStack.size() > maxUndoDepth()) {
        m_undoStack.removeFirst();
    }
    m_redoStack.clear();
}

void StudioSession::captureUndoPoint()
{
    pushUndoSnapshot();
}

void StudioSession::undo()
{
    if (!canUndo()) {
        return;
    }

    m_redoStack.append(currentSnapshot());
    const SessionSnapshot snapshot = m_undoStack.takeLast();
    restoreSnapshot(snapshot);

    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::redo()
{
    if (!canRedo()) {
        return;
    }

    m_undoStack.append(currentSnapshot());
    const SessionSnapshot snapshot = m_redoStack.takeLast();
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
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }

    PageNode &page = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= page.panels.size()) {
        return;
    }

    pushUndoSnapshot();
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
    m_document.history.append(QString("Split %1 on %2").arg(original.label, page.title));

    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

bool StudioSession::slantSplitActivePanel(qreal slantOffset)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return false;
    }
    PageNode &page = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= page.panels.size()) {
        return false;
    }
    const PanelNode original = page.panels[m_activePanelIndex];
    const QRectF r = original.normalizedRect;
    if (r.width() < 0.12 || r.height() < 0.12) {
        return false;
    }

    pushUndoSnapshot();
    PageNode &pg = m_document.pages[m_activePageIndex];
    PanelNode first = original;
    PanelNode second = original;
    constexpr qreal gutter = 0.018;

    if (r.width() >= r.height()) {
        const qreal slant = std::clamp(slantOffset, -r.width() * 0.25, r.width() * 0.25);
        const qreal midTop = r.center().x() + slant;
        const qreal midBot = r.center().x() - slant;
        const qreal halfG = gutter * 0.5;
        first.polygonCorners = {
            QPointF(r.left(), r.top()),
            QPointF(midTop - halfG, r.top()),
            QPointF(midBot - halfG, r.bottom()),
            QPointF(r.left(), r.bottom())
        };
        second.polygonCorners = {
            QPointF(midTop + halfG, r.top()),
            QPointF(r.right(), r.top()),
            QPointF(r.right(), r.bottom()),
            QPointF(midBot + halfG, r.bottom())
        };
        first.normalizedRect = QPolygonF(first.polygonCorners).boundingRect();
        second.normalizedRect = QPolygonF(second.polygonCorners).boundingRect();
    } else {
        const qreal slant = std::clamp(slantOffset, -r.height() * 0.25, r.height() * 0.25);
        const qreal midLeft = r.center().y() - slant;
        const qreal midRight = r.center().y() + slant;
        const qreal halfG = gutter * 0.5;
        first.polygonCorners = {
            QPointF(r.left(), r.top()),
            QPointF(r.right(), r.top()),
            QPointF(r.right(), midRight - halfG),
            QPointF(r.left(), midLeft - halfG)
        };
        second.polygonCorners = {
            QPointF(r.left(), midLeft + halfG),
            QPointF(r.right(), midRight + halfG),
            QPointF(r.right(), r.bottom()),
            QPointF(r.left(), r.bottom())
        };
        first.normalizedRect = QPolygonF(first.polygonCorners).boundingRect();
        second.normalizedRect = QPolygonF(second.polygonCorners).boundingRect();
    }

    second.id = QStringLiteral("panel-slant-%1").arg(QDateTime::currentMSecsSinceEpoch() % 100000);
    second.beat = original.beat + QStringLiteral(" (action counter)");
    pg.panels[m_activePanelIndex] = first;
    pg.panels.insert(m_activePanelIndex + 1, second);
    renumberPanels(pg);
    renumberBalloons(pg.panels[m_activePanelIndex]);
    renumberBalloons(pg.panels[m_activePanelIndex + 1]);
    m_document.history.prepend(QStringLiteral("Slant-split %1 into dynamic diagonal panels").arg(original.label));
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
    return true;
}

void StudioSession::addBalloonToActivePanel(const QPointF &normalizedPoint)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }

    PageNode &page = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= page.panels.size()) {
        return;
    }

    pushUndoSnapshot();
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
    m_document.history.append(QString("Added %1 to %2 on %3").arg(panel.balloons.back().label, panel.label, page.title));
    m_activeBalloonIndex = panel.balloons.size() - 1;
    m_activeObjectIndex = -1;

    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::cycleToneOnPanel(int panelIndex)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }

    PageNode &page = m_document.pages[m_activePageIndex];
    if (panelIndex < 0 || panelIndex >= page.panels.size()) {
        return;
    }

    pushUndoSnapshot();
    PanelNode &panel = page.panels[panelIndex];
    panel.tonePreset = nextTonePreset(panel.tonePreset);
    panel.finishHint = panel.tonePreset == "None"
        ? "Tone cleared. Recheck black balance before final polish."
        : QString("%1 applied. Tune the page rhythm before final polish.").arg(panel.tonePreset);
    m_activePanelIndex = panelIndex;
    m_activeBalloonIndex = -1;
    m_activeObjectIndex = -1;
    m_document.history.append(QString("Set %1 tone on %2 to %3").arg(panel.label, page.title, panel.tonePreset));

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
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }

    const PageNode &constPage = m_document.pages.at(m_activePageIndex);
    if (layerIndex < 0 || layerIndex >= constPage.layers.size()) {
        return;
    }
    if (constPage.layers.at(layerIndex).visible == visible) {
        return;
    }

    pushUndoSnapshot();
    PageNode &page = m_document.pages[m_activePageIndex];
    LayerNode &layer = page.layers[layerIndex];
    layer.visible = visible;
    m_document.history.append(QString("%1 layer %2 on %3")
        .arg(visible ? "Enabled" : "Disabled", layer.name, page.title));

    Q_EMIT documentChanged();
}

void StudioSession::setLayerOpacity(int layerIndex, qreal opacity)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }
    const PageNode &constPage = m_document.pages.at(m_activePageIndex);
    if (layerIndex < 0 || layerIndex >= constPage.layers.size()) {
        return;
    }
    opacity = qBound(0.0, opacity, 1.0);
    if (qFuzzyCompare(constPage.layers.at(layerIndex).opacity, opacity)) {
        return;
    }
    pushUndoSnapshot();
    m_document.pages[m_activePageIndex].layers[layerIndex].opacity = opacity;
    Q_EMIT documentChanged();
}

void StudioSession::setLayerBlendMode(int layerIndex, LayerBlendMode mode)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }
    const PageNode &constPage = m_document.pages.at(m_activePageIndex);
    if (layerIndex < 0 || layerIndex >= constPage.layers.size()) {
        return;
    }
    if (constPage.layers.at(layerIndex).blendMode == mode) {
        return;
    }
    pushUndoSnapshot();
    m_document.pages[m_activePageIndex].layers[layerIndex].blendMode = mode;
    Q_EMIT documentChanged();
}

void StudioSession::setLayerLocked(int layerIndex, bool locked)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }
    const PageNode &constPage = m_document.pages.at(m_activePageIndex);
    if (layerIndex < 0 || layerIndex >= constPage.layers.size()) {
        return;
    }
    if (constPage.layers.at(layerIndex).locked == locked) {
        return;
    }
    pushUndoSnapshot();
    m_document.pages[m_activePageIndex].layers[layerIndex].locked = locked;
    Q_EMIT documentChanged();
}

void StudioSession::moveLayer(int fromIndex, int toIndex)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }
    const PageNode &constPage = m_document.pages.at(m_activePageIndex);
    if (fromIndex < 0 || fromIndex >= constPage.layers.size() || toIndex < 0 || toIndex >= constPage.layers.size()) {
        return;
    }
    if (fromIndex == toIndex) {
        return;
    }
    pushUndoSnapshot();
    PageNode &page = m_document.pages[m_activePageIndex];
    LayerNode layer = page.layers.takeAt(fromIndex);
    page.layers.insert(toIndex, layer);
    Q_EMIT documentChanged();
}

void StudioSession::addLayer(const QString &name)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }
    PageNode &page = m_document.pages[m_activePageIndex];
    if (name.isEmpty()) {
        return;
    }
    for (const LayerNode &layer : page.layers) {
        if (layer.name == name) {
            return;
        }
    }
    pushUndoSnapshot();
    page.layers.append({name, true, 1.0, LayerBlendMode::Normal, false, QString(), static_cast<int>(page.layers.size())});
    m_document.history.append(QString("Added layer %1 to %2").arg(name, page.title));
    Q_EMIT documentChanged();
}

void StudioSession::removeLayer(int layerIndex)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }
    PageNode &page = m_document.pages[m_activePageIndex];
    if (layerIndex < 0 || layerIndex >= page.layers.size()) {
        return;
    }
    pushUndoSnapshot();
    const QString removedName = page.layers[layerIndex].name;
    page.layers.removeAt(layerIndex);
    m_document.history.append(QString("Removed layer %1 from %2").arg(removedName, page.title));
    Q_EMIT documentChanged();
}

void StudioSession::renameLayer(int layerIndex, const QString &newName)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }
    PageNode &page = m_document.pages[m_activePageIndex];
    if (layerIndex < 0 || layerIndex >= page.layers.size() || newName.isEmpty()) {
        return;
    }
    pushUndoSnapshot();
    const QString oldName = page.layers[layerIndex].name;
    page.layers[layerIndex].name = newName;
    for (PanelNode &panel : page.panels) {
        for (StrokeNode &stroke : panel.strokes) {
            if (stroke.layerName == oldName) {
                stroke.layerName = newName;
            }
        }
        for (SceneObjectNode &object : panel.objects) {
            if (object.layerName == oldName) {
                object.layerName = newName;
            }
        }
    }
    m_document.history.append(QString("Renamed layer %1 to %2 on %3").arg(oldName, newName, page.title));
    Q_EMIT documentChanged();
}

void StudioSession::insertArmedMaterialAt(const QPointF &normalizedPoint)
{
    const MaterialCard *material = armedMaterial();
    if (material == nullptr) {
        return;
    }

    const int panelIndex = panelIndexAt(normalizedPoint);
    if (panelIndex < 0 || m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }

    if (material->category.contains("Panel template", Qt::CaseInsensitive)) {
        applyPanelTemplate(material->name);
        clearArmedMaterial();
        return;
    }

    PageNode &page = m_document.pages[m_activePageIndex];
    PanelNode &panel = page.panels[panelIndex];
    m_activePanelIndex = panelIndex;
    m_activeBalloonIndex = -1;

    if (material->category.contains("Balloon", Qt::CaseInsensitive) || material->category.contains("SFX", Qt::CaseInsensitive)) {
        addBalloonToActivePanel(normalizedPoint);
        if (m_activeBalloonIndex >= 0 && m_activeBalloonIndex < panel.balloons.size()) {
            panel.balloons[m_activeBalloonIndex].styleName = material->name;
            panel.balloons[m_activeBalloonIndex].text = defaultTextForBalloonStyle(material->name);
        }
        clearArmedMaterial();
        return;
    }

    qreal widthFactor = 0.22;
    qreal heightFactor = 0.15;
    if (material->category.contains("Background module", Qt::CaseInsensitive)) {
        widthFactor = 0.42;
        heightFactor = 0.18;
    } else if (material->category.contains("Background", Qt::CaseInsensitive)) {
        widthFactor = 0.50;
        heightFactor = 0.22;
    } else if (material->category.contains("Effect", Qt::CaseInsensitive)) {
        widthFactor = 0.18;
        heightFactor = 0.10;
    }

    const QRectF panelRect = panel.normalizedRect;
    const qreal objectWidth = panelRect.width() * widthFactor;
    const qreal objectHeight = panelRect.height() * heightFactor;
    const qreal marginX = panelRect.width() * 0.04;
    const qreal marginY = panelRect.height() * 0.06;

    qreal left = normalizedPoint.x() - (objectWidth / 2.0);
    qreal top = normalizedPoint.y() - (objectHeight / 2.0);
    left = qBound(panelRect.left() + marginX, left, panelRect.right() - objectWidth - marginX);
    top = qBound(panelRect.top() + marginY, top, panelRect.bottom() - objectHeight - marginY);

    pushUndoSnapshot();
    SceneObjectNode object;
    object.category = material->category;
    object.normalizedRect = QRectF(left, top, objectWidth, objectHeight);
    object.layerName = layerNameForMaterialCategory(material->category);
    object.sourceName = material->name;

    panel.objects.append(object);
    renumberObjects(panel);
    m_activeObjectIndex = panel.objects.size() - 1;
    m_document.history.append(QString("Placed %1 into %2 on %3").arg(material->name, panel.label, page.title));
    clearArmedMaterial();
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::insertObjectAtPanel(int panelIndex, const SceneObjectNode &object)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) return;
    if (panelIndex < 0) return;
    PageNode &page = m_document.pages[m_activePageIndex];
    if (panelIndex >= page.panels.size()) return;
    pushUndoSnapshot();
    PanelNode &panel = page.panels[panelIndex];
    SceneObjectNode obj = object;
    if (obj.id.isEmpty())
        obj.id = QString("obj-%1-%2").arg(QDateTime::currentMSecsSinceEpoch()).arg(panelIndex);
    panel.objects.append(obj);
    renumberObjects(panel);
    m_activePanelIndex = panelIndex;
    m_activeObjectIndex = panel.objects.size() - 1;
    m_activeBalloonIndex = -1;
    m_document.history.append(QString("Inserted object '%1' into %2").arg(obj.label, panel.label));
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
        for (const StrokeNode &stroke : panel.strokes) {
            page.looseStrokes.append(stroke);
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
    PageNode &page = m_document.pages[m_activePageIndex];
    if (panelIndex < 0 || panelIndex >= page.panels.size()) {
        return;
    }
    PanelNode &panel = page.panels[panelIndex];
    for (const StrokeNode &stroke : panel.strokes) {
        page.looseStrokes.append(stroke);
    }
    for (const SpeechBalloonNode &balloon : panel.balloons) {
        page.looseBalloons.append(balloon);
    }
    panel.strokes.clear();
    panel.balloons.clear();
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
    markBalloonCustomized(target);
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
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }
    PageNode &page = m_document.pages[m_activePageIndex];
    if (!m_templateEditMode) {
        return;
    }

    pushUndoSnapshot();
    QList<PanelNode> basePanels;
    for (const PanelNode &panel : page.panels) {
        PanelNode clone = panel;
        clone.strokes.clear();
        clone.balloons.clear();
        basePanels.append(clone);
    }
    page.panels = applyGutterToPanels(basePanels, gutter, page.looseStrokes, page.looseBalloons);
    page.templateCustomized = true;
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
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }
    if (!m_templateEditMode) {
        return;
    }
    PageNode &page = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= page.panels.size()) {
        return;
    }
    if (page.panels.size() <= 1) {
        return;
    }
    pushUndoSnapshot();
    moveSelectedPanelContentToLoose(m_activePanelIndex);
    const QString label = page.panels[m_activePanelIndex].label;
    page.panels.removeAt(m_activePanelIndex);
    renumberPanels(page);
    page.templateCustomized = true;
    m_activePanelIndex = qBound(0, m_activePanelIndex, page.panels.size() - 1);
    m_activeBalloonIndex = -1;
    m_activeObjectIndex = -1;
    m_document.history.append(QString("Removed %1 from %2 (content preserved as loose)").arg(label, page.title));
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
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }

    PageNode &page = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= page.panels.size()) {
        return;
    }

    PanelNode &panel = page.panels[m_activePanelIndex];
    if (m_activeObjectIndex >= 0 && m_activeObjectIndex < panel.objects.size()) {
        pushUndoSnapshot();
        const QString label = panel.objects[m_activeObjectIndex].sourceName;
        panel.objects.removeAt(m_activeObjectIndex);
        renumberObjects(panel);
        m_activeObjectIndex = -1;
        m_document.history.append(QString("Removed %1 from %2 on %3").arg(label, panel.label, page.title));
        Q_EMIT documentChanged();
        Q_EMIT selectionChanged();
        return;
    }

    if (m_activeBalloonIndex >= 0 && m_activeBalloonIndex < panel.balloons.size()) {
        pushUndoSnapshot();
        const QString label = panel.balloons[m_activeBalloonIndex].label;
        panel.balloons.removeAt(m_activeBalloonIndex);
        renumberBalloons(panel);
        panel.dialogue = panel.balloons.isEmpty()
            ? "Dialogue pending."
            : QString("%1 balloon(s) staged").arg(panel.balloons.size());
        m_activeBalloonIndex = -1;
        m_document.history.append(QString("Removed %1 from %2 on %3").arg(label, panel.label, page.title));
        Q_EMIT documentChanged();
        Q_EMIT selectionChanged();
        return;
    }

    if (page.panels.size() <= 1) {
        return;
    }

    pushUndoSnapshot();
    const QString label = panel.label;
    page.panels.removeAt(m_activePanelIndex);
    renumberPanels(page);
    m_activePanelIndex = qBound(0, m_activePanelIndex, page.panels.size() - 1);
    m_activeBalloonIndex = -1;
    m_activeObjectIndex = -1;
    m_document.history.append(QString("Removed %1 from %2").arg(label, page.title));
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::resizeSelectedPanelTo(const QRectF &normalizedRect)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }

    PageNode &page = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= page.panels.size()) {
        return;
    }

    PanelNode &panel = page.panels[m_activePanelIndex];
    const QRectF resized = clampRectToBounds(normalizedRect, QRectF(0.02, 0.02, 0.96, 0.96), 0.05, 0.05);
    if (panel.normalizedRect == resized) {
        return;
    }

    panel.normalizedRect = resized;
    pushUndoSnapshot();
    Q_EMIT documentChanged();
}

void StudioSession::resizeSelectedBalloonTo(const QRectF &normalizedRect)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }

    PageNode &page = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= page.panels.size()) {
        return;
    }

    PanelNode &panel = page.panels[m_activePanelIndex];
    if (m_activeBalloonIndex < 0 || m_activeBalloonIndex >= panel.balloons.size()) {
        return;
    }

    SpeechBalloonNode &balloon = panel.balloons[m_activeBalloonIndex];
    const QRectF resized = clampRectToBounds(normalizedRect, panel.normalizedRect, 0.04, 0.03, 0.01);
    if (balloon.normalizedRect == resized) {
        return;
    }

    balloon.normalizedRect = resized;
    const qreal tailX = qBound(panel.normalizedRect.left(), balloon.tailAnchor.x(), panel.normalizedRect.right());
    const qreal tailY = qBound(panel.normalizedRect.top(), balloon.tailAnchor.y(), panel.normalizedRect.bottom());
    balloon.tailAnchor = QPointF(tailX, tailY);
    pushUndoSnapshot();
    Q_EMIT documentChanged();
}

void StudioSession::resizeSelectedObjectTo(const QRectF &normalizedRect)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }

    PageNode &page = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= page.panels.size()) {
        return;
    }

    PanelNode &panel = page.panels[m_activePanelIndex];
    if (m_activeObjectIndex < 0 || m_activeObjectIndex >= panel.objects.size()) {
        return;
    }

    SceneObjectNode &object = panel.objects[m_activeObjectIndex];
    const QRectF resized = clampRectToBounds(normalizedRect, panel.normalizedRect, 0.04, 0.03, 0.01);
    if (object.normalizedRect == resized) {
        return;
    }

    object.normalizedRect = resized;
    pushUndoSnapshot();
    Q_EMIT documentChanged();
}

void StudioSession::nudgeSelection(const QPointF &delta)
{
    if (activeObject() != nullptr) {
        pushUndoSnapshot();
        moveSelectedObjectBy(delta);
        return;
    }

    if (activeBalloon() != nullptr) {
        pushUndoSnapshot();
        moveSelectedBalloonBy(delta);
    }
}

void StudioSession::moveSelectedBalloonTailTo(const QPointF &normalizedPoint)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }

    PageNode &page = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= page.panels.size()) {
        return;
    }

    PanelNode &panel = page.panels[m_activePanelIndex];
    if (m_activeBalloonIndex < 0 || m_activeBalloonIndex >= panel.balloons.size()) {
        return;
    }

    SpeechBalloonNode &balloon = panel.balloons[m_activeBalloonIndex];
    const qreal tailX = qBound(panel.normalizedRect.left(), normalizedPoint.x(), panel.normalizedRect.right());
    const qreal tailY = qBound(panel.normalizedRect.top(), normalizedPoint.y(), panel.normalizedRect.bottom());
    const QPointF movedTail(tailX, tailY);
    if (balloon.tailAnchor == movedTail) {
        return;
    }

    balloon.tailAnchor = movedTail;
    Q_EMIT documentChanged();
}

void StudioSession::bringSelectedObjectForward()
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }

    PageNode &page = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= page.panels.size()) {
        return;
    }

    PanelNode &panel = page.panels[m_activePanelIndex];
    if (m_activeObjectIndex < 0 || m_activeObjectIndex >= panel.objects.size() - 1) {
        return;
    }

    pushUndoSnapshot();
    const QString sourceName = panel.objects[m_activeObjectIndex].sourceName;
    panel.objects.move(m_activeObjectIndex, m_activeObjectIndex + 1);
    ++m_activeObjectIndex;
    renumberObjects(panel);
    m_document.history.append(QString("Brought %1 forward in %2 on %3").arg(sourceName, panel.label, page.title));
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::sendSelectedObjectBackward()
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }

    PageNode &page = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= page.panels.size()) {
        return;
    }

    PanelNode &panel = page.panels[m_activePanelIndex];
    if (m_activeObjectIndex <= 0 || m_activeObjectIndex >= panel.objects.size()) {
        return;
    }

    pushUndoSnapshot();
    const QString sourceName = panel.objects[m_activeObjectIndex].sourceName;
    panel.objects.move(m_activeObjectIndex, m_activeObjectIndex - 1);
    --m_activeObjectIndex;
    renumberObjects(panel);
    m_document.history.append(QString("Sent %1 backward in %2 on %3").arg(sourceName, panel.label, page.title));
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::moveSelectedObjectBy(const QPointF &delta)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }

    PageNode &page = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= page.panels.size()) {
        return;
    }

    PanelNode &panel = page.panels[m_activePanelIndex];
    if (m_activeObjectIndex < 0 || m_activeObjectIndex >= panel.objects.size()) {
        return;
    }

    SceneObjectNode &object = panel.objects[m_activeObjectIndex];
    QRectF moved = object.normalizedRect.translated(delta);
    const qreal minX = panel.normalizedRect.left() + 0.01;
    const qreal minY = panel.normalizedRect.top() + 0.01;
    const qreal maxX = panel.normalizedRect.right() - object.normalizedRect.width() - 0.01;
    const qreal maxY = panel.normalizedRect.bottom() - object.normalizedRect.height() - 0.01;

    moved.moveLeft(qBound(minX, moved.left(), maxX));
    moved.moveTop(qBound(minY, moved.top(), maxY));

    if (moved == object.normalizedRect) {
        return;
    }

    object.normalizedRect = moved;
    Q_EMIT documentChanged();
}

void StudioSession::moveSelectedBalloonBy(const QPointF &delta)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }

    PageNode &page = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= page.panels.size()) {
        return;
    }

    PanelNode &panel = page.panels[m_activePanelIndex];
    if (m_activeBalloonIndex < 0 || m_activeBalloonIndex >= panel.balloons.size()) {
        return;
    }

    SpeechBalloonNode &balloon = panel.balloons[m_activeBalloonIndex];
    QRectF moved = balloon.normalizedRect.translated(delta);
    const qreal minX = panel.normalizedRect.left() + 0.01;
    const qreal minY = panel.normalizedRect.top() + 0.01;
    const qreal maxX = panel.normalizedRect.right() - balloon.normalizedRect.width() - 0.01;
    const qreal maxY = panel.normalizedRect.bottom() - balloon.normalizedRect.height() - 0.01;

    moved.moveLeft(qBound(minX, moved.left(), maxX));
    moved.moveTop(qBound(minY, moved.top(), maxY));
    const QPointF offset = moved.topLeft() - balloon.normalizedRect.topLeft();

    if (offset.isNull()) {
        return;
    }

    balloon.normalizedRect = moved;
    const QPointF movedTail = balloon.tailAnchor + offset;
    const qreal tailX = qBound(panel.normalizedRect.left(), movedTail.x(), panel.normalizedRect.right());
    const qreal tailY = qBound(panel.normalizedRect.top(), movedTail.y(), panel.normalizedRect.bottom());
    balloon.tailAnchor = QPointF(tailX, tailY);
    Q_EMIT documentChanged();
}

void StudioSession::updateSelectedText(const QString &text)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }

    PageNode &page = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= page.panels.size()) {
        return;
    }

    PanelNode &panel = page.panels[m_activePanelIndex];
    if (m_activeBalloonIndex >= 0 && m_activeBalloonIndex < panel.balloons.size()) {
        SpeechBalloonNode &balloon = panel.balloons[m_activeBalloonIndex];
        if (balloon.text == text) {
            return;
        }

        pushUndoSnapshot();
        balloon.text = text;
        m_document.history.append(QString("Edited %1 on %2").arg(balloon.label, page.title));
        Q_EMIT documentChanged();
        return;
    }

    if (panel.dialogue == text) {
        return;
    }

    pushUndoSnapshot();
    panel.dialogue = text;
    m_document.history.append(QString("Updated dialogue note for %1 on %2").arg(panel.label, page.title));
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
    m_inProgressStroke = StrokeNode{};
    m_inProgressStroke.id = QStringLiteral("stroke-%1")
        .arg(QDateTime::currentMSecsSinceEpoch());
    m_inProgressStroke.tool = tool;
    m_inProgressStroke.color = color;
    m_inProgressStroke.baseWidth = qMax(0.5, baseWidth);
    m_inProgressStroke.pressureCurve = qMax(0.1, qMin(5.0, pressureCurve));
    m_inProgressStroke.layerName = layerName;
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
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        m_inProgressStroke = StrokeNode{};
        return m_inProgressStroke;
    }
    PageNode &page = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= page.panels.size()) {
        m_inProgressStroke = StrokeNode{};
        return m_inProgressStroke;
    }
    PanelNode &panel = page.panels[m_activePanelIndex];

    bool layerExists = false;
    for (const LayerNode &layer : page.layers) {
        if (layer.name == m_inProgressStroke.layerName) {
            layerExists = true;
            break;
        }
    }
    if (!layerExists) {
        page.layers.append({m_inProgressStroke.layerName, true});
    }

    const qreal pad = m_inProgressStroke.baseWidth * 0.01;
    m_inProgressStroke.normalizedRect.adjust(-pad, -pad, pad, pad);
    m_inProgressStroke.normalizedRect = m_inProgressStroke.normalizedRect.intersected(panel.normalizedRect);

    if (m_inProgressStroke.tool == QLatin1String("Eraser") && m_vectorEraseMode) {
        const qreal radius = std::clamp(m_inProgressStroke.baseWidth * 0.0022, 0.006, 0.035);
        QList<StrokeNode> trialPanel = panel.strokes;
        const VectorEraseResult panelRes = VectorEraser::eraseAtIntersection(trialPanel, m_inProgressStroke, radius);
        if (panelRes.modified()) {
            captureUndoPoint();
            PanelNode &detachedPanel = m_document.pages[m_activePageIndex].panels[m_activePanelIndex];
            detachedPanel.strokes = std::move(trialPanel);
            m_document.history.append(QStringLiteral("Vector erase on %1 (removed=%2 trimmed=%3 split=%4)")
                .arg(detachedPanel.label)
                .arg(panelRes.strokesRemoved)
                .arg(panelRes.strokesTrimmed)
                .arg(panelRes.strokesSplit));
        } else {
            QList<StrokeNode> trialLoose = page.looseStrokes;
            const VectorEraseResult looseRes = VectorEraser::eraseAtIntersection(trialLoose, m_inProgressStroke, radius);
            if (looseRes.modified()) {
                captureUndoPoint();
                m_document.pages[m_activePageIndex].looseStrokes = std::move(trialLoose);
                m_document.history.append(QStringLiteral("Vector erase on loose strokes"));
            }
        }
        const StrokeNode committed = m_inProgressStroke;
        m_inProgressStroke = StrokeNode{};
        Q_EMIT documentChanged();
        return committed;
    }

    panel.strokes.append(m_inProgressStroke);
    const StrokeNode committed = m_inProgressStroke;
    m_document.history.append(QString("Drew %1 stroke on %2 with %3 (%4 pts)")
        .arg(m_inProgressStroke.tool, panel.label, m_inProgressStroke.layerName)
        .arg(m_inProgressStroke.points.size()));
    m_inProgressStroke = StrokeNode{};
    Q_EMIT documentChanged();
    return committed;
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

int StudioSession::simplifyStroke(int pageIndex,
                                  int panelIndex,
                                  int strokeIndex,
                                  qreal tolerance)
{
    if (pageIndex < 0 || pageIndex >= m_document.pages.size()) {
        return 0;
    }
    PageNode &page = m_document.pages[pageIndex];
    if (panelIndex < 0 || panelIndex >= page.panels.size()) {
        return 0;
    }
    PanelNode &panel = page.panels[panelIndex];
    if (strokeIndex < 0 || strokeIndex >= panel.strokes.size()) {
        return 0;
    }
    if (tolerance <= 0.0) {
        return 0;
    }
    StrokeNode &stroke = panel.strokes[strokeIndex];
    if (stroke.points.size() < 3) {
        return 0;
    }
    const int originalCount = stroke.points.size();
    stroke = StrokeEngine::simplifyStroke(stroke, tolerance);
    const int newCount = stroke.points.size();
    return originalCount - newCount;
}

int StudioSession::simplifyActivePanelStrokes(qreal tolerance)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return 0;
    }
    PageNode &page = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= page.panels.size()) {
        return 0;
    }
    if (tolerance <= 0.0) {
        return 0;
    }

    /* Two-pass: first walk the strokes to learn whether simplification will
     * actually drop anything, so we can short-circuit before pusing an undo
     * frame. pushUndoSnapshot() unconditionally drops the redo stack, so we
     * want to avoid it on no-op passes. */
    int totalRemoved = 0;
    int affectedStrokes = 0;
    QVector<QPair<int, int>> candidates;
    candidates.reserve(page.panels.size() * 4);
    for (int pi = 0; pi < page.panels.size(); ++pi) {
        const PanelNode &panel = page.panels[pi];
        for (int si = 0; si < panel.strokes.size(); ++si) {
            const StrokeNode &stroke = panel.strokes[si];
            if (stroke.points.size() < 3) continue;
            const QList<StrokePoint> reduced = StrokeEngine::simplify(stroke.points, tolerance);
            const int removed = stroke.points.size() - reduced.size();
            if (removed > 0) {
                totalRemoved += removed;
                ++affectedStrokes;
                candidates.append({pi, si});
            }
        }
    }
    if (totalRemoved == 0) {
        return 0;
    }
    pushUndoSnapshot();
    for (const auto &c : candidates) {
        StrokeNode &stroke = page.panels[c.first].strokes[c.second];
        stroke = StrokeEngine::simplifyStroke(stroke, tolerance);
    }
    m_document.history.append(QString("Simplified %1 stroke(s) on page %2, removed %3 point(s) (tol=%4)")
        .arg(affectedStrokes)
        .arg(m_activePageIndex + 1)
        .arg(totalRemoved)
        .arg(tolerance, 0, 'f', 4));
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
    m_document.toolState.selectionState.normalizedRect = m_document.toolState.selectionState.normalizedRect.united(
        QRectF(normalizedPoint, QSizeF(0, 0)));
}

void StudioSession::endSelection()
{
    if (!m_document.toolState.selectionState.active) {
        return;
    }
    m_document.toolState.selectionState.closed = true;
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
    if (!hasSelection()) {
        return;
    }
    SelectionState &sel = m_document.toolState.selectionState;
    for (QPointF &p : sel.normalizedPath) {
        p += normalizedOffset;
    }
    sel.normalizedRect.translate(normalizedOffset);
    Q_EMIT documentChanged();
}

void StudioSession::deleteSelectedRegion()
{
    if (!hasSelection()) {
        return;
    }
    clearSelection();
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
    if (!color.isValid()) {
        return;
    }
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }
    PageNode &page = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= page.panels.size()) {
        return;
    }
    PanelNode &panel = page.panels[m_activePanelIndex];
    captureUndoPoint();

    StrokeNode fillStroke;
    fillStroke.id = QStringLiteral("fill-%1").arg(QDateTime::currentMSecsSinceEpoch());
    fillStroke.tool = QStringLiteral("Fill");
    fillStroke.color = color;
    fillStroke.baseWidth = 0.0;
    fillStroke.layerName = QStringLiteral("Drawing");
    fillStroke.points = {
        StrokePoint(QPointF(0.0, 0.0), 1.0),
        StrokePoint(QPointF(1.0, 1.0), 1.0)
    };
    fillStroke.normalizedRect = QRectF(0.0, 0.0, 1.0, 1.0);
    panel.strokes.append(fillStroke);
    m_document.history.append(QString("Filled panel %1 with %2").arg(panel.label, color.name()));
    Q_EMIT documentChanged();
}

void StudioSession::fillSelection(const QColor &color)
{
    if (!color.isValid() || !hasSelection()) {
        return;
    }
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }
    PageNode &page = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= page.panels.size()) {
        return;
    }
    PanelNode &panel = page.panels[m_activePanelIndex];
    captureUndoPoint();

    const QRectF pr = panel.normalizedRect;
    const QRectF selRect = m_document.toolState.selectionState.normalizedRect.intersected(pr);
    const qreal pw = std::max(1.0e-4, pr.width());
    const qreal ph = std::max(1.0e-4, pr.height());
    const QRectF localRect(
        (selRect.left() - pr.left()) / pw,
        (selRect.top() - pr.top()) / ph,
        selRect.width() / pw,
        selRect.height() / ph);

    StrokeNode fillStroke;
    fillStroke.id = QStringLiteral("fill-%1").arg(QDateTime::currentMSecsSinceEpoch());
    fillStroke.tool = QStringLiteral("Fill");
    fillStroke.color = color;
    fillStroke.baseWidth = 0.0;
    fillStroke.layerName = QStringLiteral("Drawing");
    fillStroke.points = {
        StrokePoint(localRect.topLeft(), 1.0),
        StrokePoint(localRect.bottomRight(), 1.0)
    };
    fillStroke.normalizedRect = localRect;
    panel.strokes.append(fillStroke);
    m_document.history.append(QString("Filled selection with %1").arg(color.name()));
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
    auto *m = activeSfx();
    if (!m) return false;
    if (!m_sfxLibrary) return false;
    const SfxStyle *s = m_sfxLibrary->byId(id);
    if (!s) return false;
    pushUndoSnapshot();
    m->sfxLibraryId = id;
    m->name = s->name;
    m->source = s->source == SfxStyleSource::User ? "User library" : "Official library";
    m->sfxCustomized = false;
    m->sfxShapeOverride = -1;
    m->sfxScaleOverride = -1.0;
    m->sfxRotationOverride = -360.0;
    Q_EMIT documentChanged();
    return true;
}

void StudioSession::setActiveSfxShape(SfxShape shape)
{
    auto *m = activeSfx();
    if (!m) return;
    pushUndoSnapshot();
    m->sfxShapeOverride = static_cast<int>(shape);
    m->sfxCustomized = true;
    Q_EMIT documentChanged();
}

void StudioSession::setActiveSfxPrimaryColor(const QString &color)
{
    auto *m = activeSfx();
    if (!m) return;
    pushUndoSnapshot();
    m->sfxPrimaryColorOverride = color;
    m->sfxCustomized = true;
    Q_EMIT documentChanged();
}

void StudioSession::setActiveSfxAccentColor(const QString &color)
{
    auto *m = activeSfx();
    if (!m) return;
    pushUndoSnapshot();
    m->sfxAccentColorOverride = color;
    m->sfxCustomized = true;
    Q_EMIT documentChanged();
}

void StudioSession::setActiveSfxScale(qreal scale)
{
    auto *m = activeSfx();
    if (!m) return;
    pushUndoSnapshot();
    m->sfxScaleOverride = scale;
    m->sfxCustomized = true;
    Q_EMIT documentChanged();
}

void StudioSession::setActiveSfxRotation(qreal rotation)
{
    auto *m = activeSfx();
    if (!m) return;
    pushUndoSnapshot();
    m->sfxRotationOverride = rotation;
    m->sfxCustomized = true;
    Q_EMIT documentChanged();
}

void StudioSession::resetActiveSfxOverrides()
{
    auto *m = activeSfx();
    if (!m) return;
    pushUndoSnapshot();
    m->sfxCustomized = false;
    m->sfxShapeOverride = -1;
    m->sfxPrimaryColorOverride.clear();
    m->sfxAccentColorOverride.clear();
    m->sfxScaleOverride = -1.0;
    m->sfxRotationOverride = -360.0;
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
        pushUndoSnapshot();
        m->sfxLibraryId = saved.id;
        m->name = saved.name;
        m->source = "User library";
        m->sfxCustomized = false;
        m->sfxShapeOverride = -1;
        m->sfxPrimaryColorOverride.clear();
        m->sfxAccentColorOverride.clear();
        m->sfxScaleOverride = -1.0;
        m->sfxRotationOverride = -360.0;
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
    const SpeechBalloonNode *balloon = activeBalloon();
    if (!balloon) return false;
    if (!m_textStyleLibrary) return false;
    if (!m_textStyleLibrary->byId(id)) return false;
    const int pageIdx = m_activePageIndex;
    const int panelIdx = m_activePanelIndex;
    const int balloonIdx = m_activeBalloonIndex;
    if (pageIdx < 0 || pageIdx >= m_document.pages.size()) return false;
    PageNode &page = m_document.pages[pageIdx];
    if (panelIdx < 0 || panelIdx >= page.panels.size()) return false;
    PanelNode &panel = page.panels[panelIdx];
    if (balloonIdx < 0 || balloonIdx >= panel.balloons.size()) return false;
    pushUndoSnapshot();
    SpeechBalloonNode &b = panel.balloons[balloonIdx];
    b.textStyleLibraryId = id;
    b.textCustomized = false;
    b.textFontFamilyOverride.clear();
    b.textFontSizeOverride = -1;
    b.textBoldOverride = false;
    b.textBoldOverrideSet = false;
    b.textItalicOverride = false;
    b.textItalicOverrideSet = false;
    b.textColorOverride.clear();
    b.textLetterSpacingOverride = -999.0;
    Q_EMIT documentChanged();
    return true;
}

void StudioSession::resetActiveBalloonTextOverrides()
{
    const SpeechBalloonNode *balloon = activeBalloon();
    if (!balloon) return;
    const int pageIdx = m_activePageIndex;
    const int panelIdx = m_activePanelIndex;
    const int balloonIdx = m_activeBalloonIndex;
    if (pageIdx < 0 || pageIdx >= m_document.pages.size()) return;
    PageNode &page = m_document.pages[pageIdx];
    if (panelIdx < 0 || panelIdx >= page.panels.size()) return;
    PanelNode &panel = page.panels[panelIdx];
    if (balloonIdx < 0 || balloonIdx >= panel.balloons.size()) return;
    pushUndoSnapshot();
    SpeechBalloonNode &b = panel.balloons[balloonIdx];
    b.textCustomized = false;
    b.textFontFamilyOverride.clear();
    b.textFontSizeOverride = -1;
    b.textBoldOverride = false;
    b.textBoldOverrideSet = false;
    b.textItalicOverride = false;
    b.textItalicOverrideSet = false;
    b.textColorOverride.clear();
    b.textLetterSpacingOverride = -999.0;
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonTextFamily(const QString &family)
{
    SpeechBalloonNode *b = const_cast<SpeechBalloonNode *>(activeBalloon());
    if (!b) return;
    pushUndoSnapshot();
    b->textFontFamilyOverride = family;
    b->textCustomized = true;
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonTextSize(int size)
{
    SpeechBalloonNode *b = const_cast<SpeechBalloonNode *>(activeBalloon());
    if (!b) return;
    pushUndoSnapshot();
    b->textFontSizeOverride = size;
    b->textCustomized = true;
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonTextBold(bool bold)
{
    SpeechBalloonNode *b = const_cast<SpeechBalloonNode *>(activeBalloon());
    if (!b) return;
    pushUndoSnapshot();
    b->textBoldOverride = bold;
    b->textBoldOverrideSet = true;
    b->textCustomized = true;
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonTextItalic(bool italic)
{
    SpeechBalloonNode *b = const_cast<SpeechBalloonNode *>(activeBalloon());
    if (!b) return;
    pushUndoSnapshot();
    b->textItalicOverride = italic;
    b->textItalicOverrideSet = true;
    b->textCustomized = true;
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonTextColor(const QString &color)
{
    SpeechBalloonNode *b = const_cast<SpeechBalloonNode *>(activeBalloon());
    if (!b) return;
    pushUndoSnapshot();
    b->textColorOverride = color;
    b->textCustomized = true;
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonTextLetterSpacing(qreal spacing)
{
    SpeechBalloonNode *b = const_cast<SpeechBalloonNode *>(activeBalloon());
    if (!b) return;
    pushUndoSnapshot();
    b->textLetterSpacingOverride = spacing;
    b->textCustomized = true;
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonRubyText(const QString &text)
{
    SpeechBalloonNode *b = const_cast<SpeechBalloonNode *>(activeBalloon());
    if (!b) return;
    pushUndoSnapshot();
    b->rubyText = text;
    b->textCustomized = true;
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonRubyEnabled(bool enabled)
{
    SpeechBalloonNode *b = const_cast<SpeechBalloonNode *>(activeBalloon());
    if (!b) return;
    pushUndoSnapshot();
    b->rubyEnabled = enabled;
    b->textCustomized = true;
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonTextOutline(qreal width, const QString &color)
{
    SpeechBalloonNode *b = const_cast<SpeechBalloonNode *>(activeBalloon());
    if (!b) return;
    pushUndoSnapshot();
    b->textOutlineWidth = qMax(0.0, width);
    b->textOutlineColor = color;
    b->textCustomized = true;
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonAutoFit(bool enabled)
{
    SpeechBalloonNode *b = const_cast<SpeechBalloonNode *>(activeBalloon());
    if (!b) return;
    pushUndoSnapshot();
    b->autoFitText = enabled;
    b->textCustomized = true;
    Q_EMIT documentChanged();
}

void StudioSession::setActiveBalloonVerticalText(bool enabled)
{
    SpeechBalloonNode *b = const_cast<SpeechBalloonNode *>(activeBalloon());
    if (!b) return;
    pushUndoSnapshot();
    b->verticalText = enabled;
    b->textCustomized = true;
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
                pushUndoSnapshot();
                SpeechBalloonNode &b = panel.balloons[balloonIdx];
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
    CharacterCard *c = activeCharacter();
    if (!c) return;
    if (c->name == name) return;
    pushUndoSnapshot();
    c->name = name;
    c->updatedAt = QDateTime::currentDateTime();
    Q_EMIT documentChanged();
}

void StudioSession::setActiveCharacterRole(const QString &role)
{
    CharacterCard *c = activeCharacter();
    if (!c) return;
    if (c->role == role) return;
    pushUndoSnapshot();
    c->role = role;
    c->updatedAt = QDateTime::currentDateTime();
    Q_EMIT documentChanged();
}

void StudioSession::setActiveCharacterConceptText(const QString &text)
{
    CharacterCard *c = activeCharacter();
    if (!c) return;
    if (c->conceptText == text) return;
    pushUndoSnapshot();
    c->conceptText = text;
    c->updatedAt = QDateTime::currentDateTime();
    Q_EMIT documentChanged();
}

void StudioSession::setActiveCharacterStructuredPrompt(const QString &text)
{
    CharacterCard *c = activeCharacter();
    if (!c) return;
    if (c->structuredPromptText == text) return;
    pushUndoSnapshot();
    c->structuredPromptText = text;
    c->updatedAt = QDateTime::currentDateTime();
    Q_EMIT documentChanged();
}

void StudioSession::setActiveCharacterNegativePrompt(const QString &text)
{
    CharacterCard *c = activeCharacter();
    if (!c) return;
    if (c->negativePromptText == text) return;
    pushUndoSnapshot();
    c->negativePromptText = text;
    c->updatedAt = QDateTime::currentDateTime();
    Q_EMIT documentChanged();
}

void StudioSession::setActiveCharacterReferenceImageRefs(const QStringList &refs)
{
    CharacterCard *c = activeCharacter();
    if (!c) return;
    pushUndoSnapshot();
    c->referenceImageRefs = refs;
    c->updatedAt = QDateTime::currentDateTime();
    Q_EMIT documentChanged();
}

void StudioSession::setActiveCharacterStyleAnchors(const QStringList &anchors)
{
    CharacterCard *c = activeCharacter();
    if (!c) return;
    pushUndoSnapshot();
    c->styleAnchors = anchors;
    c->updatedAt = QDateTime::currentDateTime();
    Q_EMIT documentChanged();
}

void StudioSession::addActiveCharacterReferenceImageRef(const QString &ref)
{
    CharacterCard *c = activeCharacter();
    if (!c || ref.isEmpty()) return;
    if (c->referenceImageRefs.contains(ref)) return;
    pushUndoSnapshot();
    c->referenceImageRefs.append(ref);
    c->updatedAt = QDateTime::currentDateTime();
    Q_EMIT documentChanged();
}

void StudioSession::removeActiveCharacterReferenceImageRef(const QString &ref)
{
    CharacterCard *c = activeCharacter();
    if (!c) return;
    if (!c->referenceImageRefs.contains(ref)) return;
    pushUndoSnapshot();
    c->referenceImageRefs.removeAll(ref);
    c->updatedAt = QDateTime::currentDateTime();
    Q_EMIT documentChanged();
}

void StudioSession::addActiveCharacterStyleAnchor(const QString &anchor)
{
    CharacterCard *c = activeCharacter();
    if (!c || anchor.isEmpty()) return;
    if (c->styleAnchors.contains(anchor)) return;
    pushUndoSnapshot();
    c->styleAnchors.append(anchor);
    c->updatedAt = QDateTime::currentDateTime();
    Q_EMIT documentChanged();
}

void StudioSession::removeActiveCharacterStyleAnchor(const QString &anchor)
{
    CharacterCard *c = activeCharacter();
    if (!c) return;
    if (!c->styleAnchors.contains(anchor)) return;
    pushUndoSnapshot();
    c->styleAnchors.removeAll(anchor);
    c->updatedAt = QDateTime::currentDateTime();
    Q_EMIT documentChanged();
}

bool StudioSession::transitionActiveCharacterTo(CharacterApprovalState target, const QString &lockNotes, const QString &approvedBy)
{
    CharacterCard *c = activeCharacter();
    if (!c) {
        Q_EMIT characterApprovalRejected(target, QStringLiteral("No active character."));
        return false;
    }
    const CharacterApprovalState current = c->approvalState;
    if (current == target) return true;

    auto reject = [this, target](const QString &reason) {
        Q_EMIT characterApprovalRejected(target, reason);
        return false;
    };

    if (current == CharacterApprovalState::Concept && target == CharacterApprovalState::Draft) {
        // allowed
    } else if (current == CharacterApprovalState::Draft && target == CharacterApprovalState::Approved) {
        if (c->structuredPromptText.trimmed().isEmpty())
            return reject(QStringLiteral("Approval requires non-empty structured prompt."));
    } else if (current == CharacterApprovalState::Approved && target == CharacterApprovalState::Locked) {
        if (lockNotes.trimmed().isEmpty())
            return reject(QStringLiteral("Lock requires non-empty lock notes."));
    } else if (current == CharacterApprovalState::Approved && target == CharacterApprovalState::Draft) {
        // re-open for edits, allowed
    } else if (current == CharacterApprovalState::Locked && target == CharacterApprovalState::Approved) {
        CharacterVersion snapshot;
        snapshot.id = QString("%1-v%2").arg(c->id).arg(c->currentVersion);
        snapshot.version = c->currentVersion;
        snapshot.conceptText = c->conceptText;
        snapshot.structuredPromptText = c->structuredPromptText;
        snapshot.negativePromptText = c->negativePromptText;
        snapshot.approvalState = c->approvalState;
        snapshot.providerArtifactId = c->history.isEmpty()
            ? QString()
            : c->history.last().providerArtifactId;
        snapshot.createdAt = c->updatedAt.isValid() ? c->updatedAt : QDateTime::currentDateTime();
        snapshot.notes = QStringLiteral("Auto-snapshot before re-approval");
        pushUndoSnapshot();
        c->history.append(snapshot);
        c->currentVersion += 1;
        c->lockRecord = CharacterLockRecord{};
    } else {
        return reject(QStringLiteral("Invalid transition: %1 -> %2")
            .arg(characterApprovalStateName(current))
            .arg(characterApprovalStateName(target)));
    }

    pushUndoSnapshot();
    c->approvalState = target;
    if (target == CharacterApprovalState::Approved) {
        c->lockRecord.approvedBy = approvedBy.isEmpty() ? QStringLiteral("user") : approvedBy;
        c->lockRecord.approvedAt = QDateTime::currentDateTime();
    }
    if (target == CharacterApprovalState::Locked) {
        c->lockRecord.lockNotes = lockNotes;
        c->lockRecord.version = c->currentVersion;
        c->lockRecord.approvedAt = QDateTime::currentDateTime();
    }
    c->updatedAt = QDateTime::currentDateTime();
    Q_EMIT documentChanged();
    return true;
}

bool StudioSession::generatePoseBank()
{
    CharacterCard *c = activeCharacter();
    if (!c) {
        Q_EMIT characterApprovalRejected(CharacterApprovalState::Concept,
            QStringLiteral("No active character."));
        return false;
    }
    if (c->approvalState != CharacterApprovalState::Approved && c->approvalState != CharacterApprovalState::Locked) {
        Q_EMIT characterApprovalRejected(c->approvalState,
            QStringLiteral("Pose bank generation requires Approved or Locked state."));
        return false;
    }
    pushUndoSnapshot();
    provider::ProviderArtifactRef ref;
    ref.id = QString("pose-bank-%1-%2").arg(c->id).arg(QDateTime::currentMSecsSinceEpoch());
    ref.providerFamily = QStringLiteral("stub-local-mock");
    ref.artifactKind = QStringLiteral("pose-bank");
    ref.schemaId = QStringLiteral("pose-bank-v1");
    ref.blobId = QString("blob-%1").arg(ref.id);
    ref.providerVersion = QStringLiteral("local-1");
    ref.createdAt = QDateTime::currentDateTime();
    CharacterVersion version;
    version.id = QString("%1-pose-%2").arg(c->id).arg(c->currentVersion);
    version.version = c->currentVersion;
    version.conceptText = c->conceptText;
    version.structuredPromptText = c->structuredPromptText;
    version.negativePromptText = c->negativePromptText;
    version.approvalState = c->approvalState;
    /* Document model stores only the opaque id; the full provider artifact
     * (providerFamily, artifactKind, schemaId, blobId, providerVersion)
     * lives in the provider adapter's artifact index, not in the document
     * model. See provider/ProviderTypes.h and MASTER_PLAN.md. */
    version.providerArtifactId = ref.id;
    version.createdAt = QDateTime::currentDateTime();
    version.notes = QStringLiteral("Stub pose bank (no cloud call)");
    c->history.append(version);
    if (!c->lockRecord.linkedProviderArtifactIds.contains(ref.id))
        c->lockRecord.linkedProviderArtifactIds.append(ref.id);
    c->updatedAt = QDateTime::currentDateTime();
    Q_EMIT documentChanged();
    return true;
}

bool StudioSession::naturalizePoseForActive()
{
    /*
     * Local naturalization pass: mutates the strokes of the active panel based
     * on the active character's pose bank. Requires the character to be in
     * Approved or Locked state (a real pose bank cannot be derived from a
     * Concept/Draft character). This is the synchronous, on-document half of
     * pose naturalization; the real AI assist path lives in the assist platform.
     */
    CharacterCard *c = activeCharacter();
    if (!c) {
        return false;
    }
    if (c->approvalState != CharacterApprovalState::Approved
        && c->approvalState != CharacterApprovalState::Locked) {
        return false;
    }
    PanelNode *panel = mutableActivePanel();
    if (!panel) {
        return false;
    }
    if (panel->strokes.isEmpty()) {
        return false;
    }

    pushUndoSnapshot();

    /* Per-character deterministic style factor in [0.85, 1.15] */
    const size_t charHash = static_cast<size_t>(qHash(c->id));
    /* Per-character deterministic style factor in [0.87, 1.16]. Guard against
     * hash % 30 == 13 yielding 0.86 + 0.14 == 1.00 exactly under Qt salted qHash. */
    qreal styleFactor = 0.86 + (charHash % 30 + 1) / 100.0;
    if (qFuzzyCompare(styleFactor, 1.0)) {
        styleFactor = 1.03;
    }

    int pressureSpikesClamped = 0;
    for (StrokeNode &stroke : panel->strokes) {
        if (stroke.points.size() < 3) {
            /* Single-segment strokes still get the style tweak on base width */
            stroke.baseWidth *= styleFactor;
            continue;
        }
        /* Local-median pressure spike clamp: a point that diverges > 0.4 from
         * the median of its neighbors is treated as a stylus spike and pulled
         * toward the median. */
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

    /* Append a CharacterVersion entry so the naturalization is auditable per
     * character, even though it is a local pass. The version captures the
     * panel index and the spike-count summary so the user can see what
     * changed without comparing stroke buffers. */
    CharacterVersion version;
    version.id = QString("%1-nat-%2").arg(c->id).arg(QDateTime::currentMSecsSinceEpoch());
    version.version = c->currentVersion;
    version.conceptText = c->conceptText;
    version.structuredPromptText = c->structuredPromptText;
    version.negativePromptText = c->negativePromptText;
    version.approvalState = c->approvalState;
    version.createdAt = QDateTime::currentDateTime();
    version.notes = QStringLiteral("Local naturalization pass on active panel "
                                   "(style factor %1, %2 pressure spike(s) clamped)")
                       .arg(styleFactor, 0, 'f', 3)
                       .arg(pressureSpikesClamped);
    c->history.append(version);
    c->updatedAt = QDateTime::currentDateTime();

    Q_EMIT documentChanged();
    return true;
}

bool StudioSession::revertActiveCharacterToVersion(int version)
{
    CharacterCard *c = activeCharacter();
    if (!c) return false;
    CharacterVersion found;
    bool ok = false;
    for (const CharacterVersion &v : c->history) {
        if (v.version == version) { found = v; ok = true; break; }
    }
    if (!ok) return false;
    pushUndoSnapshot();
    c->conceptText = found.conceptText;
    c->structuredPromptText = found.structuredPromptText;
    c->negativePromptText = found.negativePromptText;
    c->approvalState = found.approvalState;
    c->currentVersion = found.version;
    c->updatedAt = QDateTime::currentDateTime();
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

void StudioSession::transitionAssistJobTo(const QString &jobId, AssistJobState newState)
{
    AssistJob *job = assistJobById(jobId);
    if (!job) return;

    const AssistJobState oldState = job->state;

    static const QHash<QPair<int, int>, bool> validTransitions = {
        {qMakePair(0, 1), true},   // Draft -> CreditReservePending
        {qMakePair(1, 2), true},   // CreditReservePending -> CreditReserved
        {qMakePair(2, 3), true},   // CreditReserved -> DispatchPending
        {qMakePair(3, 4), true},   // DispatchPending -> Dispatched
        {qMakePair(4, 5), true},   // Dispatched -> Running
        {qMakePair(5, 6), true},   // Running -> ReconcilePending
        {qMakePair(5, 7), true},   // Running -> Succeeded
        {qMakePair(5, 14), true},  // Running -> FailedRetryable
        {qMakePair(6, 7), true},   // ReconcilePending -> Succeeded
        {qMakePair(6, 14), true},  // ReconcilePending -> FailedRetryable
        {qMakePair(6, 16), true},  // ReconcilePending -> RefundPending
        {qMakePair(7, 8), true},   // Succeeded -> Offered
        {qMakePair(8, 9), true},   // Offered -> Accepted
        {qMakePair(8, 10), true},  // Offered -> Rejected
        {qMakePair(9, 11), true},  // Accepted -> Reverted
        {qMakePair(2, 13), true},  // CreditReserved -> Cancelled
        {qMakePair(5, 12), true},  // Running -> CancelRequested
        {qMakePair(12, 13), true}, // CancelRequested -> Cancelled
        {qMakePair(12, 8), true},  // CancelRequested -> Offered
        {qMakePair(13, 16), true}, // Cancelled -> RefundPending
        {qMakePair(16, 17), true}, // RefundPending -> Refunded
        {qMakePair(17, 14), true}, // Refunded -> FailedRetryable
    };

    const int from = static_cast<int>(oldState);
    const int to = static_cast<int>(newState);

    if (!validTransitions.value(qMakePair(from, to), false)) {
        Q_EMIT assistJobTransitionRejected(jobId,
            QStringLiteral("Invalid assist state transition from %1 to %2")
                .arg(assistJobStateName(oldState), assistJobStateName(newState)));
        return;
    }

    job->state = newState;
    job->updatedAt = QDateTime::currentDateTime();
    Q_EMIT assistJobStateChanged(jobId, oldState, newState);
    Q_EMIT documentChanged();
}

void StudioSession::requestCreditsForJob(const QString &jobId)
{
    AssistJob *job = assistJobById(jobId);
    if (!job || job->state != AssistJobState::Draft) return;

    transitionAssistJobTo(jobId, AssistJobState::CreditReservePending);

    CreditReservation res;
    res.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    res.jobId = jobId;
    res.amountCents = job->creditCostCents;
    res.currency = job->currency;
    res.reservedAt = QDateTime::currentDateTime();
    job->reservation = res;

    if (m_gatewayClient) {
        connect(m_gatewayClient, &AssistGatewayClient::creditsReserved, this,
            [this](const QString &jid, bool success, const QString &error) {
                AssistJob *j = assistJobById(jid);
                if (!j) return;
                if (j->state == AssistJobState::CreditReservePending) {
                    if (success) {
                        transitionAssistJobTo(jid, AssistJobState::CreditReserved);
                        j->reservation.confirmed = true;
                    } else {
                        transitionAssistJobTo(jid, AssistJobState::FailedTerminal);
                        j->lastError = error;
                    }
                    Q_EMIT assistJobCreditsReserved(jid, success, error);
                }
            }, Qt::UniqueConnection);
        m_gatewayClient->reserveCredits(jobId, job->creditCostCents, job->currency);
    } else {
        transitionAssistJobTo(jobId, AssistJobState::CreditReserved);
        job->reservation.confirmed = true;
        Q_EMIT assistJobCreditsReserved(jobId, true);
    }
}

void StudioSession::dispatchAssistJob(const QString &jobId)
{
    AssistJob *job = assistJobById(jobId);
    if (!job || job->state != AssistJobState::CreditReserved) return;

    transitionAssistJobTo(jobId, AssistJobState::DispatchPending);

    if (m_gatewayClient) {
        connect(m_gatewayClient, &AssistGatewayClient::jobDispatched, this,
            [this](const QString &jid, bool success, const QString &error) {
                AssistJob *j = assistJobById(jid);
                if (!j) return;
                if (j->state == AssistJobState::DispatchPending) {
                    if (success) {
                        transitionAssistJobTo(jid, AssistJobState::Dispatched);
                        transitionAssistJobTo(jid, AssistJobState::Running);
                    } else {
                        transitionAssistJobTo(jid, AssistJobState::FailedTerminal);
                        j->lastError = error;
                    }
                    Q_EMIT assistJobDispatched(jid, success, error);
                }
            }, Qt::UniqueConnection);
        m_gatewayClient->dispatchJob(jobId, job->taskType, job->summary);
    } else {
        transitionAssistJobTo(jobId, AssistJobState::Dispatched);
        transitionAssistJobTo(jobId, AssistJobState::Running);
        Q_EMIT assistJobDispatched(jobId, true);
    }
}

void StudioSession::reconcileAssistJob(const QString &jobId)
{
    AssistJob *job = assistJobById(jobId);
    if (!job || job->state != AssistJobState::Running && job->state != AssistJobState::ReconcilePending) return;

    if (job->state == AssistJobState::Running) {
        transitionAssistJobTo(jobId, AssistJobState::ReconcilePending);
    }

    if (m_gatewayClient) {
        connect(m_gatewayClient, &AssistGatewayClient::jobReconciled, this,
            [this](const QString &jid, const QString &state, const QString &error) {
                AssistJob *j = assistJobById(jid);
                if (!j || j->state != AssistJobState::ReconcilePending) return;
                if (state == "Succeeded") {
                    transitionAssistJobTo(jid, AssistJobState::Succeeded);
                    transitionAssistJobTo(jid, AssistJobState::Offered);
                } else if (state == "Failed") {
                    transitionAssistJobTo(jid, AssistJobState::RefundPending);
                } else {
                    j->lastError = error;
                }
                Q_EMIT assistJobReconciled(jid, state);
            }, Qt::UniqueConnection);
        m_gatewayClient->reconcileJob(jobId);
    } else {
        transitionAssistJobTo(jobId, AssistJobState::Succeeded);
        transitionAssistJobTo(jobId, AssistJobState::Offered);
        Q_EMIT assistJobReconciled(jobId, QStringLiteral("Succeeded"));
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
        }
    } else if (job->state == AssistJobState::DispatchPending || job->state == AssistJobState::CreditReservePending) {
        transitionAssistJobTo(jobId, AssistJobState::Cancelled);
    }
}

void StudioSession::refundAssistJob(const QString &jobId)
{
    AssistJob *job = assistJobById(jobId);
    if (!job) return;

    if (job->state == AssistJobState::Cancelled || job->state == AssistJobState::FailedTerminal) {
        transitionAssistJobTo(jobId, AssistJobState::RefundPending);
    }

    if (m_gatewayClient) {
        connect(m_gatewayClient, &AssistGatewayClient::creditsRefunded, this,
            [this](const QString &jid, bool success, const QString &error) {
                AssistJob *j = assistJobById(jid);
                if (!j || j->state != AssistJobState::RefundPending) return;
                if (success) {
                    transitionAssistJobTo(jid, AssistJobState::Refunded);
                    j->reservation.refunded = true;
                } else {
                    j->lastError = error;
                }
                Q_EMIT assistJobRefunded(jid, success);
            }, Qt::UniqueConnection);
        m_gatewayClient->refundCredits(jobId);
    } else {
        transitionAssistJobTo(jobId, AssistJobState::Refunded);
        job->reservation.refunded = true;
        Q_EMIT assistJobRefunded(jobId, true);
    }
}

void StudioSession::acceptAssistRevision(const QString &jobId)
{
    AssistJob *job = assistJobById(jobId);
    if (!job || job->state != AssistJobState::Offered) return;

    transitionAssistJobTo(jobId, AssistJobState::Accepted);
    job->offeredRevision.accepted = true;
    job->revisionHistory.append(job->offeredRevision);
}

void StudioSession::rejectAssistRevision(const QString &jobId)
{
    AssistJob *job = assistJobById(jobId);
    if (!job || job->state != AssistJobState::Offered) return;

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
    job->state = AssistJobState::Draft;
    job->updatedAt = QDateTime::currentDateTime();
    Q_EMIT assistJobStateChanged(jobId, AssistJobState::FailedRetryable, AssistJobState::Draft);
    Q_EMIT documentChanged();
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

void StudioSession::setGatewayClient(AssistGatewayClient *client)
{
    m_gatewayClient = client;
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
    PanelNode *panel = mutableActivePanel();
    if (!panel) {
        return;
    }
    pushUndoSnapshot();
    panel->scene3d.enabled = true;
    panel->scene3d.renderState = PanelRenderState::Live;
    if (m_document.styleFormPack.locked) {
        const StyleFormPack &sp = m_document.styleFormPack;
        panel->scene3d.lt.styleMode = sp.ltStyleMode;
        panel->scene3d.lt.lineThickness = sp.lineThickness;
        panel->scene3d.lt.screentoneDensity = sp.screentoneDensity;
        panel->scene3d.lt.screentonePitchPx = sp.screentonePitchPx;
        panel->scene3d.lt.screentoneAngleDeg = sp.screentoneAngleDeg;
        panel->scene3d.lt.toneBands = sp.toneBands;
        panel->scene3d.lt.enableFaceSdf = sp.enableFaceSdf;
        panel->scene3d.lt.enableHairAngelRing = sp.enableHairAngelRing;
        panel->scene3d.lt.crosshatchStrength = sp.crosshatchStrength;
    }
    if (panel->scene3d.characters.isEmpty()) {
        Panel3DCharacter ch;
        ch.id = QStringLiteral("char_primary");
        ch.displayName = QStringLiteral("Lead Character");
        ch.vrmFilePath = vrmFilePath.trimmed().isEmpty() ? QStringLiteral("builtin://mannequin") : vrmFilePath;
        ch.posePreset = QStringLiteral("Hero Confident");
        panel->scene3d.characters.append(ch);
    } else if (!vrmFilePath.trimmed().isEmpty()) {
        panel->scene3d.characters[0].vrmFilePath = vrmFilePath;
    }
    m_document.history.prepend(QStringLiteral("Enabled 3D Stage on %1").arg(panel->label));
    Q_EMIT documentChanged();
}

void StudioSession::updateActivePanel3DScene(const PanelScene3D &scene, bool pushUndo)
{
    PanelNode *panel = mutableActivePanel();
    if (!panel) {
        return;
    }
    if (pushUndo) {
        pushUndoSnapshot();
    }
    panel->scene3d = scene;
    Q_EMIT documentChanged();
}

bool StudioSession::bakeActivePanel3D(Panel3DManager *manager, QString *errorOut)
{
    PanelNode *panel = mutableActivePanel();
    if (!panel || !panel->scene3d.enabled || !manager) {
        if (errorOut) {
            *errorOut = QStringLiteral("Active panel has no 3D stage enabled.");
        }
        return false;
    }
    pushUndoSnapshot();
    const double ar = (panel->normalizedRect.height() > 0.01)
        ? (panel->normalizedRect.width() / panel->normalizedRect.height())
        : 1.0;
    const int longEdge = 1200;
    const int bw = (ar >= 1.0) ? longEdge : qBound(512, qRound(longEdge * ar), 1800);
    const int bh = (ar >= 1.0) ? qBound(512, qRound(longEdge / ar), 1800) : longEdge;
    if (!manager->bakePanelToBlobs(panel->scene3d, bw, bh, errorOut)) {
        return false;
    }
    m_document.history.prepend(QStringLiteral("Froze 3D LT Stage to Raster on %1").arg(panel->label));
    Q_EMIT documentChanged();
    return true;
}

void StudioSession::returnActivePanel3DToLive(Panel3DManager *manager)
{
    PanelNode *panel = mutableActivePanel();
    if (!panel || !panel->scene3d.enabled) {
        return;
    }
    pushUndoSnapshot();
    if (manager) {
        manager->returnPanelToLive(panel->scene3d);
    } else {
        panel->scene3d.renderState = PanelRenderState::Live;
    }
    m_document.history.prepend(QStringLiteral("Returned %1 3D Stage to Live").arg(panel->label));
    Q_EMIT documentChanged();
}

void StudioSession::clearActivePanel3D()
{
    PanelNode *panel = mutableActivePanel();
    if (!panel || !panel->scene3d.enabled) {
        return;
    }
    pushUndoSnapshot();
    panel->scene3d = PanelScene3D();
    m_document.history.prepend(QStringLiteral("Cleared 3D Stage from %1").arg(panel->label));
    Q_EMIT documentChanged();
}

void StudioSession::applyTwoCharStagingToActivePanel(const QString &primaryVrmPath, const QString &secondaryVrmPath)
{
    PanelNode *panel = mutableActivePanel();
    if (!panel) {
        return;
    }
    pushUndoSnapshot();
    panel->scene3d.enabled = true;
    panel->scene3d.renderState = PanelRenderState::Live;
    if (m_document.styleFormPack.locked) {
        const StyleFormPack &sp = m_document.styleFormPack;
        panel->scene3d.lt.styleMode = sp.ltStyleMode;
        panel->scene3d.lt.lineThickness = sp.lineThickness;
        panel->scene3d.lt.screentoneDensity = sp.screentoneDensity;
        panel->scene3d.lt.screentonePitchPx = sp.screentonePitchPx;
        panel->scene3d.lt.screentoneAngleDeg = sp.screentoneAngleDeg;
        panel->scene3d.lt.toneBands = sp.toneBands;
        panel->scene3d.lt.enableFaceSdf = sp.enableFaceSdf;
        panel->scene3d.lt.enableHairAngelRing = sp.enableHairAngelRing;
        panel->scene3d.lt.crosshatchStrength = sp.crosshatchStrength;
    }
    panel->scene3d.characters.clear();

    Panel3DCharacter c1;
    c1.id = QStringLiteral("char_a");
    c1.displayName = QStringLiteral("Character A");
    c1.vrmFilePath = primaryVrmPath.trimmed().isEmpty() ? QStringLiteral("builtin://mannequin") : primaryVrmPath;
    c1.posX = -0.42;
    c1.posZ = 0.08;
    c1.yawDeg = 32.0;
    c1.posePreset = QStringLiteral("Hero Confident");

    Panel3DCharacter c2;
    c2.id = QStringLiteral("char_b");
    c2.displayName = QStringLiteral("Character B");
    c2.vrmFilePath = secondaryVrmPath.trimmed().isEmpty() ? c1.vrmFilePath : secondaryVrmPath;
    c2.posX = 0.42;
    c2.posZ = -0.10;
    c2.yawDeg = -36.0;
    c2.posePreset = QStringLiteral("Over Shoulder");

    panel->scene3d.characters.append(c1);
    panel->scene3d.characters.append(c2);
    panel->scene3d.camera.preset = QStringLiteral("Three-Quarter");
    panel->scene3d.camera.distance = 2.10;
    panel->scene3d.camera.yawDeg = 14.0;
    m_document.history.prepend(QStringLiteral("Applied 2-Character Staging to %1").arg(panel->label));
    Q_EMIT documentChanged();
}

void StudioSession::flipActivePanelShotReverseShot()
{
    PanelNode *panel = mutableActivePanel();
    if (!panel || !panel->scene3d.enabled) {
        return;
    }
    pushUndoSnapshot();
    if (panel->scene3d.characters.size() >= 2) {
        Panel3DCharacter &c1 = panel->scene3d.characters[0];
        Panel3DCharacter &c2 = panel->scene3d.characters[1];
        std::swap(c1.posX, c2.posX);
        std::swap(c1.posZ, c2.posZ);
        std::swap(c1.yawDeg, c2.yawDeg);
        c1.yawDeg = -c1.yawDeg;
        c2.yawDeg = -c2.yawDeg;
    } else if (panel->scene3d.characters.size() == 1) {
        panel->scene3d.characters[0].yawDeg = -panel->scene3d.characters[0].yawDeg;
    }
    panel->scene3d.camera.yawDeg = -panel->scene3d.camera.yawDeg;
    panel->scene3d.camera.targetOffsetX = -panel->scene3d.camera.targetOffsetX;
    m_document.history.prepend(QStringLiteral("Flipped Shot-Reverse-Shot on %1").arg(panel->label));
    Q_EMIT documentChanged();
}

bool StudioSession::applyActivePanelBoneRotations(const QList<Panel3DBoneRotation> &rotations, const QString &historyNote)
{
    PanelNode *panel = mutableActivePanel();
    if (!panel || !panel->scene3d.enabled || panel->scene3d.characters.isEmpty()) {
        return false;
    }
    pushUndoSnapshot();
    PanelNode *cur = mutableActivePanel();
    cur->scene3d.renderState = PanelRenderState::Live;
    cur->scene3d.characters[0].posePreset = QStringLiteral("T-Pose");
    cur->scene3d.characters[0].vrmaFilePath.clear();
    cur->scene3d.characters[0].boneRotations = rotations;
    m_document.history.prepend(QStringLiteral("%1 on %2").arg(historyNote, cur->label));
    Q_EMIT documentChanged();
    return true;
}

bool StudioSession::applyActivePanelAiFinish(
    Panel3DManager *manager,
    const QImage &aiImage,
    const QString &aiTag,
    QString *errorOut)
{
    PanelNode *panel = mutableActivePanel();
    if (!panel || !panel->scene3d.enabled || manager == nullptr) {
        if (errorOut) *errorOut = QStringLiteral("No active 3D panel or manager available.");
        return false;
    }
    pushUndoSnapshot();
    PanelNode *cur = mutableActivePanel();
    if (!manager->bakeCustomCompositeToBlobs(cur->scene3d, aiImage, aiTag, errorOut)) {
        return false;
    }
    m_document.history.prepend(QStringLiteral("Accepted Local AI Finish (%1) on %2").arg(aiTag, cur->label));
    Q_EMIT documentChanged();
    return true;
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
        pushUndoSnapshot();
    }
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
    pushUndoSnapshot();
    m_document.styleFormPack = pack;
    if (applyToAllExistingPanels) {
        for (PageNode &pg : m_document.pages) {
            for (PanelNode &pn : pg.panels) {
                if (pn.scene3d.enabled) {
                    pn.scene3d.lt.styleMode = pack.ltStyleMode;
                    pn.scene3d.lt.lineThickness = pack.lineThickness;
                    pn.scene3d.lt.screentoneDensity = pack.screentoneDensity;
                    pn.scene3d.lt.screentonePitchPx = pack.screentonePitchPx;
                    pn.scene3d.lt.screentoneAngleDeg = pack.screentoneAngleDeg;
                    pn.scene3d.lt.toneBands = pack.toneBands;
                    pn.scene3d.lt.enableFaceSdf = pack.enableFaceSdf;
                    pn.scene3d.lt.enableHairAngelRing = pack.enableHairAngelRing;
                    pn.scene3d.lt.crosshatchStrength = pack.crosshatchStrength;
                    pn.scene3d.renderState = PanelRenderState::Live;
                }
            }
        }
    }
    m_document.history.prepend(QStringLiteral("%1 StyleFormPack '%2'")
        .arg(pack.locked ? QStringLiteral("Locked") : QStringLiteral("Applied"), pack.name));
    Q_EMIT documentChanged();
}
