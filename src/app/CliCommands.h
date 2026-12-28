#pragma once

#include <QString>

int runSelfTest();
int runSelfTestGui();
int runCaptureShowcase(const QString &outDir, const QString &optionalVrmPath = QString());
int runVrmDemo(const QString &vrmPath, const QString &outDir);
int runAuditVrmDir(const QString &rootDir, const QString &outContactPng);
int runExportVerifySamples(const QString &outDir);
int runGoldSet(const QString &outDir);
int runRenderElitePage(const QString &outDir, const QString &stylePreset = QStringLiteral("Shonen Jump B&W"));
int runRenderOneShot(
    const QString &outDir,
    const QString &stylePreset = QStringLiteral("Shonen Jump B&W"),
    int targetPages = 6,
    const QString &storyOrScriptPath = QStringLiteral("vermilion_watch"));
int runGenerateCastSheet(
    const QString &outDir,
    const QString &stylePreset = QStringLiteral("Shonen Jump B&W"));
