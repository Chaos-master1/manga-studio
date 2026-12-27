#include "CrowProjectDb.h"

#include <SQLiteCpp/SQLiteCpp.h>

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSet>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <exception>

namespace
{

void ensureCrowSchema(SQLite::Database &db)
{
    db.exec("PRAGMA journal_mode=WAL;");
    db.exec("PRAGMA synchronous=NORMAL;");
    db.exec("PRAGMA foreign_keys=ON;");

    db.exec(
        "CREATE TABLE IF NOT EXISTS project_meta ("
        "key TEXT PRIMARY KEY, "
        "value TEXT NOT NULL);");
    db.exec(
        "CREATE TABLE IF NOT EXISTS pages ("
        "page_index INTEGER PRIMARY KEY, "
        "page_id TEXT NOT NULL, "
        "title TEXT NOT NULL, "
        "payload_json TEXT NOT NULL);");
    db.exec(
        "CREATE TABLE IF NOT EXISTS cast_members ("
        "cast_index INTEGER PRIMARY KEY, "
        "character_id TEXT NOT NULL, "
        "name TEXT NOT NULL, "
        "payload_json TEXT NOT NULL);");
    db.exec(
        "CREATE TABLE IF NOT EXISTS blobs_manifest ("
        "blob_name TEXT PRIMARY KEY, "
        "sha256 TEXT NOT NULL, "
        "byte_size INTEGER NOT NULL, "
        "mime_type TEXT NOT NULL, "
        "updated_at TEXT NOT NULL);");
    db.exec(
        "CREATE TABLE IF NOT EXISTS snapshots ("
        "snapshot_id TEXT PRIMARY KEY, "
        "created_at TEXT NOT NULL, "
        "payload_json TEXT NOT NULL);");
    db.exec(
        "CREATE TABLE IF NOT EXISTS assist_jobs ("
        "job_id TEXT PRIMARY KEY, "
        "state TEXT NOT NULL, "
        "idempotency_key TEXT NOT NULL, "
        "updated_at TEXT NOT NULL, "
        "job_json TEXT NOT NULL);");
}

void upsertMeta(SQLite::Database &db, const char *key, const QString &value)
{
    SQLite::Statement stmt(db, "INSERT OR REPLACE INTO project_meta(key, value) VALUES (?, ?);");
    stmt.bind(1, key);
    stmt.bind(2, value.toUtf8().constData());
    stmt.exec();
}

QString fileSha256Hex(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return QString();
    QCryptographicHash h(QCryptographicHash::Sha256);
    if (!h.addData(&f)) return QString();
    return QString::fromLatin1(h.result().toHex());
}

void collectDocBlobRefs(const ProjectDocument &doc, QStringList &rawPathsOut)
{
    QSet<QString> seen;
    for (const PageNode &pg : doc.pages) {
        for (const LayerNode &ly : pg.layers) {
            const QStringList lrefs = {ly.maskBlobId, ly.rasterImagePath};
            for (const QString &r : lrefs) {
                if (!r.trimmed().isEmpty() && !seen.contains(r)) {
                    seen.insert(r);
                    rawPathsOut.append(r);
                }
            }
        }
        for (const PanelNode &pn : pg.panels) {
            const QStringList refs = {
                pn.scene3d.bakedInkBlobPath,
                pn.scene3d.bakedToneBlobPath,
                pn.scene3d.bakedCompositeBlobPath
            };
            for (const QString &r : refs) {
                if (!r.trimmed().isEmpty() && !seen.contains(r)) {
                    seen.insert(r);
                    rawPathsOut.append(r);
                }
            }
        }
    }
}

void copyReferencedBlobsPortable(const ProjectDocument &doc, const QString &srcBlobsDir, const QString &destBlobsDir)
{
    QDir().mkpath(destBlobsDir);
    QStringList refs;
    collectDocBlobRefs(doc, refs);
    const bool hasSrcDir = !srcBlobsDir.trimmed().isEmpty();
    for (const QString &r : refs) {
        QStringList candidates;
        if (hasSrcDir) {
            candidates.append(QDir(srcBlobsDir).filePath(r));
        }
        candidates.append(r);
        if (hasSrcDir) {
            candidates.append(QDir(srcBlobsDir).filePath(QFileInfo(r).fileName()));
        }
        candidates.append(QDir(destBlobsDir).filePath(r));
        candidates.append(QDir(destBlobsDir).filePath(QFileInfo(r).fileName()));

        QString foundSrc;
        for (const QString &cand : candidates) {
            if (!cand.isEmpty() && QFileInfo::exists(cand) && QFileInfo(cand).isFile()) {
                foundSrc = QFileInfo(cand).absoluteFilePath();
                break;
            }
        }
        if (foundSrc.isEmpty()) continue;
        const QString destName = QFileInfo(r).fileName();
        const QString destPath = QDir(destBlobsDir).filePath(destName);
        if (QFileInfo(destPath).canonicalFilePath() == QFileInfo(foundSrc).canonicalFilePath()
            && !QFileInfo(destPath).canonicalFilePath().isEmpty()) {
            continue;
        }
        if (QFileInfo::exists(destPath) && fileSha256Hex(destPath) == fileSha256Hex(foundSrc)) {
            continue;
        }
        QFile in(foundSrc);
        if (!in.open(QIODevice::ReadOnly)) continue;
        QSaveFile out(destPath);
        if (out.open(QIODevice::WriteOnly)) {
            const QByteArray data = in.readAll();
            if (out.write(data) == data.size()) {
                out.commit();
            } else {
                out.cancelWriting();
            }
        }
    }
}


} // namespace

