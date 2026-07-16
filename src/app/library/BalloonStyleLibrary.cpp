#include "BalloonStyleLibrary.h"
#include "../core/log/StudioLog.h"

#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QCoreApplication>
#include <QSet>
#include <QString>
#include <algorithm>

namespace {

BalloonShape parseShape(const QString &s)
{
    if (s == QLatin1String("rect")) return BalloonShape::Rect;
    if (s == QLatin1String("oval")) return BalloonShape::Oval;
    if (s == QLatin1String("cloud")) return BalloonShape::Cloud;
    if (s == QLatin1String("jagged")) return BalloonShape::Jagged;
    if (s == QLatin1String("whisper")) return BalloonShape::Whisper;
    if (s == QLatin1String("burst")) return BalloonShape::Burst;
    if (s == QLatin1String("caption")) return BalloonShape::Caption;
    if (s == QLatin1String("spike")) return BalloonShape::Spike;
    if (s == QLatin1String("spiked")) return BalloonShape::Spiked;
    if (s == QLatin1String("wavy")) return BalloonShape::Wavy;
    if (s == QLatin1String("heart")) return BalloonShape::Heart;
    return BalloonShape::Rounded;
}

QString shapeToString(BalloonShape s)
{
    switch (s) {
        case BalloonShape::Rect: return QStringLiteral("rect");
        case BalloonShape::Oval: return QStringLiteral("oval");
        case BalloonShape::Cloud: return QStringLiteral("cloud");
        case BalloonShape::Jagged: return QStringLiteral("jagged");
        case BalloonShape::Whisper: return QStringLiteral("whisper");
        case BalloonShape::Burst: return QStringLiteral("burst");
        case BalloonShape::Caption: return QStringLiteral("caption");
        case BalloonShape::Spike: return QStringLiteral("spike");
        case BalloonShape::Spiked: return QStringLiteral("spiked");
        case BalloonShape::Wavy: return QStringLiteral("wavy");
        case BalloonShape::Heart: return QStringLiteral("heart");
        case BalloonShape::Rounded:
        default:
            return QStringLiteral("rounded");
    }
}

BalloonTailPosition parseTailPosition(const QString &s)
{
    if (s == QLatin1String("none")) return BalloonTailPosition::None;
    if (s == QLatin1String("top-left")) return BalloonTailPosition::TopLeft;
    if (s == QLatin1String("top-right")) return BalloonTailPosition::TopRight;
    if (s == QLatin1String("bottom-left")) return BalloonTailPosition::BottomLeft;
    if (s == QLatin1String("bottom-right")) return BalloonTailPosition::BottomRight;
    if (s == QLatin1String("left")) return BalloonTailPosition::Left;
    if (s == QLatin1String("right")) return BalloonTailPosition::Right;
    if (s == QLatin1String("top")) return BalloonTailPosition::Top;
    if (s == QLatin1String("bottom")) return BalloonTailPosition::Bottom;
    return BalloonTailPosition::Auto;
}

QString tailPositionToString(BalloonTailPosition p)
{
    switch (p) {
        case BalloonTailPosition::None: return QStringLiteral("none");
        case BalloonTailPosition::TopLeft: return QStringLiteral("top-left");
        case BalloonTailPosition::TopRight: return QStringLiteral("top-right");
        case BalloonTailPosition::BottomLeft: return QStringLiteral("bottom-left");
        case BalloonTailPosition::BottomRight: return QStringLiteral("bottom-right");
        case BalloonTailPosition::Left: return QStringLiteral("left");
        case BalloonTailPosition::Right: return QStringLiteral("right");
        case BalloonTailPosition::Top: return QStringLiteral("top");
        case BalloonTailPosition::Bottom: return QStringLiteral("bottom");
        case BalloonTailPosition::Auto:
        default:
            return QStringLiteral("auto");
    }
}

QString slugify(const QString &input)
{
    QString result;
    result.reserve(input.size());
    for (QChar c : input) {
        if (c.isLetterOrNumber()) {
            result.append(c.toLower());
        } else if (c.isSpace() || c == QLatin1Char('-') || c == QLatin1Char('_')) {
            if (!result.endsWith(QLatin1Char('-'))) {
                result.append(QLatin1Char('-'));
            }
        }
    }
    while (result.endsWith(QLatin1Char('-'))) {
        result.chop(1);
    }
    if (result.isEmpty()) {
        result = QStringLiteral("custom");
    }
    return result;
}

} // namespace

BalloonStyleLibrary::BalloonStyleLibrary(QObject *parent)
    : QObject(parent)
{
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (!appData.isEmpty()) {
        m_builtInPath = QDir(appData).filePath(QStringLiteral("library/balloon-styles.built-in.json"));
        m_userPath = QDir(appData).filePath(QStringLiteral("library/balloon-styles.user.json"));
    } else {
        m_builtInPath = QStringLiteral("library/balloon-styles.built-in.json");
        m_userPath = QStringLiteral("library/balloon-styles.user.json");
    }
}

