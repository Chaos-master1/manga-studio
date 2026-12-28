#include "MainWindow.h"
#include "LocalAiDock.h"
#include "NavigatorDock.h"
#include "ReferenceWindow.h"

#include "ExportPipeline.h"
#include "PsdExporter.h"
#include "io/BookPublisher.h"
#include "io/CrowPackManager.h"
#include "AnimaticDialog.h"
#include "CharacterForgeDialog.h"
#include "CommandPaletteDialog.h"
#include "ModelManagerDialog.h"
#include "ShortcutEditorDialog.h"
#include "../ai/AssistGateways.h"
#include "../ai/MangaWorldEngine.h"
#include "../ai/OnnxAiEngine.h"
#include "../render3d/AnimeCharacterBuilder.h"
#include "core/threading/ExportWorker.h"
#include <QProgressBar>
#include "CompliancePreflight.h"
#include "PageCanvas.h"
#include "PageRenderer.h"
#include "Panel3DManager.h"
#include "Stage3DDock.h"
#include "StoryboardWallWidget.h"
#include "StudioIcons.h"
#include "StudioTheme.h"
#include "WebtoonExporter.h"
#include "WebtoonPreviewDialog.h"
#include "ReaderPreviewDialog.h"
#include "Theme.h"
#include "ProjectStore.h"
#include "CrowProjectDb.h"
#include "../render3d/GlbVrmLoader.h"
#include "../render3d/WicImageCodec.h"

#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QGroupBox>
#include <QGuiApplication>
#include <QIcon>
#include <QLineEdit>
#include <QPainter>
#include <QPixmap>
#include <QStackedWidget>
#include <QtMath>
#include <cmath>
#include "StudioSession.h"
#include "core/crash/StudioCrashHandler.h"
#include "core/log/StudioLog.h"
#include "core/profiling/StudioProfiler.h"
#include "library/BalloonStyleDialog.h"
#include "library/SfxDialog.h"
#include "library/TextStyleDialog.h"
#include "library/BalloonStyleLibrary.h"
#include "library/PanelTemplateDialog.h"
#include "library/PanelTemplateLibrary.h"
#include "library/ScreentoneDialog.h"
#include "library/ScreentoneLibrary.h"
#include "library/CastLibrary.h"
#include "library/CastDialog.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QSettings>
#include <QFileInfo>
#include <QFontComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHash>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeySequence>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSlider>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
#include <QTabBar>
#include <QTabWidget>
#include <QTextEdit>
#include <QTimer>
#include <QToolBar>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>

void MainWindow::showPanelTemplateDialog()
{
    if (m_panelTemplateLibrary == nullptr) {
        return;
    }
    PanelTemplateDialog dialog(m_panelTemplateLibrary, this);
    if (dialog.exec() == QDialog::Accepted) {
        const PanelTemplate selected = dialog.selectedTemplate();
        if (selected.id.isEmpty()) {
            return;
        }
        if (dialog.wantsCustomize()) {
            handleTemplateCustomize(selected.id);
        } else {
            handleTemplateApply(selected.id);
        }
    }
}

void MainWindow::customizeCurrentLayout()
{
    if (m_session == nullptr) {
        return;
    }
    if (const PageNode *page = m_session->activePage(); page == nullptr || page->templateLibraryId.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("Apply a template first before customizing."), 5000);
        return;
    }
    enterTemplateEditMode();
}

void MainWindow::enterTemplateEditMode()
{
    if (m_session == nullptr) {
        return;
    }
    m_session->enterTemplateEditMode();
    statusBar()->showMessage(QStringLiteral("Template edit mode - drag to add panel, Delete to remove, Ctrl+S to save, Esc to exit."), 5000);
    refreshUi();
}

void MainWindow::exitTemplateEditMode()
{
    if (m_session == nullptr) {
        return;
    }
    m_session->exitTemplateEditMode();
    statusBar()->showMessage(QStringLiteral("Template edit mode exited."), 3000);
    refreshUi();
}

void MainWindow::promptSaveAsCustom()
{
    if (m_session == nullptr || m_panelTemplateLibrary == nullptr) {
        return;
    }
    const PageNode *page = m_session->activePage();
    if (page == nullptr) {
        return;
    }
    bool accepted = false;
    const QString rawName = QInputDialog::getText(this,
        QStringLiteral("Save as custom panel template"),
        QStringLiteral("Name for your custom panel template:"),
        QLineEdit::Normal,
        QStringLiteral("My custom layout"),
        &accepted);
    if (!accepted) {
        return;
    }
    const QString name = rawName.trimmed();
    if (name.isEmpty()) {
        return;
    }
    const QString rawTags = QInputDialog::getText(this,
        QStringLiteral("Tags"),
        QStringLiteral("Tags (comma-separated, optional):"),
        QLineEdit::Normal,
        QString(),
        &accepted);
    QStringList tags;
    if (accepted && !rawTags.trimmed().isEmpty()) {
        for (const QString &tag : rawTags.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            const QString cleaned = tag.trimmed();
            if (!cleaned.isEmpty()) {
                tags.append(cleaned);
            }
        }
    }
    PanelTemplate saved = m_session->saveCurrentAsCustom(name, tags);
    if (saved.id.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Save as custom failed"),
            QStringLiteral("Could not save the current layout as a custom template."));
        return;
    }
    statusBar()->showMessage(QString("Saved custom template: %1").arg(saved.name), 5000);
    refreshUi();
}

void MainWindow::handleGutterChanged(qreal gutter)
{
    if (m_session == nullptr) {
        return;
    }
    m_session->setTemplateGutter(gutter);
}

