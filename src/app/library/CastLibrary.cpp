#include "CastLibrary.h"

#include "../core/log/StudioLog.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

CastLibrary::CastLibrary(QObject *parent) : QObject(parent) {}

QString CastLibrary::libraryDirectory() const
{
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return QDir(appData).filePath("library");
}

QString CastLibrary::builtInFilePath() const
{
    return QDir(libraryDirectory()).filePath("cast.built-in.json");
}

QString CastLibrary::userFilePath() const
{
    return QDir(libraryDirectory()).filePath("cast.user.json");
}

void CastLibrary::loadBuiltIn()
{
    m_builtIn.clear();
    QFile resFile(QStringLiteral(":/library/cast.built-in.json"));
    if (!resFile.open(QIODevice::ReadOnly)) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("Built-in resource missing: :/library/cast.built-in.json"));
    } else {
        const QByteArray data = resFile.readAll();
        resFile.close();
        const QJsonDocument doc = QJsonDocument::fromJson(data);
        if (doc.isObject()) {
            const QJsonArray arr = doc.object().value("entries").toArray();
            for (const auto &v : arr) {
                CastLibraryEntry e = entryFromJson(v.toObject());
                e.source = CastLibrarySource::BuiltIn;
                if (!e.createdAt.isValid())
                    e.createdAt = QDateTime::currentDateTime();
                m_builtIn.append(e);
            }
        }
    }
}

void CastLibrary::loadUser()
{
    m_user.clear();
    QFile f(userFilePath());
    if (!f.exists()) return;
    if (!f.open(QIODevice::ReadOnly)) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QString("Failed to open user file: %1").arg(f.fileName()));
        return;
    }
    const QByteArray data = f.readAll();
    f.close();
    const QJsonDocument doc = QJsonDocument::fromJson(data);
    if (doc.isObject()) {
        const QJsonArray arr = doc.object().value("entries").toArray();
        for (const auto &v : arr) {
            CastLibraryEntry e = entryFromJson(v.toObject());
            e.source = CastLibrarySource::User;
            m_user.append(e);
        }
    }
}

void CastLibrary::saveUser() const
{
    QDir().mkpath(libraryDirectory());
    QJsonArray arr;
    for (const auto &e : m_user) arr.append(entryToJson(e));
    QJsonObject root;
    root["version"] = 1;
    root["entries"] = arr;
    QFile f(userFilePath());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QString("Failed to write user file: %1").arg(f.fileName()));
        return;
    }
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    f.close();
}

void CastLibrary::mergeIntoEntries()
{
    m_entries.clear();
    m_entries.append(m_builtIn);
    for (const auto &u : m_user) {
        int existingIdx = -1;
        for (int i = 0; i < m_entries.size(); ++i) {
            if (m_entries[i].id == u.id) { existingIdx = i; break; }
        }
        if (existingIdx >= 0) m_entries[existingIdx] = u;
        else m_entries.append(u);
    }
}

void CastLibrary::load()
{
    loadBuiltIn();
    ensureBuiltInFileSeeded();
    loadUser();
    mergeIntoEntries();
}

void CastLibrary::ensureBuiltInFileSeeded()
{
    QDir().mkpath(libraryDirectory());
    const QString path = builtInFilePath();
    if (QFileInfo::exists(path)) return;
    QJsonArray arr;
    for (const auto &e : m_builtIn) arr.append(entryToJson(e));
    QJsonObject root;
    root["version"] = 1;
    root["entries"] = arr;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QString("Failed to seed built-in: %1").arg(path));
        return;
    }
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    f.close();
    StudioLog::writeLine(StudioLog::Level::Info,
        QString("Seeded built-in: %1").arg(path));
}

QList<CastLibraryEntry> CastLibrary::byCategory(const QString &category) const
{
    if (category.isEmpty()) return m_entries;
    QList<CastLibraryEntry> out;
    for (const auto &e : m_entries) if (e.category == category) out.append(e);
    return out;
}