bool CrowProjectDb::saveProject(
    const QString &crowDbPath,
    const ProjectDocument &doc,
    int activePageIndex,
    int activePanelIndex,
    const QString &blobsRootDir,
    QString *errorOut)
{
    if (crowDbPath.trimmed().isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Crow database path cannot be empty.");
        }
        return false;
    }

    try {
        const QFileInfo fi(crowDbPath);
        const QString projectDir = fi.absolutePath();
        const QString destBlobsDir = QDir(projectDir).filePath(QStringLiteral("blobs"));
        QDir().mkpath(destBlobsDir);
        copyReferencedBlobsPortable(doc, blobsRootDir, destBlobsDir);

        SQLite::Database db(crowDbPath.toUtf8().toStdString(), SQLite::OPEN_READWRITE | SQLite::OPEN_CREATE);
        db.setBusyTimeout(5000);
        ensureCrowSchema(db);

        const QJsonObject docJson = serializeDocument(doc);
        const QByteArray compactDoc = QJsonDocument(docJson).toJson(QJsonDocument::Compact);
        const QString nowIso = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

        SQLite::Transaction tx(db);

        upsertMeta(db, "schema_version", QStringLiteral("2"));
        upsertMeta(db, "title", doc.title);
        upsertMeta(db, "active_page_index", QString::number(activePageIndex));
        upsertMeta(db, "active_panel_index", QString::number(activePanelIndex));
        upsertMeta(db, "saved_at", nowIso);
        upsertMeta(db, "blobs_root", QStringLiteral("blobs"));
        upsertMeta(db, "document_json", QString::fromUtf8(compactDoc));

        db.exec("DELETE FROM pages;");
        const QJsonArray pagesArr = docJson["pages"].toArray();
        SQLite::Statement pageStmt(db, "INSERT INTO pages(page_index, page_id, title, payload_json) VALUES (?, ?, ?, ?);");
        for (int i = 0; i < pagesArr.size(); ++i) {
            const QJsonObject po = pagesArr[i].toObject();
            const QByteArray payload = QJsonDocument(po).toJson(QJsonDocument::Compact);
            pageStmt.reset();
            pageStmt.bind(1, i);
            pageStmt.bind(2, po["id"].toString().toUtf8().constData());
            pageStmt.bind(3, po["title"].toString().toUtf8().constData());
            pageStmt.bind(4, payload.constData());
            pageStmt.exec();
        }

        db.exec("DELETE FROM cast_members;");
        const QJsonArray castArr = docJson["cast"].toArray();
        SQLite::Statement castStmt(db, "INSERT INTO cast_members(cast_index, character_id, name, payload_json) VALUES (?, ?, ?, ?);");
        for (int i = 0; i < castArr.size(); ++i) {
            const QJsonObject co = castArr[i].toObject();
            const QByteArray payload = QJsonDocument(co).toJson(QJsonDocument::Compact);
            castStmt.reset();
            castStmt.bind(1, i);
            castStmt.bind(2, co["id"].toString().toUtf8().constData());
            castStmt.bind(3, co["name"].toString().toUtf8().constData());
            castStmt.bind(4, payload.constData());
            castStmt.exec();
        }

        db.exec("DELETE FROM blobs_manifest;");
        QDir blobDir(destBlobsDir);
        const QFileInfoList blobFiles = blobDir.entryInfoList(
            QStringList() << QStringLiteral("*.png"), QDir::Files, QDir::Name);
        SQLite::Statement blobStmt(
            db,
            "INSERT OR REPLACE INTO blobs_manifest(blob_name, sha256, byte_size, mime_type, updated_at) "
            "VALUES (?, ?, ?, 'image/png', ?);");
        for (const QFileInfo &bf : blobFiles) {
            const QString hexSha = fileSha256Hex(bf.absoluteFilePath());
            if (hexSha.isEmpty()) continue;
            blobStmt.reset();
            blobStmt.bind(1, bf.fileName().toUtf8().constData());
            blobStmt.bind(2, hexSha.toUtf8().constData());
            blobStmt.bind(3, static_cast<long long>(bf.size()));
            blobStmt.bind(4, nowIso.toUtf8().constData());
            blobStmt.exec();
        }

        db.exec("DELETE FROM assist_jobs;");
        SQLite::Statement jobStmt(
            db,
            "INSERT OR REPLACE INTO assist_jobs(job_id, state, idempotency_key, updated_at, job_json) VALUES (?, ?, ?, ?, ?);");
        for (const AssistJob &job : doc.assistJobs) {
            jobStmt.reset();
            jobStmt.bind(1, job.id.toUtf8().constData());
            jobStmt.bind(2, assistJobStateName(job.state).toUtf8().constData());
            jobStmt.bind(3, job.idempotencyKey.toUtf8().constData());
            const QString uat = job.updatedAt.isValid() ? job.updatedAt.toString(Qt::ISODate) : nowIso;
            jobStmt.bind(4, uat.toUtf8().constData());
            QJsonObject jo{{"id", job.id}, {"state", assistJobStateName(job.state)}, {"idempotencyKey", job.idempotencyKey}};
            const QByteArray jb = QJsonDocument(jo).toJson(QJsonDocument::Compact);
            jobStmt.bind(5, jb.constData());
            jobStmt.exec();
        }

        tx.commit();
        return true;
    } catch (const std::exception &ex) {
        if (errorOut) {
            *errorOut = QString::fromUtf8(ex.what());
        }
        return false;
    }
}

