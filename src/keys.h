#pragma once
#include "native.h"

struct Combo {
    enum Mod { Ctrl = 1, Shift = 2, Alt = 4, Super = 8 };
    int mods = 0;
    /// 0 for a tap of the Win key alone.
    DWORD key = 0;
    bool operator==(const Combo&) const = default;
    bool isValid() const { return key || mods == Super; }
    static Combo parse(const QString& text);
};

/// Presses "Ctrl+K Ctrl+C" in the window in front.
bool pressKeys(const QString& text);

/// The keyboard and mouse hooks. They run on a thread of their own, a busy shell must not slow down typing.
class Hooks : public QObject {
    Q_OBJECT
public:
    static Hooks* instance();
    int add(const Combo& combo);
    void remove(int id);

Q_SIGNALS:
    void down(int id);
    void up(int id);
    /// A mouse button, at a place in physical pixels. Only while someone listens.
    void pressed(QPoint at);
    /// Some character. Not told which.
    void typed();

protected:
    void connectNotify(const QMetaMethod& signal) override;
    void disconnectNotify(const QMetaMethod& signal) override;

private:
    Hooks();
    void mouse(bool wanted);
    static LRESULT CALLBACK keyboard(int code, WPARAM w, LPARAM l);
    static LRESULT CALLBACK mouseProc(int code, WPARAM w, LPARAM l);

    struct Entry {
        int id;
        Combo combo;
    };
    QReadWriteLock m_lock;
    QList<Entry> m_entries;
    int m_next = 1;
    DWORD m_thread = 0;
    bool m_mouse = false;
};

/// A key combination that works in every program. Also ones Windows uses, such as "Super+V", and "Super" alone.
class GlobalShortcut : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ELEMENT
    Q_PROPERTY(QString keys READ keys WRITE setKeys NOTIFY keysChanged)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool isPressed READ isPressed NOTIFY isPressedChanged)
    Q_PROPERTY(QString name MEMBER m_name)
    Q_PROPERTY(QString description MEMBER m_description)

public:
    explicit GlobalShortcut(QObject* parent = nullptr);
    ~GlobalShortcut() override;
    QString keys() const { return m_keys; }
    void setKeys(const QString& keys);
    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    bool isPressed() const { return m_pressed; }
    void classBegin() override {}
    void componentComplete() override;

Q_SIGNALS:
    void pressed();
    void released();
    void keysChanged();
    void enabledChanged();
    void isPressedChanged();

private:
    void update();
    QString m_keys, m_name, m_description;
    int m_id = 0;
    bool m_enabled = true, m_pressed = false, m_complete = false;
};

/// Tells that something is typed, in any program. It doesn't know what.
class TypingMonitor : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool enabled MEMBER m_enabled NOTIFY enabledChanged)

public:
    explicit TypingMonitor(QObject* parent = nullptr) : QObject(parent) {
        connect(Hooks::instance(), &Hooks::typed, this, [this] {
            if (m_enabled) Q_EMIT typed();
        });
    }

Q_SIGNALS:
    void typed();
    void enabledChanged();

private:
    bool m_enabled = true;
};

/// The keyboard layouts, and keys pressed for the user.
class Keyboard : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    SHARED_SINGLETON(Keyboard)
    /// Of the window in front, such as "English (United States)".
    Q_PROPERTY(QString name READ name NOTIFY changed)
    /// Its country, such as "us".
    Q_PROPERTY(QString code READ code NOTIFY changed)
    /// All that are installed, each with `name` and `code`.
    Q_PROPERTY(QVariantList layouts READ layouts NOTIFY changed)

public:
    QString name() const;
    QString code() const;
    QVariantList layouts() const;
    /// Holds a key down by its scan code. Those with a prefix start with 0xE0, such as 0xE05B.
    Q_INVOKABLE void press(int scanCode) const { send(scanCode, true); }
    Q_INVOKABLE void release(int scanCode) const { send(scanCode, false); }

Q_SIGNALS:
    void changed();

private:
    static void send(int scanCode, bool down);
    HKL m_now = nullptr;
    QList<HKL> m_all;
    QTimer m_timer;
};
