#include "ScreentoneLibrary.h"
#include "../core/log/StudioLog.h"

#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QSet>
#include <algorithm>

namespace {

ScreentonePattern parsePattern(const QString &s)
{
    if (s == QLatin1String("dots")) return ScreentonePattern::Dots;
    if (s == QLatin1String("hatch")) return ScreentonePattern::Hatch;
    if (s == QLatin1String("cross-hatch")) return ScreentonePattern::CrossHatch;
    if (s == QLatin1String("noise")) return ScreentonePattern::Noise;
    if (s == QLatin1String("lines")) return ScreentonePattern::Lines;
    if (s == QLatin1String("bricks")) return ScreentonePattern::Bricks;
    if (s == QLatin1String("stars")) return ScreentonePattern::Stars;
    if (s == QLatin1String("gradient")) return ScreentonePattern::Gradient;
    if (s == QLatin1String("wave")) return ScreentonePattern::Wave;
    if (s == QLatin1String("mesh")) return ScreentonePattern::Mesh;
    if (s == QLatin1String("lizard")) return ScreentonePattern::Lizard;
    if (s == QLatin1String("stipple")) return ScreentonePattern::Stipple;
    if (s == QLatin1String("zip")) return ScreentonePattern::Zip;
    if (s == QLatin1String("sunburst")) return ScreentonePattern::Sunburst;
    if (s == QLatin1String("sponge")) return ScreentonePattern::Sponge;
    return ScreentonePattern::Dots;
}

QString patternToString(ScreentonePattern p)
{
    switch (p) {
        case ScreentonePattern::Dots: return QStringLiteral("dots");
        case ScreentonePattern::Hatch: return QStringLiteral("hatch");
        case ScreentonePattern::CrossHatch: return QStringLiteral("cross-hatch");
        case ScreentonePattern::Noise: return QStringLiteral("noise");
        case ScreentonePattern::Lines: return QStringLiteral("lines");
        case ScreentonePattern::Bricks: return QStringLiteral("bricks");
        case ScreentonePattern::Stars: return QStringLiteral("stars");
        case ScreentonePattern::Gradient: return QStringLiteral("gradient");
        case ScreentonePattern::Wave: return QStringLiteral("wave");
        case ScreentonePattern::Mesh: return QStringLiteral("mesh");
        case ScreentonePattern::Lizard: return QStringLiteral("lizard");
        case ScreentonePattern::Stipple: return QStringLiteral("stipple");
        case ScreentonePattern::Zip: return QStringLiteral("zip");
        case ScreentonePattern::Sunburst: return QStringLiteral("sunburst");
        case ScreentonePattern::Sponge: return QStringLiteral("sponge");
    }
    return QStringLiteral("dots");
}

QString slugify(const QString &input)
{
    QString result;
    result.reserve(input.size());
    for (QChar c : input) {
        if (c.isLetterOrNumber()) result.append(c.toLower());
        else if (c.isSpace() || c == QLatin1Char('-') || c == QLatin1Char('_')) {
            if (!result.endsWith(QLatin1Char('-'))) result.append(QLatin1Char('-'));
        }
    }
    while (result.endsWith(QLatin1Char('-'))) result.chop(1);
    if (result.isEmpty()) result = QStringLiteral("custom");
    return result;
}

} // namespace

ScreentoneLibrary::ScreentoneLibrary(QObject *parent)
    : QObject(parent)
{
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (!appData.isEmpty()) {
        m_builtInPath = QDir(appData).filePath(QStringLiteral("library/screentones.built-in.json"));
        m_userPath = QDir(appData).filePath(QStringLiteral("library/screentones.user.json"));
    } else {
        m_builtInPath = QStringLiteral("library/screentones.built-in.json");
        m_userPath = QStringLiteral("library/screentones.user.json");
    }
}

void ScreentoneLibrary::clear()
{
    m_builtIn.clear();
    m_user.clear();
    m_styles.clear();
}

void ScreentoneLibrary::load()
{
    clear();
    ensureBuiltInFileSeeded();
    loadBuiltIn();
    loadUser();
    merge();
}