bool CrowProjectDb::loadProject(
    const QString &crowDbPath,
    StudioBootstrapState *outState,
    QString *errorOut)
{
    if (!outState || !QFileInfo::exists(crowDbPath)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Crow database file does not exist: %1").arg(crowDbPath);
        }
        return false;
    }

    try {
        SQLite::Database db(crowDbPath.toUtf8().toStdString(), SQLite::OPEN_READONLY);
        db.setBusyTimeout(5000);

        auto readMeta = [&](const char *key) -> QString {
            SQLite::Statement q(db, "SELECT value FROM project_meta WHERE key = ?;");
            q.bind(1, key);
            if (q.executeStep()) {
                return QString::fromUtf8(q.getColumn(0).getText());
            }
            return {};
        };

        const QString rawDoc = readMeta("document_json");
        if (rawDoc.isEmpty()) {
            if (errorOut) {
                *errorOut = QStringLiteral("Crow database missing document_json metadata.");
            }
            return false;
        }

        QJsonParseError parseErr;
        const QJsonDocument jsonDoc = QJsonDocument::fromJson(rawDoc.toUtf8(), &parseErr);
        if (parseErr.error != QJsonParseError::NoError || !jsonDoc.isObject()) {
            if (errorOut) {
                *errorOut = QStringLiteral("Failed parsing document_json from Crow DB: %1").arg(parseErr.errorString());
            }
            return false;
        }

        outState->document = deserializeDocument(jsonDoc.object());
        outState->sessionVersion = readMeta("schema_version").toInt();
        outState->savedAt = readMeta("saved_at");
        outState->projectRootPath = QFileInfo(crowDbPath).absolutePath();

        const int pageCnt = static_cast<int>(outState->document.pages.size());
        const int pIdx = readMeta("active_page_index").toInt();
        outState->activePageIndex = (pageCnt > 0) ? std::clamp(pIdx, 0, pageCnt - 1) : 0;

        int panCnt = 0;
        if (pageCnt > 0) {
            panCnt = static_cast<int>(outState->document.pages[outState->activePageIndex].panels.size());
        }
        const int panIdx = readMeta("active_panel_index").toInt();
        outState->activePanelIndex = (panCnt > 0) ? std::clamp(panIdx, 0, panCnt - 1) : 0;

        const QString projectDir = QFileInfo(crowDbPath).absolutePath();
        const QString localBlobsDir = QDir(projectDir).filePath(QStringLiteral("blobs"));
        outState->missingOrCorruptBlobs.clear();
        try {
            SQLite::Statement bq(db, "SELECT blob_name, sha256 FROM blobs_manifest;");
            while (bq.executeStep()) {
                const QString bname = QString::fromUtf8(bq.getColumn(0).getText());
                const QString expectedHex = QString::fromUtf8(bq.getColumn(1).getText()).toLower();
                QString filePath = QDir(localBlobsDir).filePath(bname);
                if (!QFileInfo::exists(filePath)) {
                    filePath = QDir(projectDir).filePath(bname);
                }
                const QString actualHex = QFileInfo::exists(filePath) ? fileSha256Hex(filePath).toLower() : QString();
                if (actualHex.isEmpty() || actualHex != expectedHex) {
                    outState->missingOrCorruptBlobs.append(bname);
                }
            }
        } catch (const std::exception &) {
            /* Missing blobs_manifest table on older .crow files: non-fatal. */
        }

        /* Merge any durably persisted assist_jobs rows that may be newer than document_json after a crash. */
        try {
            SQLite::Statement jq(db, "SELECT job_id, state, idempotency_key, updated_at, job_json FROM assist_jobs;");
            while (jq.executeStep()) {
                const QString jid = QString::fromUtf8(jq.getColumn(0).getText());
                if (jid.isEmpty()) continue;
                bool exists = false;
                for (const AssistJob &ej : outState->document.assistJobs) {
                    if (ej.id == jid) { exists = true; break; }
                }
                if (exists) continue;
                const QJsonDocument jdoc = QJsonDocument::fromJson(QByteArray(jq.getColumn(4).getText()));
                if (!jdoc.isObject()) continue;
                const QJsonObject jo = jdoc.object();
                AssistJob rec;
                rec.id = jid;
                rec.name = jo.value(QStringLiteral("name")).toString(jid);
                rec.taskType = jo.value(QStringLiteral("taskType")).toString();
                rec.summary = jo.value(QStringLiteral("summary")).toString();
                rec.idempotencyKey = QString::fromUtf8(jq.getColumn(2).getText());
                rec.creditCostCents = jo.value(QStringLiteral("creditCostCents")).toInt(0);
                rec.currency = jo.value(QStringLiteral("currency")).toString(QStringLiteral("USD"));
                rec.reservation.confirmed = jo.value(QStringLiteral("reservationConfirmed")).toBool(false);
                rec.reservation.refunded = jo.value(QStringLiteral("reservationRefunded")).toBool(false);
                rec.offeredRevision.summary = jo.value(QStringLiteral("offeredOutput")).toString();
                rec.lastError = jo.value(QStringLiteral("lastError")).toString();
                rec.updatedAt = QDateTime::fromString(QString::fromUtf8(jq.getColumn(3).getText()), Qt::ISODate);
                const QString stName = QString::fromUtf8(jq.getColumn(1).getText());
                for (int si = 0; si <= static_cast<int>(AssistJobState::Reverted); ++si) {
                    const auto st = static_cast<AssistJobState>(si);
                    if (assistJobStateName(st) == stName) {
                        rec.state = st;
                        break;
                    }
                }
                outState->document.assistJobs.append(std::move(rec));
            }
        } catch (const std::exception &) {
            /* Missing assist_jobs table on legacy .crow files: non-fatal. */
        }

        return true;
    } catch (const std::exception &ex) {
        if (errorOut) {
            *errorOut = QString::fromUtf8(ex.what());
        }
        return false;
    }
}

