#include "TextStyleLibrary.h"

#include "../core/log/StudioLog.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

TextStyleLibrary::TextStyleLibrary(QObject *parent) : QObject(parent) {}

QString TextStyleLibrary::libraryDirectory() const
{
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return QDir(appData).filePath("library");
}

QString TextStyleLibrary::builtInFilePath() const
{
    return QDir(libraryDirectory()).filePath("text-styles.built-in.json");
}

QString TextStyleLibrary::userFilePath() const
{
    return QDir(libraryDirectory()).filePath("text-styles.user.json");
}

void TextStyleLibrary::loadBuiltIn()
{
    m_builtIn.clear();
    QFile resFile(QStringLiteral(":/library/text-styles.built-in.json"));
    if (!resFile.open(QIODevice::ReadOnly)) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("Built-in resource missing: :/library/text-styles.built-in.json"));
    } else {
        const QByteArray data = resFile.readAll();
        resFile.close();
        const QJsonDocument doc = QJsonDocument::fromJson(data);
        if (doc.isObject()) {
            const QJsonArray arr = doc.object().value("styles").toArray();
            for (const auto &v : arr) {
                TextStyle s = styleFromJson(v.toObject());
                s.source = TextStyleSource::BuiltIn;
                m_builtIn.append(s);
            }
        }
    }
}

void TextStyleLibrary::loadUser()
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
            TextStyle s = styleFromJson(v.toObject());
            s.source = TextStyleSource::User;
            m_user.append(s);
        }
    }
}

void TextStyleLibrary::saveUser() const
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

void TextStyleLibrary::mergeIntoStyles()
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

void TextStyleLibrary::load()
{
    loadBuiltIn();
    ensureBuiltInFileSeeded();
    loadUser();
    mergeIntoStyles();
}

void TextStyleLibrary::ensureBuiltInFileSeeded()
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

QList<TextStyle> TextStyleLibrary::byCategory(const QString &category) const
{
    if (category.isEmpty()) return m_styles;
    QList<TextStyle> out;
    for (const auto &s : m_styles) if (s.category == category) out.append(s);
    return out;
}

QList<TextStyle> TextStyleLibrary::search(const QString &query, const QString &category) const
{
    const QString q = query.trimmed().toLower();
    QList<TextStyle> out;
    for (const auto &s : m_styles) {
        if (!category.isEmpty() && s.category != category) continue;
        if (q.isEmpty()) { out.append(s); continue; }
        if (s.name.toLower().contains(q) || s.id.toLower().contains(q) || s.category.toLower().contains(q)) {
            out.append(s);
        }
    }
    return out;
}

QStringList TextStyleLibrary::categories() const
{
    QStringList out;
    for (const auto &s : m_styles) {
        if (!out.contains(s.category)) out.append(s.category);
    }
    out.sort();
    return out;
}

const TextStyle *TextStyleLibrary::byId(const QString &id) const
{
    for (const auto &s : m_styles) if (s.id == id) return &s;
    return nullptr;
}

TextStyle TextStyleLibrary::saveAsCustom(const TextStyle &source, const QString &name, const QStringList &tags)
{
    TextStyle s = source;
    s.name = name;
    s.tags = tags;
    s.source = TextStyleSource::User;
    s.createdAt = QDateTime::currentDateTime();
    QString newId;
    if (s.id.startsWith("custom-")) newId = s.id;
    else newId = QString("custom-%1").arg(s.id);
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

bool TextStyleLibrary::removeCustom(const QString &id)
{
    bool removed = false;
    for (int i = m_user.size() - 1; i >= 0; --i) {
        if (m_user[i].id == id) { m_user.removeAt(i); removed = true; }
    }
    if (removed) { saveUser(); mergeIntoStyles(); }
    return removed;
}

QJsonObject TextStyleLibrary::styleToJson(const TextStyle &s) const
{
    QJsonObject o;
    o["id"] = s.id;
    o["name"] = s.name;
    o["category"] = s.category;
    o["tags"] = QJsonArray::fromStringList(s.tags);
    o["fontFamily"] = s.fontFamily;
    o["fontSize"] = s.fontSize;
    o["bold"] = s.bold;
    o["italic"] = s.italic;
    o["color"] = s.color;
    o["letterSpacing"] = s.letterSpacing;
    return o;
}

TextStyle TextStyleLibrary::styleFromJson(const QJsonObject &obj) const
{
    TextStyle s;
    s.id = obj.value("id").toString();
    s.name = obj.value("name").toString();
    s.category = obj.value("category").toString();
    s.fontFamily = obj.value("fontFamily").toString(QStringLiteral("Comic Sans MS"));
    s.fontSize = obj.value("fontSize").toInt(12);
    s.bold = obj.value("bold").toBool(false);
    s.italic = obj.value("italic").toBool(false);
    s.color = obj.value("color").toString(QStringLiteral("#1a1410"));
    s.letterSpacing = obj.value("letterSpacing").toDouble(0.0);
    for (const auto &v : obj.value("tags").toArray()) s.tags.append(v.toString());
    return s;
}
