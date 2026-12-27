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

bool isTextOnlyAiTask(const QString &taskType, const QString &name)
{
    const QString combined = (taskType + QLatin1Char(' ') + name).toLower();
    if (combined.contains(QLatin1String("image"))
        || combined.contains(QLatin1String("diffusion"))
        || combined.contains(QLatin1String("colorize"))
        || combined.contains(QLatin1String("upscale"))
        || combined.contains(QLatin1String("prop_to_3d"))
        || combined.contains(QLatin1String("glb"))
        || combined.contains(QLatin1String("finish"))) {
        return false;
    }
    return combined.contains(QLatin1String("text"))
        || combined.contains(QLatin1String("story"))
        || combined.contains(QLatin1String("script"))
        || combined.contains(QLatin1String("beat"))
        || combined.contains(QLatin1String("dialogue"))
        || combined.contains(QLatin1String("reasoning"));
}

QString computeDocumentHash(const ProjectDocument &doc)
{
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(doc.title.toUtf8());
    hash.addData(doc.lane.toUtf8());
    hash.addData(readingDirectionName(doc.readingDirection).toUtf8());
    for (const MaterialCard &mat : doc.materials) {
        hash.addData(mat.id.toUtf8());
        hash.addData(mat.name.toUtf8());
        hash.addData(mat.source.toUtf8());
    }
    for (const MaterialAsset &ma : doc.materialAssets) {
        hash.addData(ma.id.toUtf8());
        hash.addData(ma.filePath.toUtf8());
    }
    for (const PageNode &pg : doc.pages) {
        hash.addData(pg.id.toUtf8());
        hash.addData(pg.title.toUtf8());
        for (const LayerNode &ly : pg.layers) {
            hash.addData(ly.id.toUtf8());
            hash.addData(ly.aiProvenanceTag.toUtf8());
            hash.addData(ly.visible ? "1" : "0");
        }
        for (const PanelNode &pn : pg.panels) {
            hash.addData(pn.id.toUtf8());
            hash.addData(QByteArray::number(pn.strokes.size()));
            hash.addData(QByteArray::number(pn.balloons.size()));
            hash.addData(QByteArray::number(pn.objects.size()));
            if (pn.scene3d.enabled) {
                hash.addData("3d");
                hash.addData(pn.scene3d.bakedSceneHash.toUtf8());
                hash.addData(pn.scene3d.aiProvenanceTag.toUtf8());
                for (const Panel3DCharacter &ch : pn.scene3d.characters) {
                    hash.addData(ch.vrmFilePath.toUtf8());
                    hash.addData(ch.posePreset.toUtf8());
                }
            }
        }
    }
    for (const AssistJob &job : doc.assistJobs) {
        hash.addData(job.id.toUtf8());
        hash.addData(job.taskType.toUtf8());
        hash.addData(assistJobStateName(job.state).toUtf8());
    }
    return QString::fromLatin1(hash.result().toHex());
}