void MainWindow::handleTemplateApply(const QString &templateId)
{
    if (m_session == nullptr || templateId.isEmpty()) {
        return;
    }
    m_session->applyPanelTemplateFromLibrary(templateId);
    statusBar()->showMessage(QString("Applied panel template: %1").arg(templateId), 3000);
    refreshUi();
}

void MainWindow::handleTemplateCustomize(const QString &templateId)
{
    if (m_session == nullptr || templateId.isEmpty()) {
        return;
    }
    m_session->applyPanelTemplateFromLibrary(templateId);
    m_session->enterTemplateEditMode();
    statusBar()->showMessage(QStringLiteral("Customizing template - drag to add panel, Delete to remove, Ctrl+S to save, Esc to exit."), 5000);
    refreshUi();
}

void MainWindow::refreshTemplateEditorControls()
{
    if (m_templateEditorWidget == nullptr) {
        return;
    }
    const bool editing = m_session != nullptr && m_session->isTemplateEditMode();
    m_templateEditorWidget->setVisible(editing);
    m_enterTemplateEditAction->setEnabled(!editing);
    m_exitTemplateEditAction->setEnabled(editing);
    m_saveAsCustomAction->setEnabled(m_session != nullptr && m_session->activePage() != nullptr);
}

void MainWindow::refreshBalloonEditorControls()
{
    if (m_balloonEditorWidget == nullptr) {
        return;
    }
    const SpeechBalloonNode *balloon = (m_session != nullptr) ? m_session->activeBalloon() : nullptr;
    const bool showEditor = balloon != nullptr
        && m_session != nullptr
        && m_session->activeTool() == StudioTool::Balloon;
    m_balloonEditorWidget->setVisible(showEditor);

    if (m_applyBalloonStyleAction) m_applyBalloonStyleAction->setEnabled(balloon != nullptr);
    if (m_applyBalloonStyleToAllAction) m_applyBalloonStyleToAllAction->setEnabled(m_session != nullptr && m_session->activePage() != nullptr);
    if (m_resetBalloonStyleAction) m_resetBalloonStyleAction->setEnabled(balloon != nullptr);
    if (m_saveBalloonAsCustomAction) m_saveBalloonAsCustomAction->setEnabled(balloon != nullptr);

    if (balloon == nullptr) {
        if (m_balloonStyleHeaderLabel) m_balloonStyleHeaderLabel->setText(QStringLiteral("(no active balloon)"));
        return;
    }

    QString header = balloon->styleName.isEmpty()
        ? QStringLiteral("Custom (no library link)")
        : QStringLiteral("Style: %1 [%2]%3")
              .arg(balloon->styleName, balloon->styleLibraryId,
                   balloon->styleCustomized ? QStringLiteral(" • customized") : QString());
    if (m_balloonStyleHeaderLabel) m_balloonStyleHeaderLabel->setText(header);

    auto block = [](QObject *w) { w->blockSignals(true); };
    auto unblock = [](QObject *w) { w->blockSignals(false); };
    if (m_balloonShapeCombo) {
        block(m_balloonShapeCombo);
        const int shapeIdx = balloon->shapeOverride >= 0 ? balloon->shapeOverride : static_cast<int>(BalloonShape::Rounded);
        int target = m_balloonShapeCombo->findData(shapeIdx);
        if (target < 0) target = 1;
        m_balloonShapeCombo->setCurrentIndex(target);
        unblock(m_balloonShapeCombo);
    }
    if (m_balloonTailCombo) {
        block(m_balloonTailCombo);
        const int tailIdx = balloon->tailPositionOverride >= 0 ? balloon->tailPositionOverride : static_cast<int>(BalloonTailPosition::Auto);
        int target = m_balloonTailCombo->findData(tailIdx);
        if (target < 0) target = 1;
        m_balloonTailCombo->setCurrentIndex(target);
        unblock(m_balloonTailCombo);
    }
    if (m_balloonBorderWidthSpin) {
        block(m_balloonBorderWidthSpin);
        m_balloonBorderWidthSpin->setValue(balloon->borderWidthOverride > 0 ? balloon->borderWidthOverride : 0.004);
        unblock(m_balloonBorderWidthSpin);
    }
    if (m_balloonCornerRadiusSpin) {
        block(m_balloonCornerRadiusSpin);
        m_balloonCornerRadiusSpin->setValue(balloon->cornerRadiusOverride >= 0 ? balloon->cornerRadiusOverride : 0.03);
        unblock(m_balloonCornerRadiusSpin);
    }
    if (m_balloonDashedCheck) {
        block(m_balloonDashedCheck);
        m_balloonDashedCheck->setChecked(balloon->dashedOverrideSet ? balloon->dashedOverride : false);
        unblock(m_balloonDashedCheck);
    }
}

QDockWidget *MainWindow::createListDock(const QString &title, QListWidget **listWidget)
{
    auto *dock = new QDockWidget(title, this);
    dock->setObjectName(title + "Dock");
    dock->setAllowedAreas(Qt::AllDockWidgetAreas);

    auto *list = new QListWidget(dock);
    dock->setWidget(list);
    *listWidget = list;

    return dock;
}

QDockWidget *MainWindow::createTextDock(const QString &title, QTextEdit **textWidget)
{
    auto *dock = new QDockWidget(title, this);
    dock->setObjectName(title + "Dock");
    dock->setAllowedAreas(Qt::AllDockWidgetAreas);

    auto *text = new QTextEdit(dock);
    text->setReadOnly(true);
    dock->setWidget(text);
    *textWidget = text;

    return dock;
}

