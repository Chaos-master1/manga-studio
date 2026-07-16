#pragma once

#include "../DocumentModel.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QList>
#include <QJsonObject>

class SfxLibrary : public QObject
{
    Q_OBJECT
public:
    explicit SfxLibrary(QObject *parent = nullptr);

    void load();
    void ensureBuiltInFileSeeded();

    const QList<SfxStyle> &all() const { return m_styles; }
    int count() const { return m_styles.size(); }

    QList<SfxStyle> byCategory(const QString &category) const;
    QList<SfxStyle> search(const QString &query, const QString &category) const;
    QStringList categories() const;

    const SfxStyle *byId(const QString &id) const;

    SfxStyle saveAsCustom(const SfxStyle &source, const QString &name, const QStringList &tags);
    bool removeCustom(const QString &id);

    QString libraryDirectory() const;
    QString builtInFilePath() const;
    QString userFilePath() const;

private:
    void loadBuiltIn();
    void loadUser();
    void saveUser() const;
    void mergeIntoStyles();

    QJsonObject styleToJson(const SfxStyle &s) const;
    SfxStyle styleFromJson(const QJsonObject &obj) const;

    QList<SfxStyle> m_builtIn;
    QList<SfxStyle> m_user;
    QList<SfxStyle> m_styles;
};