QString computeCertificateSignature(const CleanRoomCertificate &cert)
{
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData("crow-cleanroom-cert/1|");
    hash.addData(cert.passed ? "PASS|" : "FAIL|");
    hash.addData(cert.platformName.toUtf8()); hash.addData("|");
    hash.addData(cert.projectTitle.toUtf8()); hash.addData("|");
    hash.addData(cert.generatedAtIso.toUtf8()); hash.addData("|");
    hash.addData(QByteArray::number(cert.totalPages)); hash.addData("|");
    hash.addData(QByteArray::number(cert.totalPanels)); hash.addData("|");
    hash.addData(QByteArray::number(cert.panelsWith3DStage)); hash.addData("|");
    hash.addData(QByteArray::number(cert.acceptedAiJobs)); hash.addData("|");
    hash.addData(QByteArray::number(cert.artAiItems)); hash.addData("|");
    hash.addData(QByteArray::number(cert.textAiItems)); hash.addData("|");
    hash.addData(QByteArray::number(cert.nonCleanAssets)); hash.addData("|");
    hash.addData(cert.kdpDisclosureCategory.toUtf8()); hash.addData("|");
    hash.addData(cert.steamDisclosureText.toUtf8()); hash.addData("|");
    hash.addData(QByteArray::number(cert.disclosureChecklist.size())); hash.addData("|");
    for (const QString &item : cert.disclosureChecklist) {
        hash.addData(item.toUtf8()); hash.addData("|");
    }
    hash.addData(QByteArray::number(cert.findings.size())); hash.addData("|");
    for (const ComplianceFinding &f : cert.findings) {
        hash.addData(f.blocking ? "1|" : "0|");
        hash.addData(f.code.toUtf8()); hash.addData("|");
        hash.addData(f.message.toUtf8()); hash.addData("|");
    }
    hash.addData(cert.documentSha256.toUtf8());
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
    QJsonArray checklistArr;
    for (const QString &item : disclosureChecklist) {
        checklistArr.append(item);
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
        {QStringLiteral("artAiItems"), artAiItems},
        {QStringLiteral("textAiItems"), textAiItems},
        {QStringLiteral("nonCleanAssets"), nonCleanAssets},
        {QStringLiteral("kdpDisclosureCategory"), kdpDisclosureCategory},
        {QStringLiteral("steamDisclosureText"), steamDisclosureText},
        {QStringLiteral("disclosureChecklist"), checklistArr},
        {QStringLiteral("documentSha256"), documentSha256},
        {QStringLiteral("certificateSha256"), certificateSha256},
        {QStringLiteral("findings"), findingsArr}
    };
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented));
}

