#include "CompliancePreflight.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace
{

QString computeDocumentHash(const ProjectDocument &doc)
{
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(doc.title.toUtf8());
    hash.addData(doc.lane.toUtf8());
    hash.addData(readingDirectionName(doc.readingDirection).toUtf8());
    for (const PageNode &pg : doc.pages) {
        hash.addData(pg.id.toUtf8());
        hash.addData(pg.title.toUtf8());
        for (const PanelNode &pn : pg.panels) {
            hash.addData(pn.id.toUtf8());
            hash.addData(QByteArray::number(pn.strokes.size()));
            hash.addData(QByteArray::number(pn.balloons.size()));
            hash.addData(QByteArray::number(pn.objects.size()));
            if (pn.scene3d.enabled) {
                hash.addData("3d");
                hash.addData(pn.scene3d.bakedSceneHash.toUtf8());
                for (const Panel3DCharacter &ch : pn.scene3d.characters) {
                    hash.addData(ch.vrmFilePath.toUtf8());
                    hash.addData(ch.posePreset.toUtf8());
                }
            }
        }
    }
    for (const AssistJob &job : doc.assistJobs) {
        hash.addData(job.id.toUtf8());
        hash.addData(assistJobStateName(job.state).toUtf8());
    }
    return QString::fromLatin1(hash.result().toHex());
}

bool writeTextFile(const QString &filePath, const QString &text, QString *errorOut)
{
    const QFileInfo fi(filePath);
    if (!fi.absolutePath().isEmpty()) {
        QDir().mkpath(fi.absolutePath());
    }
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        if (errorOut) *errorOut = QStringLiteral("Failed to write compliance file: %1").arg(filePath);
        return false;
    }
    file.write(text.toUtf8());
    file.close();
    return true;
}

} // namespace

QString CleanRoomCertificate::toJson() const
{
    QJsonArray findingsArr;
    for (const ComplianceFinding &f : findings) {
        findingsArr.append(QJsonObject{
            {QStringLiteral("blocking"), f.blocking},
            {QStringLiteral("code"), f.code},
            {QStringLiteral("message"), f.message}
        });
    }

    const QJsonObject root{
        {QStringLiteral("schema"), QStringLiteral("crow-cleanroom-cert/1")},
        {QStringLiteral("passed"), passed},
        {QStringLiteral("platform"), platformName},
        {QStringLiteral("projectTitle"), projectTitle},
        {QStringLiteral("generatedAtIso"), generatedAtIso},
        {QStringLiteral("engineVersion"), engineVersion},
        {QStringLiteral("totalPages"), totalPages},
        {QStringLiteral("totalPanels"), totalPanels},
        {QStringLiteral("panelsWith3DStage"), panelsWith3DStage},
        {QStringLiteral("acceptedAiJobs"), acceptedAiJobs},
        {QStringLiteral("nonCleanAssets"), nonCleanAssets},
        {QStringLiteral("documentSha256"), documentSha256},
        {QStringLiteral("findings"), findingsArr}
    };
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented));
}

QString CleanRoomCertificate::toMarkdown() const
{
    QString md;
    md += QStringLiteral("# Crow Studio Clean-Room Provenance Certificate\n\n");
    md += QStringLiteral("- **Status:** %1\n").arg(passed ? QStringLiteral("PASS (Clean-Room Verified)") : QStringLiteral("FAIL (Action Required)"));
    md += QStringLiteral("- **Platform Target:** %1\n").arg(platformName);
    md += QStringLiteral("- **Project Title:** %1\n").arg(projectTitle);
    md += QStringLiteral("- **Generated At:** %1\n").arg(generatedAtIso);
    md += QStringLiteral("- **Engine:** %1\n").arg(engineVersion);
    md += QStringLiteral("- **Document SHA-256:** `%1`\n\n").arg(documentSha256);
    md += QStringLiteral("## Telemetry Summary\n\n");
    md += QStringLiteral("| Metric | Value |\n| --- | --- |\n");
    md += QStringLiteral("| Pages | %1 |\n").arg(totalPages);
    md += QStringLiteral("| Panels | %1 |\n").arg(totalPanels);
    md += QStringLiteral("| Panels Using Local 3D/LT Stage | %1 |\n").arg(panelsWith3DStage);
    md += QStringLiteral("| Accepted Cloud AI Jobs | %1 |\n").arg(acceptedAiJobs);
    md += QStringLiteral("| Flagged Non-Clean Assets | %1 |\n\n").arg(nonCleanAssets);
    md += QStringLiteral("## Findings\n\n");
    if (findings.isEmpty()) {
        md += QStringLiteral("No blocking issues or advisories found. 100% human-authored + local deterministic 3D/HLSL pipeline.\n");
    } else {
        for (const ComplianceFinding &f : findings) {
            md += QStringLiteral("- [%1] `%2`: %3\n")
                .arg(f.blocking ? QStringLiteral("BLOCKING") : QStringLiteral("ADVISORY"), f.code, f.message);
        }
    }
    return md;
}

QString CompliancePreflight::platformDisplayName(TargetPlatform platform)
{
    switch (platform) {
    case TargetPlatform::WebtoonCanvas:  return QStringLiteral("WEBTOON Canvas");
    case TargetPlatform::ShonenJumpPlus: return QStringLiteral("Shonen Jump+ / Manga Plus");
    case TargetPlatform::KindleKdp:      return QStringLiteral("Amazon Kindle / KDP");
    case TargetPlatform::GenericPrint:   return QStringLiteral("Print B4 / Commercial Press");
    }
    return QStringLiteral("Generic Print");
}