void BalloonStyleLibrary::clear()
{
    m_builtIn.clear();
    m_user.clear();
    m_styles.clear();
}

void BalloonStyleLibrary::load()
{
    clear();
    ensureBuiltInFileSeeded();
    loadBuiltIn();
    loadUser();
    merge();
}

void BalloonStyleLibrary::merge()
{
    m_styles = m_builtIn;
    for (const BalloonStyle &u : std::as_const(m_user)) {
        bool replaced = false;
        for (int i = 0; i < m_styles.size(); ++i) {
            if (m_styles[i].id == u.id) {
                m_styles[i] = u;
                replaced = true;
                break;
            }
        }
        if (!replaced) {
            m_styles.append(u);
        }
    }
    std::sort(m_styles.begin(), m_styles.end(), [](const BalloonStyle &a, const BalloonStyle &b) {
        if (a.category != b.category) {
            return a.category < b.category;
        }
        if (a.source != b.source) {
            return a.source < b.source;
        }
        return a.name < b.name;
    });
}

void BalloonStyleLibrary::ensureBuiltInFileSeeded()
{
    if (m_builtInPath.isEmpty()) {
        return;
    }
    QDir().mkpath(QFileInfo(m_builtInPath).absolutePath());

    if (QFile::exists(m_builtInPath)) {
        return;
    }

    const QString sourcePath = QStringLiteral(":/library/balloon-styles.built-in.json");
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
            QStringLiteral("BalloonStyleLibrary: built-in resource missing at %1").arg(sourcePath));
    }
}

void BalloonStyleLibrary::loadBuiltIn()
{
    QFile f(m_builtInPath);
    if (!f.open(QIODevice::ReadOnly)) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("BalloonStyleLibrary: built-in load failed (%1)").arg(f.errorString()));
        return;
    }
    const QByteArray payload = f.readAll();
    f.close();

    QJsonParseError perr;
    const QJsonDocument doc = QJsonDocument::fromJson(payload, &perr);
    if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
        StudioLog::writeLine(StudioLog::Level::Error,
            QStringLiteral("BalloonStyleLibrary: built-in parse error: %1").arg(perr.errorString()));
        return;
    }
    const QJsonArray arr = doc.object().value(QStringLiteral("styles")).toArray();
    m_builtIn.clear();
    for (const QJsonValue &v : arr) {
        BalloonStyle s = styleFromJson(v.toObject());
        s.source = BalloonStyleSource::BuiltIn;
        m_builtIn.append(s);
    }
}

void BalloonStyleLibrary::loadUser()
{
    QFile f(m_userPath);
    if (!f.open(QIODevice::ReadOnly)) {
        return;
    }
    const QByteArray payload = f.readAll();
    f.close();

    QJsonParseError perr;
    const QJsonDocument doc = QJsonDocument::fromJson(payload, &perr);
    if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
        StudioLog::writeLine(StudioLog::Level::Error,
            QStringLiteral("BalloonStyleLibrary: user parse error: %1").arg(perr.errorString()));
        return;
    }
    const QJsonArray arr = doc.object().value(QStringLiteral("styles")).toArray();
    m_user.clear();
    for (const QJsonValue &v : arr) {
        BalloonStyle s = styleFromJson(v.toObject());
        s.source = BalloonStyleSource::User;
        m_user.append(s);
    }
}

void BalloonStyleLibrary::writeUser()
{
    if (m_userPath.isEmpty()) {
        return;
    }
    QDir().mkpath(QFileInfo(m_userPath).absolutePath());
    QJsonArray arr;
    for (const BalloonStyle &s : std::as_const(m_user)) {
        arr.append(styleToJson(s));
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("styles"), arr);
    QJsonDocument doc(root);
    QFile f(m_userPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        StudioLog::writeLine(StudioLog::Level::Error,
            QStringLiteral("BalloonStyleLibrary: user write failed (%1)").arg(f.errorString()));
        return;
    }
    f.write(doc.toJson(QJsonDocument::Indented));
    f.close();
}

QJsonObject BalloonStyleLibrary::styleToJson(const BalloonStyle &s) const
{
    QJsonObject obj;
    obj.insert(QStringLiteral("id"), s.id);
    obj.insert(QStringLiteral("name"), s.name);
    obj.insert(QStringLiteral("category"), s.category);
    obj.insert(QStringLiteral("source"), s.source == BalloonStyleSource::User ? QStringLiteral("User") : QStringLiteral("BuiltIn"));
    obj.insert(QStringLiteral("tags"), QJsonArray::fromStringList(s.tags));
    obj.insert(QStringLiteral("shape"), shapeToString(s.shape));
    obj.insert(QStringLiteral("borderWidth"), s.borderWidth);
    obj.insert(QStringLiteral("cornerRadius"), s.cornerRadius);
    obj.insert(QStringLiteral("tailPosition"), tailPositionToString(s.tailPosition));
    obj.insert(QStringLiteral("tailSize"), s.tailSize);
    obj.insert(QStringLiteral("dashed"), s.dashed);
    obj.insert(QStringLiteral("fillColor"), s.fillColor);
    obj.insert(QStringLiteral("borderColor"), s.borderColor);
    obj.insert(QStringLiteral("createdAt"), s.createdAt.toString(Qt::ISODate));
    return obj;
}

