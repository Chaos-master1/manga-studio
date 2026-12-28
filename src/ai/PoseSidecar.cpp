#include "PoseSidecar.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QTemporaryDir>

#include <algorithm>
#include <cmath>

namespace CrowAi
{
namespace {

bool readPoint(const QJsonValue &value, Keypoint2D &point, QString &errorOut, const QString &what)
{
    const QJsonArray arr = value.toArray();
    if (arr.size() < 2) {
        errorOut = QStringLiteral("Sidecar %1 point must be [x,y] or [x,y,score].").arg(what);
        return false;
    }
    const double x = arr.at(0).toDouble(qQNaN());
    const double y = arr.at(1).toDouble(qQNaN());
    const double s = arr.size() >= 3 ? arr.at(2).toDouble(qQNaN()) : 1.0;
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(s)) {
        errorOut = QStringLiteral("Sidecar %1 point contains a non-finite coordinate.").arg(what);
        return false;
    }
    point = Keypoint2D{static_cast<float>(std::clamp(x, 0.0, 1.0)),
                       static_cast<float>(std::clamp(y, 0.0, 1.0)),
                       static_cast<float>(std::clamp(s, 0.0, 1.0))};
    return true;
}

template <size_t N>
bool readPoints(const QJsonObject &json, const QString &key, std::array<Keypoint2D, N> &points,
                bool required, QString &errorOut)
{
    if (!json.contains(key)) {
        if (required) {
            errorOut = QStringLiteral("Pose sidecar JSON is missing required \"%1\" array.").arg(key);
            return false;
        }
        return true;
    }
    const QJsonArray arr = json.value(key).toArray();
    if (static_cast<size_t>(arr.size()) < N) {
        errorOut = QStringLiteral("Pose sidecar \"%1\" has %2 points, expected at least %3.")
                       .arg(key).arg(arr.size()).arg(static_cast<int>(N));
        return false;
    }
    for (size_t i = 0; i < N; ++i) {
        if (!readPoint(arr.at(static_cast<int>(i)), points[i], errorOut, key)) {
            return false;
        }
    }
    return true;
}

} // namespace

bool PoseSidecar::parseWholeBodyJson(const QJsonObject &json, WholeBody133Keypoints &out, QString &errorOut)
{
    out = WholeBody133Keypoints{};
    errorOut.clear();
    if (json.isEmpty()) {
        errorOut = QStringLiteral("Pose sidecar JSON is empty.");
        return false;
    }
    if (json.contains(QStringLiteral("error"))) {
        errorOut = QStringLiteral("Pose sidecar backend error: %1")
                       .arg(json.value(QStringLiteral("error")).toString(QStringLiteral("unknown error")));
        return false;
    }
    if (!readPoints(json, QStringLiteral("body"), out.body, true, errorOut)) {
        return false;
    }
    const bool hasLeft = json.contains(QStringLiteral("left_hand"));
    const bool hasRight = json.contains(QStringLiteral("right_hand"));
    if (hasLeft != hasRight) {
        errorOut = QStringLiteral("Pose sidecar JSON must provide both left_hand and right_hand, or neither.");
        return false;
    }
    if (hasLeft) {
        if (!readPoints(json, QStringLiteral("left_hand"), out.leftHand, true, errorOut)
            || !readPoints(json, QStringLiteral("right_hand"), out.rightHand, true, errorOut)) {
            return false;
        }
        out.hasHands = true;
    }
    if (json.contains(QStringLiteral("face"))) {
        if (!readPoints(json, QStringLiteral("face"), out.face, true, errorOut)) {
            return false;
        }
        out.hasFace = true;
    }
    return true;
}

bool PoseSidecar::runPoseSidecar(const QString &imagePath, const QString &scriptPath,
                                 WholeBody133Keypoints &out, QString &errorOut, int timeoutMs)
{
    out = WholeBody133Keypoints{};
    errorOut.clear();
    if (!QFileInfo::exists(imagePath)) {
        errorOut = QStringLiteral("Pose sidecar input image not found: %1").arg(imagePath);
        return false;
    }
    if (!QFileInfo::exists(scriptPath)) {
        errorOut = QStringLiteral("Pose sidecar bridge script not found: %1").arg(scriptPath);
        return false;
    }

    QTemporaryDir tempDir;
    if (!tempDir.isValid()) {
        errorOut = QStringLiteral("Could not create a temporary directory for the pose sidecar.");
        return false;
    }
    const QString jsonPath = tempDir.filePath(QStringLiteral("pose_sidecar_result.json"));
    const QStringList args{QStringLiteral("--image"), imagePath, QStringLiteral("--out"), jsonPath};

    struct Launcher
    {
        QString program;
        QStringList prefixArgs;
    };
    const Launcher launchers[] = {
        {QStringLiteral("python"), {}},
        {QStringLiteral("py"), {QStringLiteral("-3")}},
    };

    QString lastError;
    for (const Launcher &launcher : launchers) {
        QProcess process;
        QStringList fullArgs = launcher.prefixArgs;
        fullArgs += scriptPath;
        fullArgs += args;
        process.start(launcher.program, fullArgs);
        if (!process.waitForStarted(5000)) {
            lastError = QStringLiteral("Python launcher \"%1\" could not be started.").arg(launcher.program);
            continue;
        }
        if (!process.waitForFinished(timeoutMs)) {
            process.kill();
            process.waitForFinished(5000);
            errorOut = QStringLiteral("Pose sidecar timed out after %1 ms.").arg(timeoutMs);
            return false;
        }
        QFile resultFile(jsonPath);
        if (!resultFile.open(QIODevice::ReadOnly)) {
            lastError = QStringLiteral("Pose sidecar produced no result file (exit %1): %2")
                            .arg(process.exitCode())
                            .arg(QString::fromUtf8(process.readAllStandardError()).trimmed());
            continue;
        }
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(resultFile.readAll(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
            errorOut = QStringLiteral("Pose sidecar result is not valid JSON: %1").arg(parseError.errorString());
            return false;
        }
        return parseWholeBodyJson(doc.object(), out, errorOut);
    }
    errorOut = lastError.isEmpty() ? QStringLiteral("No working Python launcher found (python / py -3).") : lastError;
    return false;
}

} // namespace CrowAi
