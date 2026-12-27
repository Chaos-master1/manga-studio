#pragma once

#include "../DocumentModel.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QDateTime>
#include <QHash>
#include <QList>

class QJsonObject;
class QJsonArray;

class ScreentoneLibrary : public QObject
{
    Q_OBJECT
public:
    explicit ScreentoneLibrary(QObject *parent = nullptr);
    ~ScreentoneLibrary() override = default;

    void load();
    void clear();
    void copyStylesFrom(const ScreentoneLibrary &other) { m_styles = other.m_styles; }

    int count() const { return m_styles.size(); }
    const QList<ScreentoneStyle> &all() const { return m_styles; }
    QList<ScreentoneStyle> byCategory(const QString &category) const;
    QList<ScreentoneStyle> search(const QString &query, const QString &category) const;
    QStringList categories() const;
    const ScreentoneStyle *byId(const QString &id) const;

    ScreentoneStyle saveAsCustom(const ScreentoneStyle &source, const QString &name, const QStringList &tags);
    bool removeCustom(const QString &id);
    void clearUserLibrary();

    QString userLibraryPath() const { return m_userPath; }
    QString builtInPath() const { return m_builtInPath; }

private:
    void ensureBuiltInFileSeeded();
    void loadBuiltIn();
    void loadUser();
    void writeUser();
    void merge();
    QJsonObject styleToJson(const ScreentoneStyle &s) const;
    ScreentoneStyle styleFromJson(const QJsonObject &obj) const;
    QString nextCustomId(const QString &baseName) const;

    QString m_builtInPath;
    QString m_userPath;
    QList<ScreentoneStyle> m_builtIn;
    QList<ScreentoneStyle> m_user;
    QList<ScreentoneStyle> m_styles;
};
