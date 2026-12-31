#pragma once
#include "model.h"
#include "native.h"

/// A device that is paired, or was found while looking for them.
class BluetoothDevice : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("In Bluetooth.devices")
    Q_PROPERTY(QString id READ id CONSTANT)
    Q_PROPERTY(QString address READ address CONSTANT)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString deviceName READ name NOTIFY changed)
    Q_PROPERTY(bool connected READ connected NOTIFY changed)
    Q_PROPERTY(bool paired READ paired NOTIFY changed)
    Q_PROPERTY(bool batteryAvailable READ batteryAvailable NOTIFY changed)
    /// 0 to 1.
    Q_PROPERTY(qreal battery READ battery NOTIFY changed)

public:
    struct Data {
        QString id, address, name;
        bool connected = false, paired = false;
        /// Percent, or -1.
        int battery = -1;
        bool operator==(const Data&) const = default;
    };
    BluetoothDevice(const Data& data, QObject* parent) : QObject(parent), m_data(data) {}
    QString id() const { return m_data.id; }
    QString address() const { return m_data.address; }
    QString name() const { return m_data.name; }
    bool connected() const { return m_data.connected; }
    bool paired() const { return m_data.paired; }
    bool batteryAvailable() const { return m_data.battery >= 0; }
    qreal battery() const { return qMax(0, m_data.battery) / 100.0; }
    const Data& data() const { return m_data; }
    void update(const Data& data);

    /// Windows only lets programs connect headphones and speakers, others connect when they're switched on.
    Q_INVOKABLE void connect() { link(true); }
    Q_INVOKABLE void disconnect() { link(false); }
    Q_INVOKABLE void pair();
    /// Unpairs it.
    Q_INVOKABLE void forget();

Q_SIGNALS:
    void changed();

private:
    void link(bool on);
    Data m_data;
};

/// The Bluetooth radio of the PC.
class Bluetooth : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    SHARED_SINGLETON(Bluetooth)
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    /// Also lists devices that aren't paired while it's on.
    Q_PROPERTY(bool discovering READ discovering WRITE setDiscovering NOTIFY changed)
    /// Connected ones first.
    Q_PROPERTY(ObjectModel* devices READ devices CONSTANT)
    /// For scripts written for Quickshell.
    Q_PROPERTY(Bluetooth* defaultAdapter READ self CONSTANT)

public:
    bool available() const { return m_available; }
    bool enabled() const { return m_enabled; }
    void setEnabled(bool on);
    bool discovering() const { return m_discovering; }
    void setDiscovering(bool on);
    ObjectModel* devices() { return &m_model; }
    Bluetooth* self() { return this; }

Q_SIGNALS:
    void changed();

private:
    void radio(bool available, bool enabled);
    void watch();
    void publish();
    ObjectModel m_model;
    QHash<QString, BluetoothDevice::Data> m_found;
    QTimer m_later, m_batteries;
    std::shared_ptr<struct BluetoothWatch> m_watch;
    bool m_available = false, m_enabled = false, m_discovering = false;
};