CleanRoomCertificate CompliancePreflight::auditDocument(
    const ProjectDocument &document,
    TargetPlatform platform)
{
    CleanRoomCertificate cert;
    cert.platformName = platformDisplayName(platform);
    cert.projectTitle = document.title.isEmpty() ? QStringLiteral("Untitled Story") : document.title;
    cert.generatedAtIso = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    cert.totalPages = static_cast<int>(document.pages.size());
    cert.documentSha256 = computeDocumentHash(document);

    if (document.pages.isEmpty()) {
        cert.findings.append(ComplianceFinding{
            true,
            QStringLiteral("NO_PAGES"),
            QStringLiteral("Document contains zero pages and cannot be submitted.")
        });
    }

    for (int pIdx = 0; pIdx < document.pages.size(); ++pIdx) {
        const PageNode &pg = document.pages[pIdx];
        cert.totalPanels += static_cast<int>(pg.panels.size());
        if (pg.panels.isEmpty()) {
            cert.findings.append(ComplianceFinding{
                false,
                QStringLiteral("EMPTY_PAGE"),
                QStringLiteral("Page %1 (%2) currently has 0 panels.").arg(pIdx + 1).arg(pg.title)
            });
        }
        for (const PanelNode &pn : pg.panels) {
            if (pn.scene3d.enabled) {
                ++cert.panelsWith3DStage;
            }
            if (!pn.scene3d.aiProvenanceTag.trimmed().isEmpty()) {
                ++cert.nonCleanAssets;
                cert.findings.append(ComplianceFinding{
                    true,
                    QStringLiteral("AI_PANEL_FINISH"),
                    QStringLiteral("Page %1 (%2) panel '%3' contains local AI output (%4); disclose under KDP/Steam or return panel to Live 3D for strict No-AI clean-room contests.")
                        .arg(pIdx + 1)
                        .arg(pg.title, pn.label, pn.scene3d.aiProvenanceTag)
                });
            }
        }
    }

    for (const AssistJob &job : document.assistJobs) {
        if (job.state == AssistJobState::Accepted) {
            ++cert.acceptedAiJobs;
            cert.findings.append(ComplianceFinding{
                true,
                QStringLiteral("AI_ASSIST_ACCEPTED"),
                QStringLiteral("Accepted cloud AI revision '%1' (%2) disqualifies clean-room human-authored status.")
                    .arg(job.name, job.id)
            });
        } else if (job.state != AssistJobState::Draft
                   && job.state != AssistJobState::Rejected
                   && job.state != AssistJobState::Cancelled
                   && job.state != AssistJobState::Refunded
                   && job.state != AssistJobState::Reverted) {
            cert.findings.append(ComplianceFinding{
                false,
                QStringLiteral("AI_ASSIST_PENDING_JOB"),
                QStringLiteral("Pending/unaccepted assist job '%1' is present in queue (%2).")
                    .arg(job.name, assistJobStateName(job.state))
            });
        }
    }

    for (const MaterialCard &mat : document.materials) {
        if (mat.source.contains(QLatin1String("ai_generated"), Qt::CaseInsensitive)
            || mat.name.contains(QLatin1String("ai_generated"), Qt::CaseInsensitive)) {
            ++cert.nonCleanAssets;
            cert.findings.append(ComplianceFinding{
                true,
                QStringLiteral("NON_CLEAN_ASSET"),
                QStringLiteral("Material '%1' is tagged as non-clean-room origin.").arg(mat.name)
            });
        }
    }

    if (platform == TargetPlatform::WebtoonCanvas && document.readingDirection != ReadingDirection::VerticalScroll) {
        cert.findings.append(ComplianceFinding{
            false,
            QStringLiteral("WEBTOON_READING_DIR_MISMATCH"),
            QStringLiteral("Reading direction is '%1'; set Vertical Scroll or use Webtoon Strip Slicer (800px) for WEBTOON Canvas.")
                .arg(readingDirectionName(document.readingDirection))
        });
    } else if (platform == TargetPlatform::ShonenJumpPlus && document.readingDirection != ReadingDirection::Rtl) {
        cert.findings.append(ComplianceFinding{
            false,
            QStringLiteral("JUMP_RTL_ADVISORY"),
            QStringLiteral("Shonen Jump+ Japanese print layout conventionally expects Right-to-Left (RTL) page order.")
        });
    }

    bool anyBlocking = false;
    for (const ComplianceFinding &f : cert.findings) {
        if (f.blocking) {
            anyBlocking = true;
            break;
        }
    }
    cert.passed = !anyBlocking;
    return cert;
}

bool CompliancePreflight::exportCertificateJson(
    const CleanRoomCertificate &cert,
    const QString &filePath,
    QString *errorOut)
{
    return writeTextFile(filePath, cert.toJson(), errorOut);
}

bool CompliancePreflight::exportCertificateMarkdown(
    const CleanRoomCertificate &cert,
    const QString &filePath,
    QString *errorOut)
{
    return writeTextFile(filePath, cert.toMarkdown(), errorOut);
}
