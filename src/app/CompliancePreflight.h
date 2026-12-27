#pragma once

#include "DocumentModel.h"

#include <QList>
#include <QString>
#include <QStringList>

enum class TargetPlatform
{
    WebtoonCanvas,
    WebtoonContest,
    Tapas,
    ShonenJumpPlus,
    KindleKdp,
    Steam,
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
    int artAiItems = 0;
    int textAiItems = 0;
    int nonCleanAssets = 0;
    QString kdpDisclosureCategory;
    QString steamDisclosureText;
    QStringList disclosureChecklist;
    QString documentSha256;
    QString certificateSha256;
    QList<ComplianceFinding> findings;

    QString toJson() const;
    QString toMarkdown() const;
};

/* §37 Platform AI Compliance & Clean-Room Provenance Auditor:
 * Distinguishes generative art-AI vs text-AI provenance across pages, layers,
 * 3D panels/props, materials, and accepted assist jobs; ignores rejected,
 * cancelled, failed, and reverted jobs; generates platform-specific KDP/Steam/
 * Tapas/WEBTOON disclosure checklists and cryptographically verifiable SHA-256
 * Clean-Room Certificates. */
class CompliancePreflight
{
public:
    static QString platformDisplayName(TargetPlatform platform);
    static CleanRoomCertificate auditDocument(
        const ProjectDocument &document,
        TargetPlatform platform = TargetPlatform::WebtoonCanvas);

    static bool verifyCertificate(
        const QString &certificateJsonText,
        const ProjectDocument &document,
        QString *reasonOut = nullptr);

    static bool exportCertificateJson(
        const CleanRoomCertificate &cert,
        const QString &filePath,
        QString *errorOut = nullptr);

    static bool exportCertificateMarkdown(
        const CleanRoomCertificate &cert,
        const QString &filePath,
        QString *errorOut = nullptr);
};
