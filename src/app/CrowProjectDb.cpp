#include "CrowProjectDb.h"

#include <SQLiteCpp/SQLiteCpp.h>

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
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
}

void upsertMeta(SQLite::Database &db, const char *key, const QString &value)
{
    SQLite::Statement stmt(db, "INSERT OR REPLACE INTO project_meta(key, value) VALUES (?, ?);");
    stmt.bind(1, key);
    stmt.bind(2, value.toUtf8().constData());
    stmt.exec();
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
        QFileInfo fi(crowDbPath);
        QDir().mkpath(fi.absolutePath());

        SQLite::Database db(crowDbPath.toUtf8().toStdString(), SQLite::OPEN_READWRITE | SQLite::OPEN_CREATE);
        ensureCrowSchema(db);

        const QJsonObject docJson = serializeDocument(doc);
        const QByteArray compactDoc = QJsonDocument(docJson).toJson(QJsonDocument::Compact);
        const QString nowIso = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

        SQLite::Transaction tx(db);

        upsertMeta(db, "schema_version", QStringLiteral("1"));
        upsertMeta(db, "title", doc.title);
        upsertMeta(db, "active_page_index", QString::number(activePageIndex));
        upsertMeta(db, "active_panel_index", QString::number(activePanelIndex));
        upsertMeta(db, "saved_at", nowIso);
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

        if (!blobsRootDir.trimmed().isEmpty() && QFileInfo::exists(blobsRootDir)) {
            QDir blobDir(blobsRootDir);
            const QFileInfoList blobFiles = blobDir.entryInfoList(
                QStringList() << QStringLiteral("*.png"),
                QDir::Files,
                QDir::Name);
            SQLite::Statement blobStmt(
                db,
                "INSERT OR REPLACE INTO blobs_manifest(blob_name, sha256, byte_size, mime_type, updated_at) "
                "VALUES (?, ?, ?, 'image/png', ?);");
            for (const QFileInfo &bf : blobFiles) {
                QFile f(bf.absoluteFilePath());
                QString hexSha;
                if (f.open(QIODevice::ReadOnly)) {
                    hexSha = QString::fromLatin1(QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256).toHex());
                }
                blobStmt.reset();
                blobStmt.bind(1, bf.fileName().toUtf8().constData());
                blobStmt.bind(2, hexSha.toUtf8().constData());
                blobStmt.bind(3, static_cast<long long>(bf.size()));
                blobStmt.bind(4, nowIso.toUtf8().constData());
                blobStmt.exec();
            }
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