void MainWindow::showBalloonStyleDialog()
{
    if (m_balloonStyleLibrary == nullptr) {
        return;
    }
    if (m_session == nullptr || m_session->activeBalloon() == nullptr) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("showBalloonStyleDialog: no active balloon selected."));
        return;
    }
    BalloonStyleDialog dialog(m_balloonStyleLibrary, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const BalloonStyle *selected = dialog.selectedStyle();
    if (selected == nullptr) {
        return;
    }
    if (dialog.isCustomizeRequested()) {
        m_session->applyBalloonStyleFromLibrary(selected->id);
        refreshUi();
        return;
    }
    m_session->applyBalloonStyleFromLibrary(selected->id);
    refreshUi();
}

void MainWindow::applyBalloonStyleToAllOnPage()
{
    if (m_balloonStyleLibrary == nullptr || m_session == nullptr) {
        return;
    }
    BalloonStyleDialog dialog(m_balloonStyleLibrary, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const BalloonStyle *selected = dialog.selectedStyle();
    if (selected == nullptr) {
        return;
    }
    m_session->applyBalloonStyleToAllOnPage(selected->id);
    refreshUi();
}

void MainWindow::resetActiveBalloonStyle()
{
    if (m_session == nullptr) return;
    m_session->resetActiveBalloonStyleOverrides();
    refreshUi();
}

void MainWindow::saveActiveBalloonAsCustom()
{
    if (m_session == nullptr || m_balloonStyleLibrary == nullptr) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Save balloon style as custom"),
                                                tr("Style name:"), QLineEdit::Normal,
                                                tr("My balloon style"), &ok);
    if (!ok || name.isEmpty()) return;
    const BalloonStyle saved = m_session->saveCurrentBalloonStyleAsCustom(name, {});
    if (saved.id.isEmpty()) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("saveActiveBalloonAsCustom: could not save (no active balloon or library missing)."));
    } else {
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Saved balloon style '%1' as custom id=%2.").arg(name, saved.id));
    }
    refreshUi();
}

void MainWindow::handleBalloonBorderWidthChanged(qreal width)
{
    if (m_session == nullptr) return;
    m_session->setActiveBalloonBorderWidth(width);
}

void MainWindow::handleBalloonCornerRadiusChanged(qreal radius)
{
    if (m_session == nullptr) return;
    m_session->setActiveBalloonCornerRadius(radius);
}

void MainWindow::showScreentoneDialog()
{
    if (m_screentoneLibrary == nullptr) return;
    if (m_session == nullptr || m_session->activePanel() == nullptr) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("showScreentoneDialog: no active panel selected."));
        return;
    }
    ScreentoneDialog dialog(m_screentoneLibrary, this);
    if (dialog.exec() != QDialog::Accepted) return;
    const ScreentoneStyle *selected = dialog.selectedStyle();
    if (selected == nullptr) return;
    m_session->applyScreentoneFromLibrary(selected->id);
    refreshUi();
}

void MainWindow::applyScreentoneToAllOnPage()
{
    if (m_screentoneLibrary == nullptr || m_session == nullptr) return;
    ScreentoneDialog dialog(m_screentoneLibrary, this);
    if (dialog.exec() != QDialog::Accepted) return;
    const ScreentoneStyle *selected = dialog.selectedStyle();
    if (selected == nullptr) return;
    m_session->applyScreentoneToAllOnPage(selected->id);
    refreshUi();
}

void MainWindow::resetActiveTone()
{
    if (m_session == nullptr) return;
    m_session->resetActiveToneOverrides();
    refreshUi();
}

void MainWindow::saveActiveToneAsCustom()
{
    if (m_session == nullptr || m_screentoneLibrary == nullptr) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Save screentone as custom"),
                                                tr("Style name:"), QLineEdit::Normal,
                                                tr("My screentone"), &ok);
    if (!ok || name.isEmpty()) return;
    const ScreentoneStyle saved = m_session->saveCurrentToneAsCustom(name, {});
    if (saved.id.isEmpty()) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("saveActiveToneAsCustom: could not save (no active panel or library missing)."));
    } else {
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Saved screentone '%1' as custom id=%2.").arg(name, saved.id));
    }
    refreshUi();
}

void MainWindow::refreshScreentoneEditorControls()
{
    if (m_screentoneEditorWidget == nullptr) return;
    const PanelNode *panel = (m_session != nullptr) ? m_session->activePanel() : nullptr;
    const bool show = panel != nullptr && m_session != nullptr
        && m_session->activeTool() == StudioTool::Tone;
    m_screentoneEditorWidget->setVisible(show);

    if (m_applyScreentoneAction) m_applyScreentoneAction->setEnabled(panel != nullptr);
    if (m_applyScreentoneToAllAction) m_applyScreentoneToAllAction->setEnabled(m_session != nullptr && m_session->activePage() != nullptr);
    if (m_resetScreentoneAction) m_resetScreentoneAction->setEnabled(panel != nullptr);
    if (m_saveScreentoneAsCustomAction) m_saveScreentoneAsCustomAction->setEnabled(panel != nullptr);

    if (panel == nullptr) {
        if (m_screentoneHeaderLabel) m_screentoneHeaderLabel->setText(QStringLiteral("(no active panel)"));
        return;
    }

    QString header;
    if (!panel->toneStyleLibraryId.isEmpty()) {
        header = QStringLiteral("Style: %1 [%2]%3")
                      .arg(panel->tonePreset, panel->toneStyleLibraryId,
                           panel->toneCustomized ? QStringLiteral(" • customized") : QString());
    } else {
        header = QStringLiteral("Preset: %1 (built-in)").arg(panel->tonePreset);
    }
    if (m_screentoneHeaderLabel) m_screentoneHeaderLabel->setText(header);

    if (m_screentoneDensitySpin) {
        m_screentoneDensitySpin->blockSignals(true);
        m_screentoneDensitySpin->setValue(panel->toneDensity >= 0 ? panel->toneDensity : 0.5);
        m_screentoneDensitySpin->blockSignals(false);
    }
    if (m_screentoneAngleSpin) {
        m_screentoneAngleSpin->blockSignals(true);
        m_screentoneAngleSpin->setValue(panel->toneAngle >= 0 ? panel->toneAngle : 0.0);
        m_screentoneAngleSpin->blockSignals(false);
    }
    if (m_screentoneScaleSpin) {
        m_screentoneScaleSpin->blockSignals(true);
        m_screentoneScaleSpin->setValue(panel->toneScale >= 0 ? panel->toneScale : 1.0);
        m_screentoneScaleSpin->blockSignals(false);
    }
}

