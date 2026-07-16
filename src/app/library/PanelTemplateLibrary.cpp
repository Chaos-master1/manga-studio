#include "PanelTemplateLibrary.h"

#include "../core/log/StudioLog.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>

namespace
{
constexpr int kCurrentLibraryVersion = 1;
constexpr const char *kBuiltInFileName = "panel-templates.built-in.json";
constexpr const char *kUserFileName = "panel-templates.user.json";

PanelTemplateSource sourceFromString(const QString &raw, PanelTemplateSource fallback)
{
    if (raw.compare("User", Qt::CaseInsensitive) == 0) {
        return PanelTemplateSource::User;
    }
    if (raw.compare("BuiltIn", Qt::CaseInsensitive) == 0) {
        return PanelTemplateSource::BuiltIn;
    }
    return fallback;
}

QString sourceToString(PanelTemplateSource source)
{
    return source == PanelTemplateSource::User ? "User" : "BuiltIn";
}
}

PanelTemplateLibrary::PanelTemplateLibrary(QObject *parent)
    : QObject(parent)
{
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    m_builtInPath = QDir(appData).filePath("library/" + QString::fromLatin1(kBuiltInFileName));
    m_userPath = QDir(appData).filePath("library/" + QString::fromLatin1(kUserFileName));
}

QString PanelTemplateLibrary::builtInPath() const
{
    return m_builtInPath;
}

QString PanelTemplateLibrary::userPath() const
{
    return m_userPath;
}

bool PanelTemplateLibrary::hasUserLibrary() const
{
    return QFile::exists(m_userPath);
}

int PanelTemplateLibrary::customCount() const
{
    int count = 0;
    for (const PanelTemplate &entry : m_templates) {
        if (entry.source == PanelTemplateSource::User) {
            ++count;
        }
    }
    return count;
}

void PanelTemplateLibrary::load()
{
    ensureBuiltInFileSeeded();
    m_templates.clear();

    QString errorMessage;
    QList<PanelTemplate> builtIn;
    if (readJsonFile(m_builtInPath, builtIn, PanelTemplateSource::BuiltIn, &errorMessage)) {
        for (const PanelTemplate &entry : builtIn) {
            m_templates.append(entry);
        }
    } else {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("PanelTemplateLibrary: built-in load failed (%1)").arg(errorMessage));
    }

    if (QFile::exists(m_userPath)) {
        QList<PanelTemplate> userEntries;
        if (readJsonFile(m_userPath, userEntries, PanelTemplateSource::User, &errorMessage)) {
            for (const PanelTemplate &entry : userEntries) {
                m_templates.append(entry);
            }
        } else {
            StudioLog::writeLine(StudioLog::Level::Warn,
                QStringLiteral("PanelTemplateLibrary: user load failed (%1)").arg(errorMessage));
        }
    }

    Q_EMIT libraryChanged();
}

QList<PanelTemplate> PanelTemplateLibrary::all() const
{
    return m_templates;
}

const PanelTemplate *PanelTemplateLibrary::byId(const QString &id) const
{
    for (const PanelTemplate &entry : m_templates) {
        if (entry.id == id) {
            return &entry;
        }
    }
    return nullptr;
}

QStringList PanelTemplateLibrary::categories() const
{
    QStringList result;
    for (const PanelTemplate &entry : m_templates) {
        if (!result.contains(entry.category)) {
            result.append(entry.category);
        }
    }
    std::sort(result.begin(), result.end());
    return result;
}

QStringList PanelTemplateLibrary::allTags() const
{
    QStringList result;
    for (const PanelTemplate &entry : m_templates) {
        for (const QString &tag : entry.tags) {
            if (!result.contains(tag)) {
                result.append(tag);
            }
        }
    }
    std::sort(result.begin(), result.end());
    return result;
}

PanelTemplate PanelTemplateLibrary::saveAsCustom(const PanelTemplate &templateBase, const QString &newName, const QStringList &newTags)
{
    const QString name = newName.trimmed();
    if (name.isEmpty()) {
        return PanelTemplate{};
    }

    PanelTemplate custom = makeCustomFromBase(templateBase, name, newTags);

    for (int index = 0; index < m_templates.size(); ++index) {
        if (m_templates[index].id == custom.id) {
            m_templates[index] = custom;
            saveUserLibrary();
            Q_EMIT libraryChanged();
            return custom;
        }
    }

    m_templates.append(custom);
    saveUserLibrary();
    Q_EMIT libraryChanged();
    return custom;
}

bool PanelTemplateLibrary::removeCustom(const QString &id)
{
    const int initialSize = m_templates.size();
    for (int index = m_templates.size() - 1; index >= 0; --index) {
        if (m_templates[index].id == id && m_templates[index].source == PanelTemplateSource::User) {
            m_templates.removeAt(index);
            saveUserLibrary();
            Q_EMIT libraryChanged();
            return true;
        }
    }
    Q_UNUSED(initialSize);
    return false;
}

void PanelTemplateLibrary::clearUserLibrary()
{
    for (int index = m_templates.size() - 1; index >= 0; --index) {
        if (m_templates[index].source == PanelTemplateSource::User) {
            m_templates.removeAt(index);
        }
    }
    saveUserLibrary();
    Q_EMIT libraryChanged();
}