void ScreentoneLibrary::merge()
{
    m_styles = m_builtIn;
    for (const ScreentoneStyle &u : std::as_const(m_user)) {
        bool replaced = false;
        for (int i = 0; i < m_styles.size(); ++i) {
            if (m_styles[i].id == u.id) {
                m_styles[i] = u;
                replaced = true;
                break;
            }
        }
        if (!replaced) m_styles.append(u);
    }
    std::sort(m_styles.begin(), m_styles.end(), [](const ScreentoneStyle &a, const ScreentoneStyle &b) {
        if (a.category != b.category) return a.category < b.category;
        if (a.source != b.source) return a.source < b.source;
        return a.name < b.name;
    });
}

void ScreentoneLibrary::ensureBuiltInFileSeeded()
{
    if (m_builtInPath.isEmpty()) return;
    QDir().mkpath(QFileInfo(m_builtInPath).absolutePath());
    if (QFile::exists(m_builtInPath)) return;

    const QString sourcePath = QStringLiteral(":/library/screentones.built-in.json");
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
            QStringLiteral("ScreentoneLibrary: built-in resource missing at %1").arg(sourcePath));
    }
}

void ScreentoneLibrary::loadBuiltIn()
{
    QFile f(m_builtInPath);
    if (!f.open(QIODevice::ReadOnly)) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("ScreentoneLibrary: built-in load failed (%1)").arg(f.errorString()));
        return;
    }
    const QByteArray payload = f.readAll();
    f.close();
    QJsonParseError perr;
    const QJsonDocument doc = QJsonDocument::fromJson(payload, &perr);
    if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
        StudioLog::writeLine(StudioLog::Level::Error,
            QStringLiteral("ScreentoneLibrary: built-in parse error: %1").arg(perr.errorString()));
        return;
    }
    const QJsonArray arr = doc.object().value(QStringLiteral("styles")).toArray();
    m_builtIn.clear();
    for (const QJsonValue &v : arr) {
        ScreentoneStyle s = styleFromJson(v.toObject());
        s.source = ScreentoneStyleSource::BuiltIn;
        m_builtIn.append(s);
    }
}

void ScreentoneLibrary::loadUser()
{
    QFile f(m_userPath);
    if (!f.open(QIODevice::ReadOnly)) return;
    const QByteArray payload = f.readAll();
    f.close();
    QJsonParseError perr;
    const QJsonDocument doc = QJsonDocument::fromJson(payload, &perr);
    if (perr.error != QJsonParseError::NoError || !doc.isObject()) return;
    const QJsonArray arr = doc.object().value(QStringLiteral("styles")).toArray();
    m_user.clear();
    for (const QJsonValue &v : arr) {
        ScreentoneStyle s = styleFromJson(v.toObject());
        s.source = ScreentoneStyleSource::User;
        m_user.append(s);
    }
}

void ScreentoneLibrary::writeUser()
{
    if (m_userPath.isEmpty()) return;
    QDir().mkpath(QFileInfo(m_userPath).absolutePath());
    QJsonArray arr;
    for (const ScreentoneStyle &s : std::as_const(m_user)) arr.append(styleToJson(s));
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("styles"), arr);
    QFile f(m_userPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return;
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    f.close();
}

QJsonObject ScreentoneLibrary::styleToJson(const ScreentoneStyle &s) const
{
    QJsonObject obj;
    obj.insert(QStringLiteral("id"), s.id);
    obj.insert(QStringLiteral("name"), s.name);
    obj.insert(QStringLiteral("category"), s.category);
    obj.insert(QStringLiteral("source"), s.source == ScreentoneStyleSource::User ? QStringLiteral("User") : QStringLiteral("BuiltIn"));
    obj.insert(QStringLiteral("tags"), QJsonArray::fromStringList(s.tags));
    obj.insert(QStringLiteral("pattern"), patternToString(s.pattern));
    obj.insert(QStringLiteral("density"), s.density);
    obj.insert(QStringLiteral("angle"), s.angle);
    obj.insert(QStringLiteral("scale"), s.scale);
    obj.insert(QStringLiteral("color"), s.color);
    obj.insert(QStringLiteral("createdAt"), s.createdAt.toString(Qt::ISODate));
    return obj;
}