QString CleanRoomCertificate::toMarkdown() const
{
    QString md;
    md += QStringLiteral("# Crow Studio §37 Compliance & Clean-Room Certificate\n\n");
    md += QStringLiteral("- **Status:** %1\n").arg(passed ? QStringLiteral("PASS (Verified)") : QStringLiteral("FAIL (Blocking Issues Found)"));
    md += QStringLiteral("- **Platform Target:** %1\n").arg(platformName);
    md += QStringLiteral("- **Project Title:** %1\n").arg(projectTitle);
    md += QStringLiteral("- **Generated At:** %1\n").arg(generatedAtIso);
    md += QStringLiteral("- **Engine:** %1\n").arg(engineVersion);
    md += QStringLiteral("- **KDP Category:** %1\n").arg(kdpDisclosureCategory);
    md += QStringLiteral("- **Document SHA-256:** `%1`\n").arg(documentSha256);
    md += QStringLiteral("- **Certificate Signature SHA-256:** `%1`\n\n").arg(certificateSha256);
    md += QStringLiteral("## Telemetry Summary\n\n");
    md += QStringLiteral("| Metric | Value |\n| --- | --- |\n");
    md += QStringLiteral("| Pages | %1 |\n").arg(totalPages);
    md += QStringLiteral("| Panels | %1 |\n").arg(totalPanels);
    md += QStringLiteral("| Panels Using Local 3D/LT Stage | %1 |\n").arg(panelsWith3DStage);
    md += QStringLiteral("| Generative Art-AI Items | %1 |\n").arg(artAiItems);
    md += QStringLiteral("| Text-AI / Script-Assist Items | %1 |\n").arg(textAiItems);
    md += QStringLiteral("| Accepted Assist Jobs | %1 |\n").arg(acceptedAiJobs);
    md += QStringLiteral("| Non-Clean Art Assets | %1 |\n\n").arg(nonCleanAssets);
    if (!disclosureChecklist.isEmpty()) {
        md += QStringLiteral("## Platform Disclosure Checklist\n\n");
        for (const QString &item : disclosureChecklist) {
            md += QStringLiteral("- [ ] %1\n").arg(item);
        }
        md += QStringLiteral("\n");
    }
    md += QStringLiteral("## Findings\n\n");
    if (findings.isEmpty()) {
        md += QStringLiteral("No blocking issues or advisories found. 100% human-authored + deterministic local 3D/HLSL pipeline.\n");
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
    case TargetPlatform::WebtoonContest: return QStringLiteral("WEBTOON Contest (Strict No-AI)");
    case TargetPlatform::Tapas:          return QStringLiteral("Tapas (Strict No-AI Art)");
    case TargetPlatform::ShonenJumpPlus: return QStringLiteral("Shonen Jump+ / Manga Plus");
    case TargetPlatform::KindleKdp:      return QStringLiteral("Amazon Kindle / KDP");
    case TargetPlatform::Steam:          return QStringLiteral("Steam Store (Visual Novel / Comic)");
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

    const bool strictNoAiArt = (platform == TargetPlatform::WebtoonCanvas
        || platform == TargetPlatform::WebtoonContest
        || platform == TargetPlatform::Tapas
        || platform == TargetPlatform::ShonenJumpPlus);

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
        for (const LayerNode &ly : pg.layers) {
            const QString tag = ly.aiProvenanceTag.trimmed();
            if (!tag.isEmpty() && !tag.startsWith(QLatin1String("clean_"), Qt::CaseInsensitive)) {
                ++cert.artAiItems;
                ++cert.nonCleanAssets;
                cert.findings.append(ComplianceFinding{
                    strictNoAiArt,
                    QStringLiteral("AI_LAYER_PROVENANCE"),
                    QStringLiteral("Page %1 (%2) layer '%3' carries generative art-AI provenance (%4)%5.")
                        .arg(pIdx + 1).arg(pg.title, ly.name, tag,
                             ly.visible ? QString() : QStringLiteral(" [hidden]"))
                });
            }
        }
        for (const PanelNode &pn : pg.panels) {
            if (pn.scene3d.enabled) {
                ++cert.panelsWith3DStage;
                for (const Panel3DCharacter &ch : pn.scene3d.characters) {
                    if (ch.vrmFilePath.contains(QLatin1String("ai_generated"), Qt::CaseInsensitive)
                        || ch.vrmFilePath.contains(QLatin1String("ai_prop"), Qt::CaseInsensitive)) {
                        ++cert.artAiItems;
                        ++cert.nonCleanAssets;
                        cert.findings.append(ComplianceFinding{
                            strictNoAiArt,
                            QStringLiteral("AI_3D_PROP_PROVENANCE"),
                            QStringLiteral("Page %1 panel '%2' uses AI-generated 3D asset '%3'.")
                                .arg(pIdx + 1).arg(pn.label, ch.displayName)
                        });
                    }
                }
            }
            const QString panelTag = pn.scene3d.aiProvenanceTag.trimmed();
            if (!panelTag.isEmpty() && !panelTag.startsWith(QLatin1String("clean_"), Qt::CaseInsensitive)) {
                ++cert.artAiItems;
                ++cert.nonCleanAssets;
                cert.findings.append(ComplianceFinding{
                    strictNoAiArt,
                    QStringLiteral("AI_PANEL_FINISH"),
                    QStringLiteral("Page %1 (%2) panel '%3' contains generative art-AI finish (%4); disclose under KDP/Steam or revert to Live 3D for Tapas/WEBTOON Contests.")
                        .arg(pIdx + 1).arg(pg.title, pn.label, panelTag)
                });
            }
        }
    }

    /* Audit AssistJobs: ONLY Accepted jobs affect provenance!
     * Rejected, Cancelled, Refunded, Reverted, FailedTerminal, FailedRetryable jobs are NEVER non-clean! */
    for (const AssistJob &job : document.assistJobs) {
        if (job.state == AssistJobState::Accepted) {
            ++cert.acceptedAiJobs;
            const bool textOnly = isTextOnlyAiTask(job.taskType, job.name);
            if (textOnly) {
                ++cert.textAiItems;
                cert.findings.append(ComplianceFinding{
                    false, // Text-AI brainstorming/beat proposals are disclosed as AI-Assisted, never blocking art-only rules
                    QStringLiteral("AI_TEXT_ASSIST_ACCEPTED"),
                    QStringLiteral("Accepted text-AI assist job '%1' (%2); classify as AI-Assisted text on KDP if text was edited from proposals.")
                        .arg(job.name, job.id)
                });
            } else {
                ++cert.artAiItems;
                cert.findings.append(ComplianceFinding{
                    strictNoAiArt,
                    QStringLiteral("AI_ART_ASSIST_ACCEPTED"),
                    QStringLiteral("Accepted generative art-AI job '%1' (%2) disqualifies strict No-AI art contests (Tapas / WEBTOON Contest).")
                        .arg(job.name, job.id)
                });
            }
        } else if (job.state == AssistJobState::Offered
                   || job.state == AssistJobState::Running
                   || job.state == AssistJobState::Dispatched
                   || job.state == AssistJobState::ReconcilePending) {
            cert.findings.append(ComplianceFinding{
                false,
                QStringLiteral("AI_ASSIST_IN_FLIGHT"),
                QStringLiteral("Uncommitted assist job '%1' is still %2 (not merged into artwork).")
                    .arg(job.name, assistJobStateName(job.state))
            });
        }
    }

    for (const MaterialCard &mat : document.materials) {
        if (mat.source.contains(QLatin1String("ai_generated"), Qt::CaseInsensitive)
            || mat.name.contains(QLatin1String("ai_generated"), Qt::CaseInsensitive)) {
            ++cert.artAiItems;
            ++cert.nonCleanAssets;
            cert.findings.append(ComplianceFinding{
                strictNoAiArt,
                QStringLiteral("NON_CLEAN_ASSET"),
                QStringLiteral("Material '%1' is tagged as generative AI origin.").arg(mat.name)
            });
        }
    }

    /* Classify KDP & Steam disclosure strings */
    if (cert.artAiItems > 0) {
        cert.kdpDisclosureCategory = QStringLiteral("AI-Generated");
        cert.steamDisclosureText = QStringLiteral(
            "Pre-Generated AI Content: %1 panel/layer/asset item(s) used generative AI assistance; disclose in Steam Store AI Content Survey.")
            .arg(cert.artAiItems);
    } else if (cert.textAiItems > 0) {
        cert.kdpDisclosureCategory = QStringLiteral("AI-Assisted");
        cert.steamDisclosureText = QStringLiteral(
            "No Pre-Generated AI Artwork; %1 text-AI script/beat brainstorming job(s) accepted (human-authored artwork & 3D LT rendering).")
            .arg(cert.textAiItems);
    } else {
        cert.kdpDisclosureCategory = QStringLiteral("None (100% Human-Authored)");
        cert.steamDisclosureText = QStringLiteral(
            "No Generative AI Content: 100% human-authored artwork and deterministic local 3D/HLSL rendering.");
    }

    /* Structured platform disclosure checklist */
    if (platform == TargetPlatform::KindleKdp) {
        cert.disclosureChecklist.append(QStringLiteral("Amazon KDP AI Content Declaration: select '%1'.").arg(cert.kdpDisclosureCategory));
        if (cert.artAiItems > 0) {
            cert.disclosureChecklist.append(QStringLiteral("KDP Images Field: disclose 'AI-Generated' for %1 generated art element(s).").arg(cert.artAiItems));
        } else {
            cert.disclosureChecklist.append(QStringLiteral("KDP Images Field: select 'None' (0 generative art elements)."));
        }
        if (cert.textAiItems > 0) {
            cert.disclosureChecklist.append(QStringLiteral("KDP Text Field: select 'AI-Assisted' (%1 accepted story/script assist job(s)).").arg(cert.textAiItems));
        } else {
            cert.disclosureChecklist.append(QStringLiteral("KDP Text Field: select 'None'."));
        }
    } else if (platform == TargetPlatform::Steam) {
        cert.disclosureChecklist.append(QStringLiteral("Steam Store AI Survey: %1").arg(cert.steamDisclosureText));
        cert.disclosureChecklist.append(QStringLiteral("Live-Generated AI in Runtime: None (all shipped pages are static pre-rendered images)."));
    } else if (platform == TargetPlatform::Tapas || platform == TargetPlatform::WebtoonContest) {
        cert.disclosureChecklist.append(cert.artAiItems == 0
            ? QStringLiteral("Verified 0 generative art-AI layers/panels/props — eligible for %1.").arg(cert.platformName)
            : QStringLiteral("BLOCKED: Remove or revert %1 generative art-AI item(s) before submitting to %2.")
                  .arg(cert.artAiItems).arg(cert.platformName));
    }

    if ((platform == TargetPlatform::WebtoonCanvas || platform == TargetPlatform::WebtoonContest)
        && document.readingDirection != ReadingDirection::VerticalScroll) {
        cert.findings.append(ComplianceFinding{
            false,
            QStringLiteral("WEBTOON_READING_DIR_MISMATCH"),
            QStringLiteral("Reading direction is '%1'; set Vertical Scroll or use Webtoon Strip Slicer (800px) for %2.")
                .arg(readingDirectionName(document.readingDirection), cert.platformName)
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
    cert.certificateSha256 = computeCertificateSignature(cert);
    return cert;
}

bool CompliancePreflight::verifyCertificate(
    const QString &certificateJsonText,
    const ProjectDocument &document,
    QString *reasonOut)
{
    const QJsonDocument jdoc = QJsonDocument::fromJson(certificateJsonText.toUtf8());
    if (!jdoc.isObject()) {
        if (reasonOut) *reasonOut = QStringLiteral("Invalid certificate JSON.");
        return false;
    }
    const QJsonObject root = jdoc.object();
    const QString schema = root.value(QStringLiteral("schema")).toString();
    if (schema != QLatin1String("crow-cleanroom-cert/1") && schema != QLatin1String("crow-cleanroom-cert/2")) {
        if (reasonOut) *reasonOut = QStringLiteral("Unsupported certificate schema: %1").arg(schema);
        return false;
    }

    const QString expectedDocHash = computeDocumentHash(document);
    const QString claimedDocHash = root.value(QStringLiteral("documentSha256")).toString();
    if (claimedDocHash != expectedDocHash) {
        if (reasonOut) *reasonOut = QStringLiteral("Document SHA-256 mismatch (project was modified after certificate generation).");
        return false;
    }

    CleanRoomCertificate parsed;
    parsed.passed = root.value(QStringLiteral("passed")).toBool(false);
    parsed.platformName = root.value(QStringLiteral("platform")).toString();
    parsed.projectTitle = root.value(QStringLiteral("projectTitle")).toString();
    parsed.generatedAtIso = root.value(QStringLiteral("generatedAtIso")).toString();
    parsed.totalPages = root.value(QStringLiteral("totalPages")).toInt(0);
    parsed.totalPanels = root.value(QStringLiteral("totalPanels")).toInt(0);
    parsed.panelsWith3DStage = root.value(QStringLiteral("panelsWith3DStage")).toInt(0);
    parsed.acceptedAiJobs = root.value(QStringLiteral("acceptedAiJobs")).toInt(0);
    parsed.artAiItems = root.value(QStringLiteral("artAiItems")).toInt(0);
    parsed.textAiItems = root.value(QStringLiteral("textAiItems")).toInt(0);
    parsed.nonCleanAssets = root.value(QStringLiteral("nonCleanAssets")).toInt(0);
    parsed.kdpDisclosureCategory = root.value(QStringLiteral("kdpDisclosureCategory")).toString();
    parsed.steamDisclosureText = root.value(QStringLiteral("steamDisclosureText")).toString();
    const QJsonArray checklistArr = root.value(QStringLiteral("disclosureChecklist")).toArray();
    for (const QJsonValue &v : checklistArr) {
        parsed.disclosureChecklist.append(v.toString());
    }
    const QJsonArray findingsArr = root.value(QStringLiteral("findings")).toArray();
    for (const QJsonValue &v : findingsArr) {
        const QJsonObject fo = v.toObject();
        parsed.findings.append(ComplianceFinding{
            fo.value(QStringLiteral("blocking")).toBool(false),
            fo.value(QStringLiteral("code")).toString(),
            fo.value(QStringLiteral("message")).toString()
        });
    }
    parsed.documentSha256 = claimedDocHash;

    const QString expectedSig = computeCertificateSignature(parsed);
    const QString claimedSig = root.value(QStringLiteral("certificateSha256")).toString();
    if (claimedSig.isEmpty() || claimedSig != expectedSig) {
        if (reasonOut) *reasonOut = QStringLiteral("Certificate signature SHA-256 mismatch (certificate JSON was tampered with).");
        return false;
    }
    if (reasonOut) *reasonOut = QStringLiteral("Certificate signature and document hash verified.");
    return true;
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
