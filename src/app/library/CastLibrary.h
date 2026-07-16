#pragma once

#include "../DocumentModel.h"

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

class CastLibrary : public QObject
{
    Q_OBJECT
public:
    explicit CastLibrary(QObject *parent = nullptr);

    void load();
    void ensureBuiltInFileSeeded();

    const QList<CastLibraryEntry> &all() const { return m_entries; }
    int count() const { return m_entries.size(); }

    QList<CastLibraryEntry> byCategory(const QString &category) const;
    QList<CastLibraryEntry> search(const QString &query, const QString &category) const;
    QStringList categories() const;

    const CastLibraryEntry *byId(const QString &id) const;

    CastLibraryEntry saveAsCustom(const CastLibraryEntry &source, const QString &name, const QStringList &tags);
    bool removeCustom(const QString &id);

    QString libraryDirectory() const;
    QString builtInFilePath() const;
    QString userFilePath() const;

private:
    void loadBuiltIn();
    void loadUser();
    void saveUser() const;
    void mergeIntoEntries();

    QJsonObject entryToJson(const CastLibraryEntry &e) const;
    CastLibraryEntry entryFromJson(const QJsonObject &obj) const;

    QList<CastLibraryEntry> m_builtIn;
    QList<CastLibraryEntry> m_user;
    QList<CastLibraryEntry> m_entries;
};
