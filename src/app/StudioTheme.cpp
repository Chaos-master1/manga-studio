#include "StudioTheme.h"
#include "Theme.h"

#include <QApplication>
#include <QPalette>

QString StudioTheme::buildMasterStyleSheet()
{
    return QStringLiteral(R"QSS(
* {
    font-family: "Segoe UI", "Yu Gothic UI", sans-serif;
    outline: none;
}

QMainWindow, QDialog {
    background-color: #14171e;
    color: #eef1f6;
}

QMainWindow::separator {
    background: #252b38;
    width: 3px;
    height: 3px;
}

QMainWindow::separator:hover {
    background: #dc3d34;
}

QMenuBar {
    background-color: #111318;
    color: #dfe4ee;
    border-bottom: 1px solid #252b38;
    padding: 2px 6px;
}

QMenuBar::item {
    background: transparent;
    padding: 4px 10px;
    border-radius: 4px;
}

QMenuBar::item:selected {
    background-color: #252b38;
    color: #ffffff;
}

QMenu {
    background-color: #181c24;
    color: #eef1f6;
    border: 1px solid #2e3545;
    padding: 4px 0px;
}

QMenu::item {
    padding: 6px 26px 6px 24px;
}

QMenu::item:selected {
    background-color: #dc3d34;
    color: #ffffff;
}

QMenu::separator {
    height: 1px;
    background: #2a303e;
    margin: 4px 8px;
}

QToolBar {
    background-color: #181c24;
    border: none;
    border-bottom: 1px solid #252b38;
    border-right: 1px solid #252b38;
    spacing: 4px;
    padding: 4px 6px;
}

QToolBar::separator {
    background-color: #2a303e;
    width: 1px;
    height: 1px;
    margin: 4px 6px;
}

QToolButton {
    background-color: transparent;
    color: #d4dae6;
    border: 1px solid transparent;
    border-radius: 5px;
    padding: 5px 8px;
    font-size: 9pt;
    font-weight: 500;
}

QToolButton:hover {
    background-color: #242a37;
    border: 1px solid #353e50;
    color: #ffffff;
}

QToolButton:checked {
    background-color: #361b1c;
    border: 1px solid #dc3d34;
    color: #ffffff;
}

QToolButton:pressed {
    background-color: #dc3d34;
    color: #ffffff;
}

QDockWidget {
    color: #eef1f6;
    titlebar-close-icon: none;
    titlebar-normal-icon: none;
}

QDockWidget::title {
    background-color: #1c202a;
    color: #e4e8f0;
    padding: 7px 10px;
    border-top: 1px solid #2a303e;
    border-bottom: 1px solid #2a303e;
    font-weight: 600;
    font-size: 9pt;
    letter-spacing: 0.4px;
}

QDockWidget > QWidget {
    background-color: #181c24;
    color: #eef1f6;
}

QTabWidget::pane {
    border: 1px solid #262c3a;
    border-radius: 4px;
    background-color: #161a22;
}

QTabBar::tab {
    background-color: #14171e;
    color: #9ca6b8;
    border: 1px solid #242a37;
    padding: 5px 6px;
    margin-right: 1px;
    border-top-left-radius: 4px;
    border-top-right-radius: 4px;
}

QTabBar::tab:hover {
    background-color: #1f2430;
    color: #eef1f6;
}

QTabBar::tab:selected {
    background-color: #1c212c;
    color: #ffffff;
    border-bottom: 2px solid #dc3d34;
}

QGroupBox {
    border: 1px solid #282f3e;
    border-radius: 6px;
    margin-top: 12px;
    padding: 10px 8px 8px 8px;
    font-weight: 600;
    color: #dfe4ee;
    background-color: #161a22;
}

QGroupBox::title {
    subcontrol-origin: margin;
    subcontrol-position: top left;
    left: 10px;
    padding: 0 6px;
    color: #ef6b64;
    font-size: 8.5pt;
    background-color: #161a22;
}

QPushButton {
    background-color: #232836;
    color: #eef1f6;
    border: 1px solid #323a4d;
    border-radius: 5px;
    padding: 5px 11px;
    font-size: 9pt;
    font-weight: 500;
}

QPushButton:hover {
    background-color: #2c3345;
    border-color: #465068;
}

QPushButton:pressed {
    background-color: #dc3d34;
    border-color: #ef534a;
    color: #ffffff;
}

QPushButton:disabled {
    background-color: #191d26;
    border-color: #232834;
    color: #636d80;
}

QPushButton[accent="true"] {
    background-color: #dc3d34;
    border: 1px solid #ef534a;
    color: #ffffff;
    font-weight: 600;
}

QPushButton[accent="true"]:hover {
    background-color: #e94d44;
}

QPushButton[accent="true"]:pressed {
    background-color: #b92d25;
}

QSlider::groove:horizontal {
    height: 5px;
    background: #252b38;
    border-radius: 2px;
}

QSlider::sub-page:horizontal {
    background: #dc3d34;
    border-radius: 2px;
}

QSlider::handle:horizontal {
    background: #f5f7fb;
    border: 2px solid #dc3d34;
    width: 12px;
    height: 12px;
    margin: -5px 0;
    border-radius: 7px;
}

QSlider::handle:horizontal:hover {
    background: #ffffff;
    border-color: #ff6961;
}

QComboBox, QSpinBox, QDoubleSpinBox, QLineEdit {
    background-color: #12151c;
    color: #eef1f6;
    border: 1px solid #2b3242;
    border-radius: 4px;
    padding: 4px 8px;
    selection-background-color: #dc3d34;
}

QSpinBox, QDoubleSpinBox {
    padding: 3px 6px;
}

QComboBox:focus, QSpinBox:focus, QDoubleSpinBox:focus, QLineEdit:focus {
    border: 1px solid #dc3d34;
}

QComboBox::drop-down {
    border: none;
    width: 20px;
}

QComboBox QAbstractItemView {
    background-color: #181c24;
    color: #eef1f6;
    border: 1px solid #353e50;
    selection-background-color: #dc3d34;
}

QTextEdit, QListWidget {
    background-color: #12151c;
    color: #eef1f6;
    border: 1px solid #262c3a;
    border-radius: 4px;
    padding: 4px;
}

QListWidget::item {
    border-radius: 4px;
    padding: 4px 6px;
    margin: 1px 0px;
}

QListWidget::item:hover {
    background-color: #202532;
}

QListWidget::item:selected {
    background-color: #361b1c;
    border: 1px solid #dc3d34;
    color: #ffffff;
}

QCheckBox {
    spacing: 6px;
    color: #dfe4ee;
}

QCheckBox::indicator {
    width: 15px;
    height: 15px;
    border-radius: 3px;
    border: 1px solid #3b4459;
    background-color: #12151c;
}

QCheckBox::indicator:checked {
    background-color: #dc3d34;
    border-color: #ef534a;
}

QScrollBar:vertical {
    background: #12151c;
    width: 9px;
    margin: 0px;
}

QScrollBar::handle:vertical {
    background: #2e3546;
    min-height: 24px;
    border-radius: 4px;
}

QScrollBar::handle:vertical:hover {
    background: #dc3d34;
}

QScrollBar:horizontal {
    background: #12151c;
    height: 9px;
    margin: 0px;
}

QScrollBar::handle:horizontal {
    background: #2e3546;
    min-width: 24px;
    border-radius: 4px;
}

QScrollBar::handle:horizontal:hover {
    background: #dc3d34;
}

QScrollBar::add-line, QScrollBar::sub-line {
    width: 0px;
    height: 0px;
}

QStatusBar {
    background-color: #111318;
    color: #b7c0d1;
    border-top: 1px solid #252b38;
    padding: 2px 6px;
}

QToolTip {
    background-color: #1c202a;
    color: #ffffff;
    border: 1px solid #dc3d34;
    padding: 4px 8px;
    border-radius: 4px;
}
)QSS");
}