void MainWindow::showAddSfxDialog()
{
    if (m_sfxLibrary == nullptr || m_session == nullptr) return;
    SfxDialog dialog(m_sfxLibrary, this);
    if (dialog.exec() != QDialog::Accepted) return;
    const SfxStyle *selected = dialog.selectedStyle();
    if (selected == nullptr) return;
    m_session->addSfxMaterialFromLibrary(selected->id);
    refreshUi();
}

void MainWindow::showApplySfxDialog()
{
    if (m_sfxLibrary == nullptr || m_session == nullptr) return;
    if (m_session->activeSfx() == nullptr) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("showApplySfxDialog: arm an SFX material first (or use Add SFX from Library)."));
        return;
    }
    SfxDialog dialog(m_sfxLibrary, this);
    if (dialog.exec() != QDialog::Accepted) return;
    const SfxStyle *selected = dialog.selectedStyle();
    if (selected == nullptr) return;
    m_session->applySfxFromLibraryToArmed(selected->id);
    refreshUi();
}

void MainWindow::resetActiveSfx()
{
    if (m_session == nullptr) return;
    m_session->resetActiveSfxOverrides();
    refreshUi();
}

void MainWindow::saveActiveSfxAsCustom()
{
    if (m_session == nullptr || m_sfxLibrary == nullptr) return;
    if (m_session->activeSfx() == nullptr) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Save SFX as custom"),
                                                tr("Style name:"), QLineEdit::Normal,
                                                tr("My SFX"), &ok);
    if (!ok || name.isEmpty()) return;
    const SfxStyle saved = m_session->saveCurrentSfxAsCustom(name, {});
    if (saved.id.isEmpty()) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("saveActiveSfxAsCustom: could not save (no active SFX or library missing)."));
    } else {
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Saved SFX '%1' as custom id=%2.").arg(name, saved.id));
    }
    refreshUi();
}

void MainWindow::refreshSfxEditorControls()
{
    if (m_sfxEditorWidget == nullptr) return;
    const MaterialCard *sfx = (m_session != nullptr) ? m_session->activeSfx() : nullptr;
    const bool show = sfx != nullptr;
    m_sfxEditorWidget->setVisible(show);

    if (m_addSfxMaterialAction) m_addSfxMaterialAction->setEnabled(m_sfxLibrary != nullptr);
    if (m_applySfxMaterialAction) m_applySfxMaterialAction->setEnabled(sfx != nullptr);
    if (m_resetSfxAction) m_resetSfxAction->setEnabled(sfx != nullptr);
    if (m_saveSfxAsCustomAction) m_saveSfxAsCustomAction->setEnabled(sfx != nullptr);

    if (sfx == nullptr) {
        if (m_sfxHeaderLabel) m_sfxHeaderLabel->setText(QStringLiteral("(no active SFX)"));
        return;
    }

    QString header;
    if (!sfx->sfxLibraryId.isEmpty()) {
        header = QStringLiteral("Style: %1 [%2]%3")
                      .arg(sfx->name, sfx->sfxLibraryId,
                           sfx->sfxCustomized ? QStringLiteral(" • customized") : QString());
    } else {
        header = QStringLiteral("Material: %1").arg(sfx->name);
    }
    if (m_sfxHeaderLabel) m_sfxHeaderLabel->setText(header);

    if (m_sfxShapeCombo) {
        m_sfxShapeCombo->blockSignals(true);
        int shapeIdx = 0;
        if (sfx->sfxShapeOverride >= 0) shapeIdx = m_sfxShapeCombo->findData(sfx->sfxShapeOverride);
        else if (!sfx->sfxLibraryId.isEmpty() && m_sfxLibrary) {
            if (auto *s = m_sfxLibrary->byId(sfx->sfxLibraryId)) {
                shapeIdx = m_sfxShapeCombo->findData(static_cast<int>(s->shape));
            }
        }
        if (shapeIdx < 0) shapeIdx = 0;
        m_sfxShapeCombo->setCurrentIndex(shapeIdx);
        m_sfxShapeCombo->blockSignals(false);
    }
    if (m_sfxScaleSpin) {
        m_sfxScaleSpin->blockSignals(true);
        qreal scale = sfx->sfxScaleOverride;
        if (scale <= 0.0 && !sfx->sfxLibraryId.isEmpty() && m_sfxLibrary) {
            if (auto *s = m_sfxLibrary->byId(sfx->sfxLibraryId)) scale = s->scale;
        }
        if (scale <= 0.0) scale = 1.0;
        m_sfxScaleSpin->setValue(scale);
        m_sfxScaleSpin->blockSignals(false);
    }
    if (m_sfxRotationSpin) {
        m_sfxRotationSpin->blockSignals(true);
        qreal rot = sfx->sfxRotationOverride;
        if (rot < -180.0 && !sfx->sfxLibraryId.isEmpty() && m_sfxLibrary) {
            if (auto *s = m_sfxLibrary->byId(sfx->sfxLibraryId)) rot = s->rotation;
        }
        if (rot < -180.0) rot = 0.0;
        m_sfxRotationSpin->setValue(rot);
        m_sfxRotationSpin->blockSignals(false);
    }
}

