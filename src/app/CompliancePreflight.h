#pragma once

#include "DocumentModel.h"

#include <QList>
#include <QString>

enum class TargetPlatform
{
    WebtoonCanvas,
    ShonenJumpPlus,
    KindleKdp,
    GenericPrint
};

struct ComplianceFinding
{
    bool blocking = false;
    QString code;
    QString message;
};

struct CleanRoomCertificate
{
    bool passed = false;
    QString platformName;
    QString projectTitle;
    QString generatedAtIso;
    QString engineVersion = QStringLiteral("Crow Studio Native 1.0");
    int totalPages = 0;
    int totalPanels = 0;
    int panelsWith3DStage = 0;
    int acceptedAiJobs = 0;
    int nonCleanAssets = 0;
    QString documentSha256;
    QList<ComplianceFinding> findings;

    QString toJson() const;
    QString toMarkdown() const;
};

/* Audits a ProjectDocument for human-authored + local procedural/3D clean-room provenance
 * against platform submission rules and generates verifiable JSON/Markdown certificates. */
class CompliancePreflight
{
public:
    static QString platformDisplayName(TargetPlatform platform);
    static CleanRoomCertificate auditDocument(
        const ProjectDocument &document,
        TargetPlatform platform = TargetPlatform::WebtoonCanvas);

    static bool exportCertificateJson(
        const CleanRoomCertificate &cert,
        const QString &filePath,
        QString *errorOut = nullptr);

    static bool exportCertificateMarkdown(
        const CleanRoomCertificate &cert,
        const QString &filePath,
        QString *errorOut = nullptr);
};