bool CrowProjectDb::saveSnapshot(
    const QString &crowDbPath,
    const QString &snapshotId,
    const ProjectDocument &doc,
    QString *errorOut)
{
    if (crowDbPath.trimmed().isEmpty() || snapshotId.trimmed().isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Invalid Crow snapshot arguments.");
        }
        return false;
    }

    try {
        QFileInfo fi(crowDbPath);
        QDir().mkpath(fi.absolutePath());
        SQLite::Database db(crowDbPath.toUtf8().toStdString(), SQLite::OPEN_READWRITE | SQLite::OPEN_CREATE);
        db.setBusyTimeout(5000);
        ensureCrowSchema(db);

        const QByteArray payload = QJsonDocument(serializeDocument(doc)).toJson(QJsonDocument::Compact);
        const QString nowIso = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

        SQLite::Transaction tx(db);
        SQLite::Statement stmt(db, "INSERT OR REPLACE INTO snapshots(snapshot_id, created_at, payload_json) VALUES (?, ?, ?);");
        stmt.bind(1, snapshotId.toUtf8().constData());
        stmt.bind(2, nowIso.toUtf8().constData());
        stmt.bind(3, payload.constData());
        stmt.exec();
        tx.commit();
        return true;
    } catch (const std::exception &ex) {
        if (errorOut) {
            *errorOut = QString::fromUtf8(ex.what());
        }
        return false;
    }
}