ScreentoneStyle ScreentoneLibrary::styleFromJson(const QJsonObject &obj) const
{
    ScreentoneStyle s;
    s.id = obj.value(QStringLiteral("id")).toString();
    s.name = obj.value(QStringLiteral("name")).toString();
    s.category = obj.value(QStringLiteral("category")).toString();
    const QString src = obj.value(QStringLiteral("source")).toString();
    s.source = (src == QLatin1String("User")) ? ScreentoneStyleSource::User : ScreentoneStyleSource::BuiltIn;
    const QJsonArray tagArr = obj.value(QStringLiteral("tags")).toArray();
    for (const QJsonValue &tv : tagArr) s.tags.append(tv.toString());
    s.pattern = parsePattern(obj.value(QStringLiteral("pattern")).toString());
    s.density = obj.value(QStringLiteral("density")).toDouble(0.5);
    s.angle = obj.value(QStringLiteral("angle")).toDouble(0.0);
    s.scale = obj.value(QStringLiteral("scale")).toDouble(1.0);
    s.color = obj.value(QStringLiteral("color")).toString(QStringLiteral("#1a1410"));
    s.createdAt = QDateTime::fromString(obj.value(QStringLiteral("createdAt")).toString(), Qt::ISODate);
    return s;
}

QList<ScreentoneStyle> ScreentoneLibrary::byCategory(const QString &category) const
{
    if (category.isEmpty() || category == QStringLiteral("All")) return m_styles;
    QList<ScreentoneStyle> result;
    for (const ScreentoneStyle &s : m_styles) if (s.category == category) result.append(s);
    return result;
}

QList<ScreentoneStyle> ScreentoneLibrary::search(const QString &query, const QString &category) const
{
    const QString q = query.toLower();
    QList<ScreentoneStyle> result;
    for (const ScreentoneStyle &s : m_styles) {
        if (!category.isEmpty() && category != QStringLiteral("All") && s.category != category) continue;
        if (q.isEmpty()) { result.append(s); continue; }
        if (s.name.toLower().contains(q)
            || s.id.toLower().contains(q)
            || s.category.toLower().contains(q)
            || s.tags.join(QLatin1Char(' ')).toLower().contains(q)) {
            result.append(s);
        }
    }
    return result;
}

QStringList ScreentoneLibrary::categories() const
{
    QSet<QString> set;
    for (const ScreentoneStyle &s : m_styles) if (!s.category.isEmpty()) set.insert(s.category);
    QStringList list = set.values();
    std::sort(list.begin(), list.end());
    return list;
}

const ScreentoneStyle *ScreentoneLibrary::byId(const QString &id) const
{
    for (const ScreentoneStyle &s : m_styles) if (s.id == id) return &s;
    return nullptr;
}

QString ScreentoneLibrary::nextCustomId(const QString &baseName) const
{
    const QString slug = slugify(baseName);
    QSet<QString> existing;
    for (const ScreentoneStyle &s : m_builtIn) existing.insert(s.id);
    for (const ScreentoneStyle &s : m_user) existing.insert(s.id);
    QString candidate = QStringLiteral("user-") + slug;
    if (!existing.contains(candidate)) return candidate;
    for (int i = 2; i < 1000; ++i) {
        candidate = QStringLiteral("user-") + slug + QStringLiteral("-%1").arg(i);
        if (!existing.contains(candidate)) return candidate;
    }
    return candidate;
}

ScreentoneStyle ScreentoneLibrary::saveAsCustom(const ScreentoneStyle &source, const QString &name, const QStringList &tags)
{
    ScreentoneStyle s = source;
    s.id = nextCustomId(name);
    s.name = name;
    s.tags = tags;
    s.source = ScreentoneStyleSource::User;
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

bool ScreentoneLibrary::removeCustom(const QString &id)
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

void ScreentoneLibrary::clearUserLibrary()
{
    m_user.clear();
    writeUser();
    merge();
}
