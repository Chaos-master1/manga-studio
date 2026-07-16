#include "SfxLibrary.h"

#include "../core/log/StudioLog.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QStringList>

namespace
{
SfxShape parseShape(const QString &s)
{
    if (s == "ImpactBurst") return SfxShape::ImpactBurst;
    if (s == "Slash")       return SfxShape::Slash;
    if (s == "Boom")        return SfxShape::Boom;
    if (s == "Sparkle")     return SfxShape::Sparkle;
    if (s == "Freeze")      return SfxShape::Freeze;
    if (s == "Electric")    return SfxShape::Electric;
    if (s == "Star")        return SfxShape::Star;
    if (s == "Flame")       return SfxShape::Flame;
    if (s == "Punch")       return SfxShape::Punch;
    if (s == "Shockwave")   return SfxShape::Shockwave;
    return SfxShape::ImpactBurst;
}

QString shapeToString(SfxShape s)
{
    switch (s) {
    case SfxShape::ImpactBurst: return "ImpactBurst";
    case SfxShape::Slash:       return "Slash";
    case SfxShape::Boom:        return "Boom";
    case SfxShape::Sparkle:     return "Sparkle";
    case SfxShape::Freeze:      return "Freeze";
    case SfxShape::Electric:    return "Electric";
    case SfxShape::Star:        return "Star";
    case SfxShape::Flame:       return "Flame";
    case SfxShape::Punch:       return "Punch";
    case SfxShape::Shockwave:   return "Shockwave";
    }
    return "ImpactBurst";
}
}

SfxLibrary::SfxLibrary(QObject *parent) : QObject(parent) {}

QString SfxLibrary::libraryDirectory() const
{
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return QDir(appData).filePath("library");
}

QString SfxLibrary::builtInFilePath() const
{
    return QDir(libraryDirectory()).filePath("sfx.built-in.json");
}

QString SfxLibrary::userFilePath() const
{
    return QDir(libraryDirectory()).filePath("sfx.user.json");
}

void SfxLibrary::loadBuiltIn()
{
    m_builtIn.clear();
    QFile resFile(QStringLiteral(":/library/sfx.built-in.json"));
    if (!resFile.open(QIODevice::ReadOnly)) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("Built-in resource missing: :/library/sfx.built-in.json"));
    } else {
        const QByteArray data = resFile.readAll();
        resFile.close();
        const QJsonDocument doc = QJsonDocument::fromJson(data);
        if (doc.isObject()) {
            const QJsonArray arr = doc.object().value("styles").toArray();
            for (const auto &v : arr) {
                SfxStyle s = styleFromJson(v.toObject());
                s.source = SfxStyleSource::BuiltIn;
                m_builtIn.append(s);
            }
        }
    }
}

void SfxLibrary::loadUser()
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
        const QJsonArray arr = doc.object().value("styles").toArray();
        for (const auto &v : arr) {
            SfxStyle s = styleFromJson(v.toObject());
            s.source = SfxStyleSource::User;
            m_user.append(s);
        }
    }
}

void SfxLibrary::saveUser() const
{
    QDir().mkpath(libraryDirectory());
    QJsonArray arr;
    for (const auto &s : m_user) arr.append(styleToJson(s));
    QJsonObject root;
    root["version"] = 1;
    root["styles"] = arr;
    QFile f(userFilePath());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QString("Failed to write user file: %1").arg(f.fileName()));
        return;
    }
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    f.close();
}

void SfxLibrary::mergeIntoStyles()
{
    m_styles.clear();
    m_styles.append(m_builtIn);
    for (const auto &u : m_user) {
        int existingIdx = -1;
        for (int i = 0; i < m_styles.size(); ++i) {
            if (m_styles[i].id == u.id) { existingIdx = i; break; }
        }
        if (existingIdx >= 0) m_styles[existingIdx] = u;
        else m_styles.append(u);
    }
}

void SfxLibrary::load()
{
    loadBuiltIn();
    ensureBuiltInFileSeeded();
    loadUser();
    mergeIntoStyles();
}

