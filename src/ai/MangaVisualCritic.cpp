#include "MangaVisualCritic.h"
#include "LocalHttpClient.h"
#include "MangaWorldEngine.h"
#include "../app/PageRenderer.h"
#include "../app/Panel3DManager.h"
#include "../render3d/WicImageCodec.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cmath>

namespace CrowAi
{
namespace
{

double rectOverlapFraction(const QRectF &a, const QRectF &b)
{
    const QRectF inter = a.intersected(b);
    if (inter.isEmpty()) return 0.0;
    const double minArea = std::max(1e-9, std::min(a.width() * a.height(), b.width() * b.height()));
    return (inter.width() * inter.height()) / minArea;
}

QString probeLocalVisionModel()
{
    const HttpResponse r = LocalHttpClient::get(QStringLiteral("http://127.0.0.1:11434/api/tags"), 250);
    if (!r.ok) return {};
    const QJsonArray models = QJsonDocument::fromJson(r.body).object().value(QStringLiteral("models")).toArray();
    for (const QJsonValue &v : models) {
        const QString name = v.toObject().value(QStringLiteral("name")).toString();
        const QString low = name.toLower();
        if (low.contains(QLatin1String("vl")) || low.contains(QLatin1String("llava"))
            || low.contains(QLatin1String("gemma3")) || low.contains(QLatin1String("minicpm"))) {
            return name;
        }
    }
    return {};
}

QImage renderPageForCritic(const PageNode &page, Panel3DManager *mgr)
{
    QImage img(640, 916, QImage::Format_RGBA8888);
    img.fill(Qt::white);
    QPainter p(&img);
    StudioViewState vs;
    vs.showBleed = false;
    vs.showSafe = false;
    vs.showHeading = false;
    vs.showRulers = false;
    vs.showGuides = false;
    vs.showCastLabels = false;
    PageRenderOptions opts;
    opts.view = &vs;
    opts.panel3DManager = mgr;
    opts.forExport = true;
    opts.burnText = true;
    opts.showGuidesAndMeta = false;
    PageRenderer::renderPage(p, page, QRectF(0, 0, img.width(), img.height()), opts);
    p.end();
    return img;
}

} // namespace

PageCritiqueReport MangaVisualCritic::critiqueRenderedPage(
    const PageNode &page,
    const QImage &renderedPageImg,
    const WorldStateGraph *ws)
{
    (void)ws;
    PageCritiqueReport rep;
    rep.backendName = QStringLiteral("Offline CV Art Critic");
    if (renderedPageImg.isNull() || page.panels.isEmpty()) {
        rep.overallScore = 0;
        rep.passed = false;
        rep.summary = QStringLiteral("No rendered image or panels to inspect.");
        return rep;
    }

    const QImage src = renderedPageImg.convertToFormat(QImage::Format_RGBA8888);
    const int pw = src.width();
    const int ph = src.height();
    int totalScore = 0;
    QString lastCam;
    int sameCamStreak = 0;

    for (int i = 0; i < page.panels.size(); ++i) {
        const PanelNode &pn = page.panels[i];
        PanelCritique pc;
        pc.panelIndex = i;
        pc.score = 100;

        const QRect crop = QRectF(
            pn.normalizedRect.left() * pw,
            pn.normalizedRect.top() * ph,
            pn.normalizedRect.width() * pw,
            pn.normalizedRect.height() * ph).toAlignedRect().adjusted(3, 3, -3, -3).intersected(src.rect());

        if (crop.width() >= 12 && crop.height() >= 12) {
            int darkPx = 0;
            int totalPx = 0;
            int topMidDark = 0;
            int topMidTotal = 0;
            const int topEnd = crop.top() + std::max(2, crop.height() / 22);
            const int midL = crop.left() + static_cast<int>(crop.width() * 0.30);
            const int midR = crop.left() + static_cast<int>(crop.width() * 0.70);

            for (int y = crop.top(); y <= crop.bottom(); y += 2) {
                const uchar *row = src.constScanLine(y);
                for (int x = crop.left(); x <= crop.right(); x += 2) {
                    const int lum = (row[x * 4 + 0] * 299 + row[x * 4 + 1] * 587 + row[x * 4 + 2] * 114) / 1000;
                    ++totalPx;
                    if (lum < 130) ++darkPx;
                    if (y >= crop.top() + 2 && y <= topEnd && x >= midL && x <= midR) {
                        ++topMidTotal;
                        if (lum < 110) ++topMidDark;
                    }
                }
            }
            pc.inkRatio = static_cast<double>(darkPx) / std::max(1, totalPx);
            pc.topBorderDensity = static_cast<double>(topMidDark) / std::max(1, topMidTotal);

            if (pc.inkRatio < 0.03) {
                pc.score -= 25;
                pc.issues.append(QStringLiteral("Panel %1 looks nearly empty (ink=%2%).").arg(i + 1).arg(qRound(pc.inkRatio * 100.0)));
                pc.suggestedDirectives.append(QStringLiteral("pull back"));
            } else if (pc.inkRatio > 0.78) {
                pc.score -= 20;
                pc.issues.append(QStringLiteral("Panel %1 has crushed blacks (ink=%2%).").arg(i + 1).arg(qRound(pc.inkRatio * 100.0)));
                pc.suggestedDirectives.append(QStringLiteral("lower beta-nuri"));
            }
            if (pc.topBorderDensity > 0.34 && pn.scene3d.enabled && pn.scene3d.camera.distance < 1.35) {
                pc.score -= 20;
                pc.issues.append(QStringLiteral("Panel %1 top framing tightly clips subject head.").arg(i + 1));
                pc.suggestedDirectives.append(QStringLiteral("pull back"));
            }
        }

        /* Balloon overlap & center-face occlusion checks */
        const QRectF faceZone(
            pn.normalizedRect.left() + pn.normalizedRect.width() * 0.32,
            pn.normalizedRect.top() + pn.normalizedRect.height() * 0.14,
            pn.normalizedRect.width() * 0.36,
            pn.normalizedRect.height() * 0.38);

        for (int a = 0; a < pn.balloons.size(); ++a) {
            const double centerOcc = rectOverlapFraction(pn.balloons[a].normalizedRect, faceZone);
            if (centerOcc > 0.35) {
                pc.balloonOverlapInk = std::max(pc.balloonOverlapInk, centerOcc);
                pc.score -= 15;
                pc.issues.append(QStringLiteral("Panel %1 balloon %2 overlaps center face zone.").arg(i + 1).arg(a + 1));
                pc.suggestedDirectives.append(QStringLiteral("move balloon to margin"));
            }
            for (int b = a + 1; b < pn.balloons.size(); ++b) {
                const double ov = rectOverlapFraction(pn.balloons[a].normalizedRect, pn.balloons[b].normalizedRect);
                if (ov > 0.20) {
                    pc.balloonOverlapInk = std::max(pc.balloonOverlapInk, ov);
                    pc.score -= 15;
                    pc.issues.append(QStringLiteral("Panel %1 balloons %2 & %3 overlap.").arg(i + 1).arg(a + 1).arg(b + 1));
                    pc.suggestedDirectives.append(QStringLiteral("separate balloons"));
                }
            }
        }

        /* Camera framing variety check */
        if (pn.scene3d.enabled) {
            if (!lastCam.isEmpty() && pn.scene3d.camera.preset == lastCam) {
                ++sameCamStreak;
                if (sameCamStreak >= 2) {
                    pc.score -= 10;
                    pc.issues.append(QStringLiteral("Panel %1 repeats camera preset '%2' 3x consecutively.").arg(i + 1).arg(lastCam));
                    pc.suggestedDirectives.append(QStringLiteral("vary camera"));
                }
            } else {
                sameCamStreak = 0;
            }
            lastCam = pn.scene3d.camera.preset;
        }

        pc.score = std::clamp(pc.score, 0, 100);
        totalScore += pc.score;
        rep.panels.append(pc);
    }

    rep.overallScore = std::clamp(totalScore / std::max(1, static_cast<int>(page.panels.size())), 0, 100);

    /* Optional Layer 2: Real Local Multimodal VLM critique via Ollama */
    const QString vlmModel = probeLocalVisionModel();
    if (!vlmModel.isEmpty()) {
        QByteArray pngBytes;
        if (Render3D::WicImageCodec::encodePng(src.scaled(512, 732, Qt::KeepAspectRatio, Qt::SmoothTransformation), &pngBytes)) {
            const QJsonObject payload{
                {QStringLiteral("model"), vlmModel},
                {QStringLiteral("stream"), false},
                {QStringLiteral("messages"), QJsonArray{
                    QJsonObject{
                        {QStringLiteral("role"), QStringLiteral("user")},
                        {QStringLiteral("content"), QStringLiteral("Act as a senior manga editor. In 2 concise lines critique panel framing, readability, and contrast.")},
                        {QStringLiteral("images"), QJsonArray{QString::fromLatin1(pngBytes.toBase64())}}
                    }
                }}
            };
            const HttpResponse vr = LocalHttpClient::postJson(QStringLiteral("http://127.0.0.1:11434/api/chat"), payload, 15000);
            if (vr.ok) {
                const QString msg = QJsonDocument::fromJson(vr.body).object()
                    .value(QStringLiteral("message")).toObject()
                    .value(QStringLiteral("content")).toString().trimmed();
                if (!msg.isEmpty()) {
                    rep.usedVisionLlm = true;
                    rep.backendName = QStringLiteral("CV Critic + Ollama VLM (%1)").arg(vlmModel);
                    rep.summary = msg;
                }
            }
        }
    }

    int minPanelScore = 100;
    for (const auto &pc : rep.panels) {
        minPanelScore = std::min(minPanelScore, pc.score);
    }
    rep.passed = (rep.overallScore >= 85 && minPanelScore >= 80);
    if (rep.summary.isEmpty()) {
        int issueCnt = 0;
        for (const auto &pc : rep.panels) issueCnt += static_cast<int>(pc.issues.size());
        rep.summary = QStringLiteral("Score %1/100 (%2) — %3 issue(s) across %4 panels [%5].")
            .arg(rep.overallScore)
            .arg(rep.passed ? QStringLiteral("PASS") : QStringLiteral("NEEDS REFINE"))
            .arg(issueCnt)
            .arg(page.panels.size())
            .arg(rep.backendName);
    }
    return rep;
}

VisualRefineResult MangaVisualCritic::critiqueAndRefinePage(
    PageNode &page,
    WorldStateGraph *ws,
    Panel3DManager *mgr,
    int maxIterations)
{
    VisualRefineResult res;
    const QImage initImg = renderPageForCritic(page, mgr);
    PageCritiqueReport rep = critiqueRenderedPage(page, initImg, ws);
    res.scoreBefore = rep.overallScore;

    const int maxIt = std::clamp(maxIterations, 1, 4);
    for (int it = 0; it < maxIt && !rep.passed; ++it) {
        ++res.iterationsRun;
        int iterFixes = 0;

        for (const PanelCritique &pc : rep.panels) {
            if (pc.panelIndex < 0 || pc.panelIndex >= page.panels.size()) continue;
            PanelNode &pn = page.panels[pc.panelIndex];

            QStringList seenDirs;
            for (const QString &dir : pc.suggestedDirectives) {
                if (seenDirs.contains(dir)) continue;
                seenDirs.append(dir);
                if (dir == QLatin1String("pull back") && pn.scene3d.enabled) {
                    pn.scene3d.camera.distance = std::clamp(pn.scene3d.camera.distance * 1.35, 1.50, 3.80);
                    ++iterFixes;
                } else if (dir == QLatin1String("lower beta-nuri") && pn.scene3d.enabled) {
                    pn.scene3d.lt.betaNuriThreshold = std::max(0.08, pn.scene3d.lt.betaNuriThreshold - 0.06);
                    ++iterFixes;
                } else if (dir == QLatin1String("vary camera") && pn.scene3d.enabled) {
                    const QString curP = pn.scene3d.camera.preset;
                    QString nextP = (pc.panelIndex % 2 == 0) ? QStringLiteral("Bust") : QStringLiteral("Three-Quarter");
                    if (nextP == curP) {
                        nextP = (curP == QLatin1String("Close-Up")) ? QStringLiteral("Wide Establishing") : QStringLiteral("Close-Up");
                    }
                    pn.scene3d.camera.preset = nextP;
                    pn.scene3d.camera.distance = (nextP == QLatin1String("Close-Up")) ? 1.25 : ((nextP == QLatin1String("Bust")) ? 1.80 : 2.75);
                    ++iterFixes;
                } else if (dir == QLatin1String("move balloon to margin") || dir == QLatin1String("separate balloons")) {
                    for (int bi = 0; bi < pn.balloons.size(); ++bi) {
                        const double bw = std::min(pn.balloons[bi].normalizedRect.width(), pn.normalizedRect.width() * 0.16);
                        const double bh = std::min(pn.balloons[bi].normalizedRect.height(), pn.normalizedRect.height() * 0.42);
                        const bool right = (bi % 2 == 0);
                        const int rowIdx = bi / 2;
                        const double nx = right
                            ? (pn.normalizedRect.right() - pn.normalizedRect.width() * 0.03 - bw)
                            : (pn.normalizedRect.left() + pn.normalizedRect.width() * 0.03);
                        const double ny = std::min(
                            pn.normalizedRect.bottom() - bh - 0.01,
                            pn.normalizedRect.top() + pn.normalizedRect.height() * 0.06 + rowIdx * (bh + 0.015));
                        pn.balloons[bi].normalizedRect = QRectF(nx, ny, bw, bh);
                    }
                    ++iterFixes;
                }
            }
        }
        res.fixesApplied += iterFixes;
        if (iterFixes == 0) break;

        const QImage refinedImg = renderPageForCritic(page, mgr);
        rep = critiqueRenderedPage(page, refinedImg, ws);
    }

    res.scoreAfter = rep.overallScore;
    res.finalReport = rep;
    return res;
}

} // namespace CrowAi