bool CrowProjectDb::migrateFromJsonSession(
    const QString &sessionJsonPath,
    const QString &crowDbPath,
    QString *errorOut)
{
    QFile file(sessionJsonPath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to open legacy JSON session: %1").arg(sessionJsonPath);
        }
        return false;
    }
    const QByteArray bytes = file.readAll();
    file.close();

    QJsonParseError err;
    const QJsonDocument jdoc = QJsonDocument::fromJson(bytes, &err);
    if (err.error != QJsonParseError::NoError || !jdoc.isObject()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Invalid legacy JSON session: %1").arg(err.errorString());
        }
        return false;
    }

    const QJsonObject root = jdoc.object();
    QJsonObject docObj = root.contains(QStringLiteral("document")) ? root["document"].toObject() : root;
    const int pageIdx = root["activePageIndex"].toInt(0);
    const int panelIdx = root["activePanelIndex"].toInt(0);
    const ProjectDocument doc = deserializeDocument(docObj);

    const QString blobsDir = QDir(QFileInfo(sessionJsonPath).absolutePath()).filePath(QStringLiteral("blobs"));
    return saveProject(crowDbPath, doc, pageIdx, panelIdx, blobsDir, errorOut);
}

QString CrowProjectDb::queryJournalMode(const QString &crowDbPath, QString *errorOut)
{
    try {
        SQLite::Database db(crowDbPath.toUtf8().toStdString(), SQLite::OPEN_READONLY);
        db.setBusyTimeout(5000);
        SQLite::Statement q(db, "PRAGMA journal_mode;");
        if (q.executeStep()) {
            return QString::fromUtf8(q.getColumn(0).getText()).toLower();
        }
        return {};
    } catch (const std::exception &ex) {
        if (errorOut) {
            *errorOut = QString::fromUtf8(ex.what());
        }
        return {};
    }
}


