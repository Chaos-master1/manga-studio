#pragma once

#include <QString>

class QApplication;

/* Crow Studio Obsidian & Crimson Ink design system stylesheet & palette builder. */
class StudioTheme
{
public:
    static QString buildMasterStyleSheet();
    static void applyToApplication(QApplication *app);
};
