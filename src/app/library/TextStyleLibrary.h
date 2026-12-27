#pragma once

#include "../DocumentModel.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QList>
#include <QJsonObject>

class TextStyleLibrary : public QObject
{
    Q_OBJECT
public:
    explicit TextStyleLibrary(QObject *parent = nullptr);

    void load();
    void ensureBuiltInFileSeeded();
    void copyStylesFrom(const TextStyleLibrary &other) { m_styles = other.m_styles; }

    const QList<TextStyle> &all() const { return m_styles; }
    int count() const { return m_styles.size(); }

    QList<TextStyle> byCategory(const QString &category) const;
    QList<TextStyle> search(const QString &query, const QString &category) const;
    QStringList categories() const;

    const TextStyle *byId(const QString &id) const;

    TextStyle saveAsCustom(const TextStyle &source, const QString &name, const QStringList &tags);
    bool removeCustom(const QString &id);

    QString libraryDirectory() const;
    QString builtInFilePath() const;
    QString userFilePath() const;

private:
    void loadBuiltIn();
    void loadUser();
    void saveUser() const;
    void mergeIntoStyles();

    QJsonObject styleToJson(const TextStyle &s) const;
    TextStyle styleFromJson(const QJsonObject &obj) const;

    QList<TextStyle> m_builtIn;
    QList<TextStyle> m_user;
    QList<TextStyle> m_styles;
};
