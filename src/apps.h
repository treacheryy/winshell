#pragma once
#include "model.h"
#include "native.h"

/// Address for Image of the icon of a file, a program or an app id. One in the `icons` folder of the shell goes first, by any of the names.
QString iconUrl(const QString& name, const QStringList& alsoNamed = {});

/// Behind image://icon/.
class IconProvider : public QQuickImageProvider {
public:
    IconProvider() : QQuickImageProvider(Image, ForceAsynchronousImageLoading) {}
    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;
};

/// Something in the start menu.
class DesktopEntry : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("In DesktopEntries.applications")
    Q_PROPERTY(QString id MEMBER id CONSTANT)
    Q_PROPERTY(QString name MEMBER name CONSTANT)
    /// For Winshell.iconPath().
    Q_PROPERTY(QString icon MEMBER id CONSTANT)
    /// The program behind it. Empty for apps from the store.
    Q_PROPERTY(QString path MEMBER path CONSTANT)
    // What entries on Linux have and those of Windows don't.
    Q_PROPERTY(QString comment READ none CONSTANT)
    Q_PROPERTY(QString genericName READ none CONSTANT)
    Q_PROPERTY(QStringList categories READ nothing CONSTANT)
    Q_PROPERTY(QStringList keywords READ nothing CONSTANT)
    Q_PROPERTY(QStringList actions READ nothing CONSTANT)
    Q_PROPERTY(bool runInTerminal READ no CONSTANT)
    Q_PROPERTY(bool noDisplay READ no CONSTANT)

public:
    using QObject::QObject;
    QString id, name, path;
    QString none() const { return {}; }
    QStringList nothing() const { return {}; }
    bool no() const { return false; }
    Q_INVOKABLE void execute() const;
    Q_INVOKABLE void executeAsAdmin() const;
};

/// As Windows tells it, on any thread.
struct FoundApp {
    QString id, name, path;
};

/// What the start menu lists.
class DesktopEntries : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    SHARED_SINGLETON(DesktopEntries)
    /// By name.
    Q_PROPERTY(ObjectModel* applications READ applications CONSTANT)

public:
    ObjectModel* applications() { return finish(), &m_model; }
    Q_INVOKABLE DesktopEntry* byId(const QString& id) const;
    /// By id, name or the file of the program, such as `appId` of a window.
    Q_INVOKABLE DesktopEntry* heuristicLookup(const QString& name) const;
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void applicationsChanged();

private:
    void take(const QList<FoundApp>& found);
    /// Waits for the first list, so nothing at the start finds an empty one.
    void finish() const;
    mutable std::future<QList<FoundApp>> m_first;
    ObjectModel m_model;
    QFileSystemWatcher m_watcher;
    QTimer m_later;
};