void SfxLibrary::ensureBuiltInFileSeeded()
{
    QDir().mkpath(libraryDirectory());
    const QString path = builtInFilePath();
    if (QFileInfo::exists(path)) return;
    QJsonArray arr;
    for (const auto &s : m_builtIn) arr.append(styleToJson(s));
    QJsonObject root;
    root["version"] = 1;
    root["styles"] = arr;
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

QList<SfxStyle> SfxLibrary::byCategory(const QString &category) const
{
    if (category.isEmpty()) return m_styles;
    QList<SfxStyle> out;
    for (const auto &s : m_styles) if (s.category == category) out.append(s);
    return out;
}

QList<SfxStyle> SfxLibrary::search(const QString &query, const QString &category) const
{
    const QString q = query.trimmed().toLower();
    QList<SfxStyle> out;
    for (const auto &s : m_styles) {
        if (!category.isEmpty() && s.category != category) continue;
        if (q.isEmpty()) { out.append(s); continue; }
        if (s.name.toLower().contains(q) || s.id.toLower().contains(q) || s.category.toLower().contains(q)) {
            out.append(s);
        }
    }
    return out;
}

QStringList SfxLibrary::categories() const
{
    QStringList out;
    for (const auto &s : m_styles) {
        if (!out.contains(s.category)) out.append(s.category);
    }
    out.sort();
    return out;
}

const SfxStyle *SfxLibrary::byId(const QString &id) const
{
    for (const auto &s : m_styles) if (s.id == id) return &s;
    return nullptr;
}

SfxStyle SfxLibrary::saveAsCustom(const SfxStyle &source, const QString &name, const QStringList &tags)
{
    SfxStyle s = source;
    s.name = name;
    s.tags = tags;
    s.source = SfxStyleSource::User;
    s.createdAt = QDateTime::currentDateTime();
    QString newId = s.id;
    if (s.id.startsWith("custom-")) {
        newId = s.id;
    } else {
        newId = QString("custom-%1").arg(s.id);
    }
    int dup = 0;
    QString finalId = newId;
    while (true) {
        bool taken = false;
        for (const auto &u : m_user) if (u.id == finalId) { taken = true; break; }
        if (!taken) break;
        ++dup;
        finalId = QString("%1-%2").arg(newId).arg(dup);
    }
    s.id = finalId;

    int existingIdx = -1;
    for (int i = 0; i < m_user.size(); ++i) if (m_user[i].id == s.id) { existingIdx = i; break; }
    if (existingIdx >= 0) m_user[existingIdx] = s;
    else m_user.append(s);
    saveUser();
    mergeIntoStyles();
    return s;
}

bool SfxLibrary::removeCustom(const QString &id)
{
    bool removed = false;
    for (int i = m_user.size() - 1; i >= 0; --i) {
        if (m_user[i].id == id) { m_user.removeAt(i); removed = true; }
    }
    if (removed) { saveUser(); mergeIntoStyles(); }
    return removed;
}

QJsonObject SfxLibrary::styleToJson(const SfxStyle &s) const
{
    QJsonObject o;
    o["id"] = s.id;
    o["name"] = s.name;
    o["category"] = s.category;
    o["tags"] = QJsonArray::fromStringList(s.tags);
    o["shape"] = shapeToString(s.shape);
    o["primaryColor"] = s.primaryColor;
    o["accentColor"] = s.accentColor;
    o["scale"] = s.scale;
    o["rotation"] = s.rotation;
    return o;
}

SfxStyle SfxLibrary::styleFromJson(const QJsonObject &obj) const
{
    SfxStyle s;
    s.id = obj.value("id").toString();
    s.name = obj.value("name").toString();
    s.category = obj.value("category").toString();
    s.shape = parseShape(obj.value("shape").toString());
    s.primaryColor = obj.value("primaryColor").toString(QStringLiteral("#ffe066"));
    s.accentColor = obj.value("accentColor").toString(QStringLiteral("#1a1410"));
    s.scale = obj.value("scale").toDouble(1.0);
    s.rotation = obj.value("rotation").toDouble(0.0);
    for (const auto &v : obj.value("tags").toArray()) s.tags.append(v.toString());
    return s;
}
