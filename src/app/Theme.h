#pragma once

#include <QColor>
#include <QFont>
#include <QString>

namespace MangaTheme {

// Canvas / Stage
inline const QColor CanvasBackground   = QColor("#2b2d31");
inline const QColor PageBackground     = QColor("#f5f0e7");
inline const QColor PageFrame          = QColor("#2f241c");

// Panel rendering
inline const QColor PanelFrameDefault  = QColor("#000000");
inline const QColor PanelFrameSelected = QColor("#c96d2d");
inline const QColor PanelLabelDefault  = QColor("#7f6b56");
inline const QColor PanelLabelSelected = QColor("#c96d2d");

// Balloon rendering
inline const QColor BalloonFrameDefault  = QColor("#000000");
inline const QColor BalloonFrameSelected = QColor("#c96d2d");
inline const QColor BalloonFillDefault   = QColor("#ffffff");
inline const QColor BalloonFillSelected  = QColor("#fff6dd");
inline const QColor BalloonText          = QColor("#1a1410");
inline const QColor BalloonTailHandle    = QColor("#c96d2d");

// Object rendering
inline const QColor ObjectFrameDefault  = QColor("#625547");
inline const QColor ObjectFrameSelected = QColor("#c96d2d");
inline const QColor ObjectFillDefault   = QColor("#e8e0d4");
inline const QColor ObjectFillSelected  = QColor("#efe0c7");

// Object category fills
inline const QColor ObjectFillBackground = QColor("#d9d0bf");
inline const QColor ObjectFillEffect     = QColor("#f1dcc1");

// Screentone default ink
inline const QColor DefaultInk = QColor("#1a1410");

// Guide overlays (bleed/trim/safe)
inline const QColor BleedGuide  = QColor(0, 180, 0, 160);
inline const QColor TrimGuide   = QColor(220, 40, 40, 180);
inline const QColor SafeGuide   = QColor(40, 120, 220, 160);
inline const QColor GuideLabel  = QColor(120, 120, 120, 200);

// Gutter visualization
inline const QColor GutterGuide = QColor(180, 180, 180, 100);

// Resize handles
inline const QColor HandleOutline = QColor("#2b2d31");
inline const QColor HandleFill    = QColor("#ffffff");

// Text / labels
inline const QColor HeadingText   = QColor("#7f6b56");
inline const QColor SubtitleText  = QColor("#d7cab8");
inline const QColor BannerText    = QColor("#fff6dd");

// Template editor banner
inline const QColor TemplateBannerBg   = QColor("#c96d2d");
inline const QColor TemplateBannerText = QColor("#ffffff");

// Preview card backgrounds (shared across all library previews)
inline const QColor CardBackground = QColor("#fbf6ec");
inline const QColor CardBorder     = QColor("#1d1a16");
inline const QColor CardLabel      = QColor("#1d1a16");
inline const QColor CardSelected   = QColor("#c96d2d");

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

// UI widget colors for dark mode
inline const QColor DarkWindowBg      = QColor("#1e1e1e");
inline const QColor DarkWindowFg      = QColor("#e0e0e0");
inline const QColor DarkDockBg        = QColor("#252525");
inline const QColor DarkToolbarBg     = QColor("#2d2d2d");
inline const QColor DarkAccent        = QColor("#c96d2d");
inline const QColor DarkSeparator     = QColor("#3a3a3a");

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
