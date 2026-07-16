#pragma once

#include "../DocumentModel.h"

#include <QObject>
#include <QString>
#include <QStringList>

class PanelTemplateLibrary : public QObject
{
    Q_OBJECT

public:
    explicit PanelTemplateLibrary(QObject *parent = nullptr);

    void load();
    void saveUserLibrary();
    void clearUserLibrary();

    QList<PanelTemplate> all() const;
    const PanelTemplate *byId(const QString &id) const;
    QStringList categories() const;
    QStringList allTags() const;

    PanelTemplate saveAsCustom(const PanelTemplate &templateBase, const QString &newName, const QStringList &newTags);
    bool removeCustom(const QString &id);

    QString builtInPath() const;
    QString userPath() const;
    bool hasUserLibrary() const;
    int customCount() const;

Q_SIGNALS:
    void libraryChanged();

private:
    void ensureBuiltInFileSeeded();
    bool readJsonFile(const QString &path, QList<PanelTemplate> &outTemplates, PanelTemplateSource defaultSource, QString *errorMessage) const;
    PanelTemplate makeCustomFromBase(const PanelTemplate &base, const QString &newName, const QStringList &newTags) const;
    QJsonObject serializeTemplate(const PanelTemplate &templateEntry) const;
    PanelTemplate deserializeTemplate(const QJsonObject &json, PanelTemplateSource source) const;
    QString uniqueIdFromName(const QString &name) const;

    QString m_builtInPath;
    QString m_userPath;
    QList<PanelTemplate> m_templates;
};