QList<CastLibraryEntry> CastLibrary::search(const QString &query, const QString &category) const
{
    const QString q = query.trimmed().toLower();
    QList<CastLibraryEntry> out;
    for (const auto &e : m_entries) {
        if (!category.isEmpty() && e.category != category) continue;
        if (q.isEmpty()) { out.append(e); continue; }
        if (e.name.toLower().contains(q) || e.id.toLower().contains(q) || e.role.toLower().contains(q)) {
            out.append(e);
        }
    }
    return out;
}

QStringList CastLibrary::categories() const
{
    QStringList out;
    for (const auto &e : m_entries) {
        if (!out.contains(e.category)) out.append(e.category);
    }
    out.sort();
    return out;
}

const CastLibraryEntry *CastLibrary::byId(const QString &id) const
{
    for (const auto &e : m_entries) if (e.id == id) return &e;
    return nullptr;
}

CastLibraryEntry CastLibrary::saveAsCustom(const CastLibraryEntry &source, const QString &name, const QStringList &tags)
{
    CastLibraryEntry e = source;
    e.name = name;
    e.tags = tags;
    e.source = CastLibrarySource::User;
    e.createdAt = QDateTime::currentDateTime();
    QString newId;
    if (e.id.startsWith("custom-")) newId = e.id;
    else newId = QString("custom-%1").arg(e.id);
    int dup = 0;
    QString finalId = newId;
    while (true) {
        bool taken = false;
        for (const auto &u : m_user) if (u.id == finalId) { taken = true; break; }
        if (!taken) break;
        ++dup;
        finalId = QString("%1-%2").arg(newId).arg(dup);
    }
    e.id = finalId;
    int existingIdx = -1;
    for (int i = 0; i < m_user.size(); ++i) if (m_user[i].id == e.id) { existingIdx = i; break; }
    if (existingIdx >= 0) m_user[existingIdx] = e;
    else m_user.append(e);
    saveUser();
    mergeIntoEntries();
    return e;
}

bool CastLibrary::removeCustom(const QString &id)
{
    bool removed = false;
    for (int i = m_user.size() - 1; i >= 0; --i) {
        if (m_user[i].id == id) { m_user.removeAt(i); removed = true; }
    }
    if (removed) { saveUser(); mergeIntoEntries(); }
    return removed;
}

QJsonObject CastLibrary::entryToJson(const CastLibraryEntry &e) const
{
    QJsonObject o;
    o["id"] = e.id;
    o["name"] = e.name;
    o["role"] = e.role;
    o["category"] = e.category;
    o["conceptText"] = e.conceptText;
    o["structuredPromptText"] = e.structuredPromptText;
    o["negativePromptText"] = e.negativePromptText;
    o["defaultReferenceImageHints"] = QJsonArray::fromStringList(e.defaultReferenceImageHints);
    o["defaultStyleAnchors"] = QJsonArray::fromStringList(e.defaultStyleAnchors);
    o["tags"] = QJsonArray::fromStringList(e.tags);
    return o;
}

CastLibraryEntry CastLibrary::entryFromJson(const QJsonObject &obj) const
{
    CastLibraryEntry e;
    e.id = obj.value("id").toString();
    e.name = obj.value("name").toString();
    e.role = obj.value("role").toString();
    e.category = obj.value("category").toString();
    e.conceptText = obj.value("conceptText").toString();
    e.structuredPromptText = obj.value("structuredPromptText").toString();
    e.negativePromptText = obj.value("negativePromptText").toString();
    for (const auto &v : obj.value("defaultReferenceImageHints").toArray()) e.defaultReferenceImageHints.append(v.toString());
    for (const auto &v : obj.value("defaultStyleAnchors").toArray()) e.defaultStyleAnchors.append(v.toString());
    for (const auto &v : obj.value("tags").toArray()) e.tags.append(v.toString());
    return e;
}
