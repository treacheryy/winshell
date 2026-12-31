#pragma once
#include "native.h"

/// A monitor. Positions and sizes are in the pixels QML uses.
class ShellScreen : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("In Winshell.screens")
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QString model READ model CONSTANT)
    Q_PROPERTY(QString serialNumber READ serialNumber CONSTANT)
    Q_PROPERTY(bool primary READ primary NOTIFY geometryChanged)
    Q_PROPERTY(int x READ x NOTIFY geometryChanged)
    Q_PROPERTY(int y READ y NOTIFY geometryChanged)
    Q_PROPERTY(int width READ width NOTIFY geometryChanged)
    Q_PROPERTY(int height READ height NOTIFY geometryChanged)
    Q_PROPERTY(QRect workArea READ workArea NOTIFY workAreaChanged)
    Q_PROPERTY(qreal devicePixelRatio READ devicePixelRatio NOTIFY geometryChanged)
    Q_PROPERTY(qreal refreshRate READ refreshRate NOTIFY geometryChanged)
    /// A window covers all of it, such as a game.
    Q_PROPERTY(bool fullscreen READ fullscreen NOTIFY fullscreenChanged)
    /// 0 to 1, or -1 when the monitor can't be asked.
    Q_PROPERTY(qreal brightness READ brightness WRITE setBrightness NOTIFY brightnessChanged)

public:
    ShellScreen(QScreen* screen, QObject* parent);
    ~ShellScreen() override;
    QScreen* handle() const { return m_screen; }
    HMONITOR monitor() const;
    QString name() const { return m_name; }
    QString model() const { return m_model; }
    QString serialNumber() const { return m_serial; }
    bool primary() const { return m_screen && m_screen == QGuiApplication::primaryScreen(); }
    QRect geometry() const { return m_screen ? m_screen->geometry() : QRect(); }
    int x() const { return geometry().x(); }
    int y() const { return geometry().y(); }
    int width() const { return geometry().width(); }
    int height() const { return geometry().height(); }
    qreal devicePixelRatio() const { return m_screen ? m_screen->devicePixelRatio() : 1; }
    qreal refreshRate() const { return m_screen ? m_screen->refreshRate() : 0; }
    QRect workArea() const;
    /// In physical pixels.
    MONITORINFO info() const;
    bool fullscreen() const { return m_fullscreen; }
    void setFullscreen(bool fullscreen);
    qreal brightness();
    void setBrightness(qreal brightness);
    Q_INVOKABLE QString toString() const { return m_name; }

Q_SIGNALS:
    void geometryChanged();
    void workAreaChanged();
    void fullscreenChanged();
    void brightnessChanged();

private:
    class Dimmer;
    QPointer<QScreen> m_screen;
    QString m_name, m_model, m_serial;
    bool m_fullscreen = false;
    std::unique_ptr<Dimmer> m_dimmer;
    qreal m_brightness = -1;
};

class Screens : public QObject {
    Q_OBJECT
public:
    static Screens* instance();
    const QList<ShellScreen*>& all() const { return m_all; }
    ShellScreen* find(const QScreen* screen) const;
    ShellScreen* find(HMONITOR monitor) const;
    ShellScreen* primary() const;
    /// Between physical pixels and the coordinates QML sees.
    QRect toLogical(const RECT& rect) const;
    RECT toPhysical(const QRect& rect) const;

Q_SIGNALS:
    void changed();

private:
    Screens();
    void sync();
    QList<ShellScreen*> m_all;
};
