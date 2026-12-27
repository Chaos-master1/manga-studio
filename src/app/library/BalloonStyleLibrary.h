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

class BalloonStyleLibrary : public QObject
{
    Q_OBJECT
public:
    explicit BalloonStyleLibrary(QObject *parent = nullptr);
    ~BalloonStyleLibrary() override = default;

    void load();
    void clear();
    void copyStylesFrom(const BalloonStyleLibrary &other) { m_styles = other.m_styles; }

    int count() const { return m_styles.size(); }
    const QList<BalloonStyle> &all() const { return m_styles; }
    QList<BalloonStyle> byCategory(const QString &category) const;
    QList<BalloonStyle> search(const QString &query, const QString &category) const;
    QStringList categories() const;
    const BalloonStyle *byId(const QString &id) const;

    BalloonStyle saveAsCustom(const BalloonStyle &source, const QString &name, const QStringList &tags);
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
    QJsonObject styleToJson(const BalloonStyle &s) const;
    BalloonStyle styleFromJson(const QJsonObject &obj) const;
    QString nextCustomId(const QString &baseName) const;

    QString m_builtInPath;
    QString m_userPath;
    QList<BalloonStyle> m_builtIn;
    QList<BalloonStyle> m_user;
    QList<BalloonStyle> m_styles;
};