BalloonStyle BalloonStyleLibrary::styleFromJson(const QJsonObject &obj) const
{
    BalloonStyle s;
    s.id = obj.value(QStringLiteral("id")).toString();
    s.name = obj.value(QStringLiteral("name")).toString();
    s.category = obj.value(QStringLiteral("category")).toString();
    const QString src = obj.value(QStringLiteral("source")).toString();
    s.source = (src == QLatin1String("User")) ? BalloonStyleSource::User : BalloonStyleSource::BuiltIn;
    const QJsonArray tagArr = obj.value(QStringLiteral("tags")).toArray();
    for (const QJsonValue &tv : tagArr) {
        s.tags.append(tv.toString());
    }
    s.shape = parseShape(obj.value(QStringLiteral("shape")).toString());
    s.borderWidth = obj.value(QStringLiteral("borderWidth")).toDouble(0.004);
    s.cornerRadius = obj.value(QStringLiteral("cornerRadius")).toDouble(0.02);
    s.tailPosition = parseTailPosition(obj.value(QStringLiteral("tailPosition")).toString());
    s.tailSize = obj.value(QStringLiteral("tailSize")).toDouble(0.08);
    s.dashed = obj.value(QStringLiteral("dashed")).toBool(false);
    s.fillColor = obj.value(QStringLiteral("fillColor")).toString(QStringLiteral("white"));
    s.borderColor = obj.value(QStringLiteral("borderColor")).toString(QStringLiteral("black"));
    s.createdAt = QDateTime::fromString(obj.value(QStringLiteral("createdAt")).toString(), Qt::ISODate);
    return s;
}

QList<BalloonStyle> BalloonStyleLibrary::byCategory(const QString &category) const
{
    if (category.isEmpty() || category == QStringLiteral("All")) {
        return m_styles;
    }
    QList<BalloonStyle> result;
    for (const BalloonStyle &s : m_styles) {
        if (s.category == category) {
            result.append(s);
        }
    }
    return result;
}

QList<BalloonStyle> BalloonStyleLibrary::search(const QString &query, const QString &category) const
{
    const QString q = query.toLower();
    QList<BalloonStyle> result;
    for (const BalloonStyle &s : m_styles) {
        if (!category.isEmpty() && category != QStringLiteral("All") && s.category != category) {
            continue;
        }
        if (q.isEmpty()) {
            result.append(s);
            continue;
        }
        if (s.name.toLower().contains(q)
            || s.id.toLower().contains(q)
            || s.category.toLower().contains(q)
            || s.tags.join(QLatin1Char(' ')).toLower().contains(q)) {
            result.append(s);
        }
    }
    return result;
}

QStringList BalloonStyleLibrary::categories() const
{
    QSet<QString> set;
    for (const BalloonStyle &s : m_styles) {
        if (!s.category.isEmpty()) {
            set.insert(s.category);
        }
    }
    QStringList list = set.values();
    std::sort(list.begin(), list.end());
    return list;
}

const BalloonStyle *BalloonStyleLibrary::byId(const QString &id) const
{
    for (const BalloonStyle &s : m_styles) {
        if (s.id == id) {
            return &s;
        }
    }
    return nullptr;
}

QString BalloonStyleLibrary::nextCustomId(const QString &baseName) const
{
    const QString slug = slugify(baseName);
    QSet<QString> existing;
    for (const BalloonStyle &s : m_builtIn) existing.insert(s.id);
    for (const BalloonStyle &s : m_user) existing.insert(s.id);
    QString candidate = QStringLiteral("user-") + slug;
    if (!existing.contains(candidate)) {
        return candidate;
    }
    for (int i = 2; i < 1000; ++i) {
        candidate = QStringLiteral("user-") + slug + QStringLiteral("-%1").arg(i);
        if (!existing.contains(candidate)) {
            return candidate;
        }
    }
    return candidate;
}

BalloonStyle BalloonStyleLibrary::saveAsCustom(const BalloonStyle &source, const QString &name, const QStringList &tags)
{
    BalloonStyle s = source;
    s.id = nextCustomId(name);
    s.name = name;
    s.tags = tags;
    s.source = BalloonStyleSource::User;
    s.createdAt = QDateTime::currentDateTime();

    for (int i = 0; i < m_user.size(); ++i) {
        if (m_user[i].id == s.id) {
            m_user[i] = s;
            writeUser();
            merge();
            return s;
        }
    }
    m_user.append(s);
    writeUser();
    merge();
    return s;
}

bool BalloonStyleLibrary::removeCustom(const QString &id)
{
    for (int i = 0; i < m_user.size(); ++i) {
        if (m_user[i].id == id) {
            m_user.removeAt(i);
            writeUser();
            merge();
            return true;
        }
    }
    return false;
}

void BalloonStyleLibrary::clearUserLibrary()
{
    m_user.clear();
    writeUser();
    merge();
}