void StudioTheme::applyToApplication(QApplication *app)
{
    if (!app) {
        return;
    }

    QPalette darkPalette;
    darkPalette.setColor(QPalette::Window, MangaTheme::DarkWindowBg);
    darkPalette.setColor(QPalette::WindowText, MangaTheme::DarkWindowFg);
    darkPalette.setColor(QPalette::Base, QColor("#12151c"));
    darkPalette.setColor(QPalette::AlternateBase, QColor("#181c24"));
    darkPalette.setColor(QPalette::ToolTipBase, MangaTheme::DarkToolbarBg);
    darkPalette.setColor(QPalette::ToolTipText, MangaTheme::DarkWindowFg);
    darkPalette.setColor(QPalette::Text, MangaTheme::DarkWindowFg);
    darkPalette.setColor(QPalette::Button, MangaTheme::DarkToolbarBg);
    darkPalette.setColor(QPalette::ButtonText, MangaTheme::DarkWindowFg);
    darkPalette.setColor(QPalette::BrightText, QColor("#ef534a"));
    darkPalette.setColor(QPalette::Link, QColor("#ef534a"));
    darkPalette.setColor(QPalette::Highlight, MangaTheme::DarkAccent);
    darkPalette.setColor(QPalette::HighlightedText, Qt::white);
    darkPalette.setColor(QPalette::Disabled, QPalette::Text, QColor("#636d80"));
    darkPalette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor("#636d80"));
    app->setPalette(darkPalette);
    app->setStyleSheet(buildMasterStyleSheet());
}