void MainWindow::showTextStyleDialog()
{
    if (m_textStyleLibrary == nullptr || m_session == nullptr) return;
    if (m_session->activeBalloon() == nullptr) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("showTextStyleDialog: no active balloon."));
        return;
    }
    TextStyleDialog dialog(m_textStyleLibrary, this);
    if (dialog.exec() != QDialog::Accepted) return;
    const TextStyle *selected = dialog.selectedStyle();
    if (selected == nullptr) return;
    m_session->applyTextStyleFromLibrary(selected->id);
    refreshUi();
}

void MainWindow::resetActiveBalloonText()
{
    if (m_session == nullptr) return;
    m_session->resetActiveBalloonTextOverrides();
    refreshUi();
}

void MainWindow::saveActiveTextStyleAsCustom()
{
    if (m_session == nullptr || m_textStyleLibrary == nullptr) return;
    if (m_session->activeBalloon() == nullptr) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Save text style as custom"),
                                                tr("Style name:"), QLineEdit::Normal,
                                                tr("My text style"), &ok);
    if (!ok || name.isEmpty()) return;
    const TextStyle saved = m_session->saveCurrentTextStyleAsCustom(name, {});
    if (saved.id.isEmpty()) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("saveActiveTextStyleAsCustom: could not save."));
    } else {
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Saved text style '%1' as custom id=%2.").arg(name, saved.id));
    }
    refreshUi();
}

void MainWindow::refreshTextStyleEditorControls()
{
    if (m_textStyleEditorWidget == nullptr) return;
    const SpeechBalloonNode *balloon = (m_session != nullptr) ? m_session->activeBalloon() : nullptr;
    const bool show = balloon != nullptr;
    m_textStyleEditorWidget->setVisible(show);

    if (m_applyTextStyleAction) m_applyTextStyleAction->setEnabled(balloon != nullptr);
    if (m_resetTextStyleAction) m_resetTextStyleAction->setEnabled(balloon != nullptr);
    if (m_saveTextStyleAsCustomAction) m_saveTextStyleAsCustomAction->setEnabled(balloon != nullptr);

    if (balloon == nullptr) {
        if (m_textStyleHeaderLabel) m_textStyleHeaderLabel->setText(QStringLiteral("(no active balloon)"));
        return;
    }

    QString header;
    if (!balloon->textStyleLibraryId.isEmpty()) {
        QString styleName = balloon->textStyleLibraryId;
        if (m_textStyleLibrary) {
            if (const TextStyle *ts = m_textStyleLibrary->byId(balloon->textStyleLibraryId)) {
                if (!ts->name.isEmpty()) styleName = ts->name;
            }
        }
        header = QStringLiteral("Style: %1 [%2]%3")
                      .arg(styleName, balloon->textStyleLibraryId,
                           balloon->textCustomized ? QStringLiteral(" • customized") : QString());
    } else {
        header = QStringLiteral("No text style applied");
    }
    if (m_textStyleHeaderLabel) m_textStyleHeaderLabel->setText(header);

    if (m_textFontFamilyCombo) {
        m_textFontFamilyCombo->blockSignals(true);
        QString family = balloon->textFontFamilyOverride;
        if (family.isEmpty() && !balloon->textStyleLibraryId.isEmpty() && m_textStyleLibrary) {
            if (auto *s = m_textStyleLibrary->byId(balloon->textStyleLibraryId)) family = s->fontFamily;
        }
        if (family.isEmpty()) family = "Comic Sans MS";
        m_textFontFamilyCombo->setCurrentFont(QFont(family));
        m_textFontFamilyCombo->blockSignals(false);
    }
    if (m_textFontSizeSpin) {
        m_textFontSizeSpin->blockSignals(true);
        int size = balloon->textFontSizeOverride;
        if (size <= 0 && !balloon->textStyleLibraryId.isEmpty() && m_textStyleLibrary) {
            if (auto *s = m_textStyleLibrary->byId(balloon->textStyleLibraryId)) size = s->fontSize;
        }
        if (size <= 0) size = 12;
        m_textFontSizeSpin->setValue(static_cast<double>(size));
        m_textFontSizeSpin->blockSignals(false);
    }
    if (m_textBoldCheck) {
        m_textBoldCheck->blockSignals(true);
        bool bold = balloon->textBoldOverride;
        if (!balloon->textBoldOverrideSet && !balloon->textStyleLibraryId.isEmpty() && m_textStyleLibrary) {
            if (auto *s = m_textStyleLibrary->byId(balloon->textStyleLibraryId)) bold = s->bold;
        }
        m_textBoldCheck->setChecked(bold);
        m_textBoldCheck->blockSignals(false);
    }
    if (m_textItalicCheck) {
        m_textItalicCheck->blockSignals(true);
        bool italic = balloon->textItalicOverride;
        if (!balloon->textItalicOverrideSet && !balloon->textStyleLibraryId.isEmpty() && m_textStyleLibrary) {
            if (auto *s = m_textStyleLibrary->byId(balloon->textStyleLibraryId)) italic = s->italic;
        }
        m_textItalicCheck->setChecked(italic);
        m_textItalicCheck->blockSignals(false);
    }
    if (m_textVerticalCheck) {
        m_textVerticalCheck->blockSignals(true);
        m_textVerticalCheck->setChecked(balloon->verticalText || balloon->styleName.contains(QLatin1String("Vertical"), Qt::CaseInsensitive));
        m_textVerticalCheck->blockSignals(false);
    }
    if (m_textLetterSpacingSpin) {
        m_textLetterSpacingSpin->blockSignals(true);
        qreal spacing = balloon->textLetterSpacingOverride;
        if (spacing <= -998.0 && !balloon->textStyleLibraryId.isEmpty() && m_textStyleLibrary) {
            if (auto *s = m_textStyleLibrary->byId(balloon->textStyleLibraryId)) spacing = s->letterSpacing;
        }
        if (spacing <= -998.0) spacing = 0.0;
        m_textLetterSpacingSpin->setValue(spacing);
        m_textLetterSpacingSpin->blockSignals(false);
    }
}

