#pragma once
#include "model.h"
#include "native.h"

/// An icon a program put in the notification area.
class SystemTrayItem : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("In SystemTray.items")
    Q_PROPERTY(QString id READ id CONSTANT)
    Q_PROPERTY(QString path READ path CONSTANT)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString tooltipTitle READ title NOTIFY changed)
    Q_PROPERTY(QString icon READ icon NOTIFY changed)
    // For scripts written for Quickshell. The program draws the menu itself.
    Q_PROPERTY(SystemTrayItem* menu READ self CONSTANT)
    Q_PROPERTY(bool hasMenu READ hasMenu CONSTANT)
    Q_PROPERTY(bool onlyMenu READ onlyMenu CONSTANT)
    Q_PROPERTY(QString tooltipDescription READ none CONSTANT)
    Q_PROPERTY(int status READ status CONSTANT)

public:
    struct Data {
        HWND window = nullptr;
        UINT uid = 0, message = 0, version = 0;
        GUID guid{};
        QString tip;
        QImage image;
        bool hidden = false;
    };
    SystemTrayItem(const QString& id, QObject* parent) : QObject(parent), m_id(id) {}
    QString id() const { return m_id; }
    QString path() const { return processPath(processOf(m_data.window)); }
    QString title() const { return m_data.tip; }
    QString icon() const;
    SystemTrayItem* self() { return this; }
    bool hasMenu() const { return true; }
    bool onlyMenu() const { return false; }
    QString none() const { return {}; }
    int status() const { return 1; }
    void update(const Data& data);
    const Data& data() const { return m_data; }

    /// A left click. The program sees it at the cursor.
    Q_INVOKABLE void activate();
    /// A middle click.
    Q_INVOKABLE void secondaryActivate();
    /// A right click, which makes the program open its menu at the cursor.
    Q_INVOKABLE void openMenu();
    Q_INVOKABLE void display(QObject*, int, int) { openMenu(); }

Q_SIGNALS:
    void changed();

private:
    void send(UINT event);
    QString m_id;
    Data m_data;
    int m_revision = 0;
};

/// The notification area. Explorer keeps showing the icons in its own as well.
class SystemTray : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    SHARED_SINGLETON(SystemTray)
    Q_PROPERTY(ObjectModel* items READ items CONSTANT)

public:
    ObjectModel* items() { return &m_model; }

private:
    friend class TrayHost;
    void take(DWORD message, UINT flags, const SystemTrayItem::Data& data, bool hiding);
    void sweep();
    ObjectModel m_model;
    QHash<QString, SystemTrayItem*> m_known;
    QTimer m_sweep;
};

/// Behind image://tray/.
class TrayImageProvider : public QQuickImageProvider {
public:
    TrayImageProvider() : QQuickImageProvider(Image) {}
    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;
    static QHash<QString, QImage> images;
};