void PanelTemplateLibrary::saveUserLibrary()
{
    QDir().mkpath(QFileInfo(m_userPath).absolutePath());

    QJsonArray array;
    for (const PanelTemplate &entry : m_templates) {
        if (entry.source != PanelTemplateSource::User) {
            continue;
        }
        array.append(serializeTemplate(entry));
    }
    const QJsonObject root = {
        {"version", kCurrentLibraryVersion},
        {"savedAt", QDateTime::currentDateTime().toString(Qt::ISODate)},
        {"templates", array}
    };

    QFile file(m_userPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        StudioLog::writeLine(StudioLog::Level::Error,
            QStringLiteral("PanelTemplateLibrary: cannot open user file for write (%1)").arg(file.errorString()));
        return;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    file.close();
}

void PanelTemplateLibrary::ensureBuiltInFileSeeded()
{
    QDir().mkpath(QFileInfo(m_builtInPath).absolutePath());

    if (QFile::exists(m_builtInPath)) {
        return;
    }

    const QString sourcePath = QStringLiteral(":/library/panel-templates.built-in.json");
    QFile resource(sourcePath);
    if (resource.open(QIODevice::ReadOnly)) {
        const QByteArray payload = resource.readAll();
        resource.close();
        QFile target(m_builtInPath);
        if (target.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            target.write(payload);
            target.close();
        }
    } else {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("PanelTemplateLibrary: built-in resource missing at %1").arg(sourcePath));
    }
}

bool PanelTemplateLibrary::readJsonFile(const QString &path, QList<PanelTemplate> &outTemplates, PanelTemplateSource defaultSource, QString *errorMessage) const
{
    QFile file(path);
    if (!file.exists()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("File does not exist: %1").arg(path);
        }
        return false;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorMessage != nullptr) {
            *errorMessage = file.errorString();
        }
        return false;
    }
    const QJsonDocument json = QJsonDocument::fromJson(file.readAll());
    file.close();

    if (!json.isObject()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("File is not a JSON object: %1").arg(path);
        }
        return false;
    }

    const QJsonArray array = json.object()["templates"].toArray();
    for (const QJsonValue &value : array) {
        const QJsonObject obj = value.toObject();
        outTemplates.append(deserializeTemplate(obj, defaultSource));
    }
    return true;
}

PanelTemplate PanelTemplateLibrary::makeCustomFromBase(const PanelTemplate &base, const QString &newName, const QStringList &newTags) const
{
    PanelTemplate custom = base;
    custom.id = uniqueIdFromName(newName);
    custom.name = newName;
    custom.category = base.category.isEmpty() ? QStringLiteral("Custom") : base.category;
    custom.source = PanelTemplateSource::User;
    custom.tags = newTags;
    if (custom.tags.isEmpty() && !base.tags.isEmpty()) {
        custom.tags = base.tags;
    }
    custom.createdAt = QDateTime::currentDateTime();
    return custom;
}

QString PanelTemplateLibrary::uniqueIdFromName(const QString &name) const
{
    QString baseId = name.toLower();
    baseId.replace(QRegularExpression(QStringLiteral("[^a-z0-9]+")), QStringLiteral("-"));
    while (baseId.endsWith('-')) {
        baseId.chop(1);
    }
    if (baseId.isEmpty()) {
        baseId = QStringLiteral("custom");
    }

    QString candidate = baseId;
    int suffix = 1;
    QSet<QString> taken;
    for (const PanelTemplate &entry : m_templates) {
        taken.insert(entry.id);
    }
    while (taken.contains(candidate)) {
        candidate = QStringLiteral("%1-%2").arg(baseId).arg(suffix++);
    }
    return candidate;
}

QJsonObject PanelTemplateLibrary::serializeTemplate(const PanelTemplate &templateEntry) const
{
    QJsonArray panels;
    for (const PanelTemplatePanel &panel : templateEntry.panels) {
        panels.append(QJsonObject{
            {"id", panel.id},
            {"label", panel.label},
            {"x", panel.normalizedRect.x()},
            {"y", panel.normalizedRect.y()},
            {"width", panel.normalizedRect.width()},
            {"height", panel.normalizedRect.height()},
            {"beat", panel.beat},
            {"camera", panel.camera},
            {"dialogue", panel.dialogue},
            {"finishHint", panel.finishHint}
        });
    }
    return QJsonObject{
        {"id", templateEntry.id},
        {"name", templateEntry.name},
        {"category", templateEntry.category},
        {"source", sourceToString(templateEntry.source)},
        {"tags", QJsonArray::fromStringList(templateEntry.tags)},
        {"gutter", templateEntry.gutter},
        {"panels", panels},
        {"createdAt", templateEntry.createdAt.toString(Qt::ISODate)}
    };
}

PanelTemplate PanelTemplateLibrary::deserializeTemplate(const QJsonObject &json, PanelTemplateSource source) const
{
    PanelTemplate entry;
    entry.id = json["id"].toString();
    entry.name = json["name"].toString();
    entry.category = json["category"].toString();
    entry.source = sourceFromString(json["source"].toString(), source);
    const QJsonArray tagArray = json["tags"].toArray();
    for (const QJsonValue &tag : tagArray) {
        entry.tags.append(tag.toString());
    }
    entry.gutter = json["gutter"].toDouble(0.02);
    const QJsonArray panelArray = json["panels"].toArray();
    for (const QJsonValue &value : panelArray) {
        const QJsonObject panelJson = value.toObject();
        PanelTemplatePanel panel;
        panel.id = panelJson["id"].toString();
        panel.label = panelJson["label"].toString();
        panel.normalizedRect = QRectF(
            panelJson["x"].toDouble(),
            panelJson["y"].toDouble(),
            panelJson["width"].toDouble(),
            panelJson["height"].toDouble());
        panel.beat = panelJson["beat"].toString();
        panel.camera = panelJson["camera"].toString();
        panel.dialogue = panelJson["dialogue"].toString();
        panel.finishHint = panelJson["finishHint"].toString();
        entry.panels.append(panel);
    }
    const QString createdRaw = json["createdAt"].toString();
    if (!createdRaw.isEmpty()) {
        entry.createdAt = QDateTime::fromString(createdRaw, Qt::ISODate);
    }
    return entry;
}