QString CrowProjectDb::assistJobStateInDb(const QString &crowDbPath, const QString &jobId)
{
    try {
        if (!QFileInfo::exists(crowDbPath)) return QString();
        SQLite::Database db(crowDbPath.toUtf8().toStdString(), SQLite::OPEN_READONLY);
        db.setBusyTimeout(5000);
        SQLite::Statement q(db, "SELECT state FROM assist_jobs WHERE job_id = ?;");
        q.bind(1, jobId.toUtf8().constData());
        if (q.executeStep()) {
            return QString::fromUtf8(q.getColumn(0).getText());
        }
    } catch (const std::exception &) {
    }
    return QString();
}

int CrowProjectDb::assistJobCountInDb(const QString &crowDbPath)
{
    try {
        if (!QFileInfo::exists(crowDbPath)) return 0;
        SQLite::Database db(crowDbPath.toUtf8().toStdString(), SQLite::OPEN_READONLY);
        db.setBusyTimeout(5000);
        SQLite::Statement q(db, "SELECT COUNT(*) FROM assist_jobs;");
        if (q.executeStep()) {
            return q.getColumn(0).getInt();
        }
    } catch (const std::exception &) {
    }
    return 0;
}

bool CrowProjectDb::upsertAssistJob(const QString &crowDbPath, const AssistJob &job, QString *errorOut)
{
    if (crowDbPath.trimmed().isEmpty() || job.id.trimmed().isEmpty()) {
        return false;
    }
    try {
        const QFileInfo fi(crowDbPath);
        if (!fi.absolutePath().isEmpty()) {
            QDir().mkpath(fi.absolutePath());
        }
        SQLite::Database db(crowDbPath.toUtf8().toStdString(), SQLite::OPEN_READWRITE | SQLite::OPEN_CREATE);
        db.setBusyTimeout(5000);
        db.exec("PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL;");
        db.exec(
            "CREATE TABLE IF NOT EXISTS assist_jobs ("
            "job_id TEXT PRIMARY KEY, "
            "state TEXT NOT NULL, "
            "idempotency_key TEXT NOT NULL, "
            "updated_at TEXT NOT NULL, "
            "job_json TEXT NOT NULL);");
        SQLite::Transaction tx(db);
        SQLite::Statement stmt(
            db,
            "INSERT OR REPLACE INTO assist_jobs(job_id, state, idempotency_key, updated_at, job_json) "
            "VALUES (?, ?, ?, ?, ?);");
        const QString uat = job.updatedAt.isValid()
            ? job.updatedAt.toString(Qt::ISODate)
            : QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        QJsonObject jo{
            {QStringLiteral("id"), job.id},
            {QStringLiteral("name"), job.name},
            {QStringLiteral("taskType"), job.taskType},
            {QStringLiteral("summary"), job.summary},
            {QStringLiteral("state"), assistJobStateName(job.state)},
            {QStringLiteral("creditCostCents"), job.creditCostCents},
            {QStringLiteral("currency"), job.currency},
            {QStringLiteral("idempotencyKey"), job.idempotencyKey},
            {QStringLiteral("reservationConfirmed"), job.reservation.confirmed},
            {QStringLiteral("reservationRefunded"), job.reservation.refunded},
            {QStringLiteral("offeredOutput"), job.offeredRevision.summary},
            {QStringLiteral("lastError"), job.lastError}
        };
        const QByteArray jb = QJsonDocument(jo).toJson(QJsonDocument::Compact);
        stmt.bind(1, job.id.toUtf8().constData());
        stmt.bind(2, assistJobStateName(job.state).toUtf8().constData());
        stmt.bind(3, job.idempotencyKey.toUtf8().constData());
        stmt.bind(4, uat.toUtf8().constData());
        stmt.bind(5, jb.constData());
        stmt.exec();
        tx.commit();
        return true;
    } catch (const std::exception &ex) {
        if (errorOut) *errorOut = QString::fromUtf8(ex.what());
        return false;
    }
}
