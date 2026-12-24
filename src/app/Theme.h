#pragma once

#include <QColor>
#include <QFont>
#include <QString>

namespace MangaTheme {

// Canvas / Stage
inline const QColor CanvasBackground   = QColor("#111318");
inline const QColor PageBackground     = QColor("#fcfbf7");
inline const QColor PageFrame          = QColor("#191716");

// Panel rendering
inline const QColor PanelFrameDefault  = QColor("#000000");
inline const QColor PanelFrameSelected = QColor("#dc3d34");
inline const QColor PanelLabelDefault  = QColor("#7f6b56");
inline const QColor PanelLabelSelected = QColor("#dc3d34");

// Balloon rendering
inline const QColor BalloonFrameDefault  = QColor("#000000");
inline const QColor BalloonFrameSelected = QColor("#dc3d34");
inline const QColor BalloonFillDefault   = QColor("#ffffff");
inline const QColor BalloonFillSelected  = QColor("#fff6dd");
inline const QColor BalloonText          = QColor("#1a1410");
inline const QColor BalloonTailHandle    = QColor("#dc3d34");

// Object rendering
inline const QColor ObjectFrameDefault  = QColor("#625547");
inline const QColor ObjectFrameSelected = QColor("#dc3d34");
inline const QColor ObjectFillDefault   = QColor("#e8e0d4");
inline const QColor ObjectFillSelected  = QColor("#efe0c7");

// Object category fills
inline const QColor ObjectFillBackground = QColor("#d9d0bf");
inline const QColor ObjectFillEffect     = QColor("#f1dcc1");

// Screentone default ink
inline const QColor DefaultInk = QColor("#1a1410");

// Guide overlays (authentic Japanese B4 non-photo blue & crimson trim)
inline const QColor BleedGuide  = QColor(56, 189, 248, 125);
inline const QColor TrimGuide   = QColor(220, 61, 52, 175);
inline const QColor SafeGuide   = QColor(56, 189, 248, 165);
inline const QColor GuideLabel  = QColor(148, 163, 184, 195);

// Gutter visualization
inline const QColor GutterGuide = QColor(180, 180, 180, 100);

// Resize handles
inline const QColor HandleOutline = QColor("#111318");
inline const QColor HandleFill    = QColor("#ffffff");

// Text / labels
inline const QColor HeadingText   = QColor("#7f6b56");
inline const QColor SubtitleText  = QColor("#d7cab8");
inline const QColor BannerText    = QColor("#fff6dd");

// Template editor banner
inline const QColor TemplateBannerBg   = QColor("#dc3d34");
inline const QColor TemplateBannerText = QColor("#ffffff");

// Preview card backgrounds (shared across all library previews)
inline const QColor CardBackground = QColor("#fcfbf7");
inline const QColor CardBorder     = QColor("#191716");
inline const QColor CardLabel      = QColor("#191716");
inline const QColor CardSelected   = QColor("#dc3d34");

// Character state badges
inline const QColor BadgeConcept  = QColor("#6b6b6b");
inline const QColor BadgeDraft    = QColor("#4a7ab5");
inline const QColor BadgeApproved = QColor("#4a9a4a");
inline const QColor BadgeLocked   = QColor("#c89a3c");

// Cast preview silhouette
inline const QColor CastSilhouetteFill   = QColor("#2a2018");
inline const QColor CastSilhouetteOutline = QColor("#1a1208");
inline const QColor CastNameText         = QColor("#3a2c20");
inline const QColor CastRoleText         = QColor("#7a6450");
inline const QColor CastCardFill         = QColor("#f3e6c4");
inline const QColor CastCardBorder       = QColor("#5a4030");

// SFX defaults
inline const QColor SfxPrimary   = QColor("#ffe066");
inline const QColor SfxAccent    = QColor("#1a1410");

// Default stroke/tool colors
inline const QColor PencilColor = QColor("#1a1410");
inline const QColor InkColor    = QColor("#000000");
inline const QColor EraserColor = QColor("#ffffff");

// UI widget colors for Obsidian & Crimson Ink dark mode
inline const QColor DarkWindowBg      = QColor("#14171e");
inline const QColor DarkWindowFg      = QColor("#eef1f6");
inline const QColor DarkDockBg        = QColor("#181c24");
inline const QColor DarkToolbarBg     = QColor("#1c202a");
inline const QColor DarkAccent        = QColor("#dc3d34");
inline const QColor DarkSeparator     = QColor("#2a303e");

inline QFont defaultFont()
{
    QFont f("Segoe UI", 9);
    f.setStyleStrategy(QFont::PreferAntialias);
    return f;
}

inline QFont headingFont()
{
    QFont f("Segoe UI", 9, QFont::Bold);
    f.setStyleStrategy(QFont::PreferAntialias);
    return f;
}

inline QFont labelFont()
{
    QFont f("Segoe UI", 8);
    f.setCapitalization(QFont::AllUppercase);
    f.setStyleStrategy(QFont::PreferAntialias);
    return f;
}

inline QFont balloonFont()
{
    QFont f("Segoe UI", 9);
    f.setCapitalization(QFont::MixedCase);
    f.setStyleStrategy(QFont::PreferAntialias);
    return f;
}

} // namespace MangaTheme