void MainWindow::refreshObjectEditorControls()
{
    if (!m_objectEditorWidget) return;
    const SceneObjectNode *obj = (m_session != nullptr) ? m_session->activeObject() : nullptr;
    const bool show = obj != nullptr;
    m_objectEditorWidget->setVisible(show);
    if (!show) {
        if (m_objectSourceLabel) m_objectSourceLabel->setText(QStringLiteral("(no object selected)"));
        return;
    }
    if (m_objectSourceLabel) m_objectSourceLabel->setText(QString("%1 [%2]").arg(obj->label, obj->category));
    if (m_objectDepthSpin) {
        m_objectDepthSpin->blockSignals(true);
        m_objectDepthSpin->setValue(obj->depth);
        m_objectDepthSpin->blockSignals(false);
    }
    if (m_objectRotationSpin) {
        m_objectRotationSpin->blockSignals(true);
        m_objectRotationSpin->setValue(obj->rotation);
        m_objectRotationSpin->blockSignals(false);
    }
    if (m_objectScaleSpin) {
        m_objectScaleSpin->blockSignals(true);
        m_objectScaleSpin->setValue(obj->scale);
        m_objectScaleSpin->blockSignals(false);
    }
    if (m_objectOpacitySpin) {
        m_objectOpacitySpin->blockSignals(true);
        m_objectOpacitySpin->setValue(obj->opacity);
        m_objectOpacitySpin->blockSignals(false);
    }
}

void MainWindow::showCastLibraryDialog()
{
    if (!m_session || !m_castLibrary) return;
    CastDialog dlg(m_castLibrary, this);
    if (dlg.exec() == QDialog::Accepted && dlg.selectedEntry()) {
        m_session->addCharacterFromLibrary(dlg.selectedEntry()->id);
        refreshCastDock();
        refreshCharacterEditorControls();
    }
}

void MainWindow::newCharacterFromDialog()
{
    if (!m_session) return;
    bool ok = false;
    QString name = QInputDialog::getText(this, "New Character", "Name:", QLineEdit::Normal, QString(), &ok);
    if (!ok || name.trimmed().isEmpty()) return;
    QString role = QInputDialog::getText(this, "New Character", "Role:", QLineEdit::Normal, QString(), &ok);
    if (!ok || role.trimmed().isEmpty()) role = "Unnamed";
    m_session->addBlankCharacter(name.trimmed(), role.trimmed());
    refreshCastDock();
    refreshCharacterEditorControls();
}

void MainWindow::generatePoseBankForActive()
{
    if (!m_session) return;
    bool ok = m_session->generatePoseBank();
    if (ok) {
        QString sheetMsg = QStringLiteral("3D Pose Bank generated successfully.");
        const CharacterDefinition *chDef = m_session->activeCharacter();
        if (chDef && m_panel3DManager) {
            const QStringList poses = {
                QStringLiteral("Neutral"), QStringLiteral("Hero Confident"), QStringLiteral("Action Punch"),
                QStringLiteral("Dramatic Guard"), QStringLiteral("Katana Draw"), QStringLiteral("Victory Peace")
            };
            QImage sheet(3 * 240 + 4 * 12, 2 * 300 + 3 * 12, QImage::Format_RGBA8888);
            sheet.fill(QColor(18, 20, 26));
            QPainter sp(&sheet);
            for (int i = 0; i < poses.size(); ++i) {
                PanelScene3D sc;
                sc.enabled = true;
                sc.renderState = PanelRenderState::Live;
                Panel3DCharacter c;
                c.id = chDef->id;
                c.vrmFilePath = chDef->vrmFilePath.isEmpty() ? QStringLiteral("builtin://anime/shonen_hero") : chDef->vrmFilePath;
                c.posePreset = poses[i];
                sc.characters = {c};
                sc.camera.preset = QStringLiteral("Full Body");
                sc.lt.styleMode = 2;
                const Render3D::LtRenderOutput out = m_panel3DManager->renderPanelScene(sc, 240, 300, false);
                const QRect cell(12 + (i % 3) * 252, 12 + (i / 3) * 312, 240, 300);
                if (out.success && !out.compositePreview.isNull()) sp.drawImage(cell, out.compositePreview);
                sp.setPen(QColor(240, 242, 248));
                sp.drawText(cell.adjusted(6, 4, -6, -4), Qt::AlignTop | Qt::AlignLeft, poses[i]);
            }
            sp.end();
            const QString outDir = QDir(m_projectRootPath).filePath(QStringLiteral("exports"));
            QDir().mkpath(outDir);
            const QString sheetPath = QDir(outDir).filePath(QStringLiteral("pose_sheet_%1.png").arg(chDef->id));
            if (Render3D::WicImageCodec::savePng(sheet, sheetPath)) {
                sheetMsg = QStringLiteral("Rendered 6-pose 3D character sheet:\n%1").arg(sheetPath);
            }
        }
        QMessageBox::information(this, QStringLiteral("3D Pose Sheet"), sheetMsg);
    } else {
        QMessageBox::warning(this, QStringLiteral("3D Pose Sheet"), QStringLiteral("Pose sheet generation requires Approved or Locked character state."));
    }
    refreshCharacterEditorControls();
    refreshCastDock();
}

