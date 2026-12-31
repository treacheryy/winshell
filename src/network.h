#pragma once
#include "model.h"
#include "native.h"

/// A Wi-Fi network in reach.
class WifiNetwork : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("In Network.networks")
    Q_PROPERTY(QString name READ name CONSTANT)
    /// 0 to 1.
    Q_PROPERTY(qreal signalStrength READ signal NOTIFY changed)
    /// Needs a password.
    Q_PROPERTY(bool secure READ secure NOTIFY changed)
    /// Windows has the password.
    Q_PROPERTY(bool known READ known NOTIFY changed)
    Q_PROPERTY(bool connected READ connected NOTIFY changed)

public:
    struct Data {
        QString name;
        QByteArray ssid;
        qreal signal = 0;
        bool secure = false, known = false, connected = false, wpa3 = false;
        bool operator==(const Data&) const = default;
    };
    WifiNetwork(const Data& data, QObject* parent) : QObject(parent), m_data(data) {}
    QString name() const { return m_data.name; }
    qreal signal() const { return m_data.signal; }
    bool secure() const { return m_data.secure; }
    bool known() const { return m_data.known; }
    bool connected() const { return m_data.connected; }
    const Data& data() const { return m_data; }
    void update(const Data& data);

    /// The password is only needed for a network that isn't known.
    Q_INVOKABLE void connect(const QString& password = {});
    Q_INVOKABLE void disconnect();
    Q_INVOKABLE void forget();

Q_SIGNALS:
    void changed();
    void connectionFailed(const QString& reason);

private:
    Data m_data;
};

/// The connection in use, and Wi-Fi.
class Network : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    SHARED_SINGLETON(Network)
    /// The one the traffic goes through.
    Q_PROPERTY(Type type READ type NOTIFY changed)
    /// Name of the Wi-Fi network or of the adapter.
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString address READ address NOTIFY changed)
    /// Whether it reaches the internet.
    Q_PROPERTY(bool online READ online NOTIFY changed)
    /// 0 to 1.
    Q_PROPERTY(qreal signalStrength READ signal NOTIFY changed)
    Q_PROPERTY(bool wifiAvailable READ wifiAvailable NOTIFY changed)
    Q_PROPERTY(bool wifiEnabled READ wifiEnabled WRITE setWifiEnabled NOTIFY changed)
    /// Strongest first. Windows gives none without permission for the location.
    Q_PROPERTY(ObjectModel* networks READ networks CONSTANT)

public:
    enum Type { None, Ethernet, Wifi, Other };
    Q_ENUM(Type)
    Type type() const { return m_now.type; }
    QString name() const { return m_now.name; }
    QString address() const { return m_now.address; }
    bool online() const { return m_now.online; }
    qreal signal() const { return m_now.signal; }
    bool wifiAvailable() const { return m_now.wifi; }
    bool wifiEnabled() const { return m_now.enabled; }
    void setWifiEnabled(bool on);
    ObjectModel* networks() { return &m_model; }
    /// Looks for networks. Takes a few seconds.
    Q_INVOKABLE void scan();

Q_SIGNALS:
    void changed();

private:
    friend class WifiNetwork;
    struct Now {
        Type type = None;
        QString name, address;
        qreal signal = 0;
        bool online = false, wifi = false, enabled = false;
        bool operator==(const Now&) const = default;
    };
    void read();
    void failed(const QString& reason);
    Now m_now;
    ObjectModel m_model;
    HANDLE m_wlan = nullptr;
    GUID m_adapter{};
    QTimer m_later;
    QPointer<WifiNetwork> m_connecting;
};