void MainWindow::naturalizePoseForActive()
{
    if (!m_session) return;
    if (m_session->activeCharacter() == nullptr) {
        QMessageBox::information(this, "Naturalize Pose",
            "Select a character in the Cast dock first.");
        return;
    }
    if (m_session->activePanel() == nullptr) {
        QMessageBox::information(this, "Naturalize Pose",
            "Select a panel with strokes to naturalize.");
        return;
    }
    bool ok = m_session->naturalizePoseForActive();
    if (ok) {
        QMessageBox::information(this, "Naturalize Pose",
            "Local naturalization pass applied to the active panel based on the\n"
            "active character's pose bank. See character history for the audit entry.");
    } else {
        QMessageBox::warning(this, "Naturalize Pose",
            "Naturalization failed. The character must be Approved or Locked,\n"
            "and the active panel must contain at least one stroke.");
    }
    refreshCharacterEditorControls();
    refreshCastDock();
}

void MainWindow::openCharacterLockInspector()
{
    if (!m_session || !m_session->activeCharacter()) {
        QMessageBox::information(this, "No Active Character", "Select a character in the Cast dock first.");
        return;
    }
    if (m_characterEditorWidget) m_characterEditorWidget->setVisible(true);
    refreshCharacterEditorControls();
}

void MainWindow::removeActiveCharacter()
{
    if (!m_session || !m_session->activeCharacter()) return;
    auto reply = QMessageBox::question(this, "Remove Character",
        QString("Remove '%1' from cast?").arg(m_session->activeCharacter()->name),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (reply != QMessageBox::Yes) return;
    int idx = m_session->activeCharacterIndex();
    m_session->removeCharacter(idx);
    refreshCastDock();
    refreshCharacterEditorControls();
}

void MainWindow::refreshCharacterEditorControls()
{
    if (!m_session) return;
    const CharacterCard *c = m_session->activeCharacter();
    if (!c) {
        if (m_characterEditorWidget) m_characterEditorWidget->setVisible(false);
        return;
    }
    m_characterStateBadge->setText(characterApprovalStateName(c->approvalState));
    QString badgeColor;
    switch (c->approvalState) {
    case CharacterApprovalState::Concept:  badgeColor = "#6b6b6b"; break;
    case CharacterApprovalState::Draft:    badgeColor = "#4a7ab5"; break;
    case CharacterApprovalState::Approved: badgeColor = "#4a9a4a"; break;
    case CharacterApprovalState::Locked:   badgeColor = "#c89a3c"; break;
    }
    m_characterStateBadge->setStyleSheet(QString("QLabel { background: %1; color: white; border-radius: 3px; padding: 2px 8px; font-weight: bold; font-size: 11px; }").arg(badgeColor));
    m_characterVersionLabel->setText(QString("v%1").arg(c->currentVersion));
    m_characterNameEdit->blockSignals(true);
    m_characterNameEdit->setText(c->name);
    m_characterNameEdit->blockSignals(false);
    m_characterRoleEdit->blockSignals(true);
    m_characterRoleEdit->setText(c->role);
    m_characterRoleEdit->blockSignals(false);
    m_characterConceptEdit->blockSignals(true);
    m_characterConceptEdit->setText(c->conceptText);
    m_characterConceptEdit->blockSignals(false);
    m_characterStructuredPromptEdit->blockSignals(true);
    m_characterStructuredPromptEdit->setText(c->structuredPromptText);
    m_characterStructuredPromptEdit->blockSignals(false);
    m_characterNegativePromptEdit->blockSignals(true);
    m_characterNegativePromptEdit->setText(c->negativePromptText);
    m_characterNegativePromptEdit->blockSignals(false);
    m_characterRefList->clear();
    for (const QString &ref : c->referenceImageRefs) m_characterRefList->addItem(ref);
    m_characterAnchorList->clear();
    for (const QString &anchor : c->styleAnchors) m_characterAnchorList->addItem(anchor);
    m_characterMoveToDraftButton->setEnabled(c->approvalState == CharacterApprovalState::Concept);
    m_characterApproveButton->setEnabled(c->approvalState == CharacterApprovalState::Draft);
    m_characterLockButton->setEnabled(c->approvalState == CharacterApprovalState::Approved);
    m_characterReopenButton->setEnabled(c->approvalState == CharacterApprovalState::Locked);
    m_characterReapproveButton->setEnabled(c->approvalState == CharacterApprovalState::Locked);
    m_characterGeneratePoseBankButton->setEnabled(
        c->approvalState == CharacterApprovalState::Approved || c->approvalState == CharacterApprovalState::Locked);
    m_characterSaveAsCustomButton->setEnabled(
        c->approvalState == CharacterApprovalState::Approved || c->approvalState == CharacterApprovalState::Locked);
    m_characterRevertCombo->clear();
    for (const CharacterVersion &v : c->history) {
        m_characterRevertCombo->addItem(
            QString("v%1 - %2").arg(v.version).arg(v.notes.isEmpty() ? characterApprovalStateName(v.approvalState) : v.notes),
            v.version);
    }
    m_characterRevertButton->setEnabled(!c->history.isEmpty());
    QString hint;
    switch (c->approvalState) {
    case CharacterApprovalState::Concept:
        hint = "Concept → Draft to begin. Fill structured prompt before approval.";
        break;
    case CharacterApprovalState::Draft:
        hint = "Draft → Approved (requires structured prompt).";
        break;
    case CharacterApprovalState::Approved:
        hint = "Approved → Locked (requires lock notes). Pose bank available.";
        break;
    case CharacterApprovalState::Locked:
        hint = "Locked → Re-approve (creates new version). Pose bank available.";
        break;
    }
    m_characterHintLabel->setText(hint);
}

void MainWindow::handleCharacterNameEdited(const QString &name)
{
    if (m_session) m_session->setActiveCharacterName(name);
    refreshCastDock();
}

void MainWindow::handleCharacterRoleEdited(const QString &role)
{
    if (m_session) m_session->setActiveCharacterRole(role);
    refreshCastDock();
}

void MainWindow::handleCharacterConceptEdited()
{
    if (!m_session || !m_characterConceptEdit) return;
    m_session->setActiveCharacterConceptText(m_characterConceptEdit->toPlainText());
}

void MainWindow::handleCharacterStructuredPromptEdited()
{
    if (!m_session || !m_characterStructuredPromptEdit) return;
    m_session->setActiveCharacterStructuredPrompt(m_characterStructuredPromptEdit->toPlainText());
}

void MainWindow::handleCharacterNegativePromptEdited()
{
    if (!m_session || !m_characterNegativePromptEdit) return;
    m_session->setActiveCharacterNegativePrompt(m_characterNegativePromptEdit->toPlainText());
}

void MainWindow::handleAddCharacterRefClicked()
{
    if (!m_session) return;
    bool ok = false;
    QString ref = QInputDialog::getText(this, "Add Reference Image", "Image description or path:", QLineEdit::Normal, QString(), &ok);
    if (!ok || ref.trimmed().isEmpty()) return;
    m_session->addActiveCharacterReferenceImageRef(ref.trimmed());
    refreshCharacterEditorControls();
}

void MainWindow::handleRemoveCharacterRefClicked()
{
    if (!m_session) return;
    auto *item = m_characterRefList->currentItem();
    if (!item) return;
    m_session->removeActiveCharacterReferenceImageRef(item->text());
    refreshCharacterEditorControls();
}

void MainWindow::handleAddCharacterAnchorClicked()
{
    if (!m_session) return;
    bool ok = false;
    QString anchor = QInputDialog::getText(this, "Add Style Anchor", "Style anchor:", QLineEdit::Normal, QString(), &ok);
    if (!ok || anchor.trimmed().isEmpty()) return;
    m_session->addActiveCharacterStyleAnchor(anchor.trimmed());
    refreshCharacterEditorControls();
}

void MainWindow::handleRemoveCharacterAnchorClicked()
{
    if (!m_session) return;
    auto *item = m_characterAnchorList->currentItem();
    if (!item) return;
    m_session->removeActiveCharacterStyleAnchor(item->text());
    refreshCharacterEditorControls();
}

void MainWindow::handleCharacterMoveToDraftClicked()
{
    if (m_session) m_session->transitionActiveCharacterTo(CharacterApprovalState::Draft);
    refreshCharacterEditorControls();
    refreshCastDock();
}

void MainWindow::handleCharacterApproveClicked()
{
    if (m_session) m_session->transitionActiveCharacterTo(CharacterApprovalState::Approved);
    refreshCharacterEditorControls();
    refreshCastDock();
}

void MainWindow::handleCharacterLockClicked()
{
    if (!m_session) return;
    bool ok = false;
    QString notes = QInputDialog::getText(this, "Lock Character", "Lock notes (required):", QLineEdit::Normal, QString(), &ok);
    if (!ok || notes.trimmed().isEmpty()) {
        QMessageBox::warning(this, "Lock Cancelled", "Lock requires non-empty lock notes.");
        return;
    }
    m_session->transitionActiveCharacterTo(CharacterApprovalState::Locked, notes.trimmed());
    refreshCharacterEditorControls();
    refreshCastDock();
}

void MainWindow::handleCharacterReopenClicked()
{
    if (m_session) m_session->transitionActiveCharacterTo(CharacterApprovalState::Draft);
    refreshCharacterEditorControls();
    refreshCastDock();
}

void MainWindow::handleCharacterReapproveClicked()
{
    if (m_session) m_session->transitionActiveCharacterTo(CharacterApprovalState::Approved);
    refreshCharacterEditorControls();
    refreshCastDock();
}

void MainWindow::handleSaveActiveCharacterAsCustomClicked()
{
    if (!m_session) return;
    bool ok = false;
    QString name = QInputDialog::getText(this, "Save as Custom", "Custom name:", QLineEdit::Normal, QString(), &ok);
    if (!ok || name.trimmed().isEmpty()) return;
    m_session->saveCurrentCharacterAsCustom(name.trimmed(), {});
    QMessageBox::information(this, "Saved", QString("Character saved as '%1' to library.").arg(name.trimmed()));
}

