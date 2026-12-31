#pragma once
#include "pch.h"

/// Runs `work` on the thread of `context`. Dropped if `context` is gone by then.
template <class F>
void queue(QObject* context, F&& work) {
    QMetaObject::invokeMethod(context, std::forward<F>(work), Qt::QueuedConnection);
}

QString errorText(HRESULT code);
QString className(HWND window);
DWORD processOf(HWND window);
QString processPath(DWORD pid);
/// Windows only lets the program with the last input take the foreground.
void takeForeground(HWND window);
void setExStyle(HWND window, DWORD add, DWORD remove);
/// The visible part, without the invisible resize borders.
RECT frameOf(HWND window);
QImage iconImage(HICON icon);
/// For the threads of Qt, which know nothing of COM.
void needCom(COINIT mode = COINIT_MULTITHREADED);

/// For singletons that live as long as the program and are seen by every engine.
#define SHARED_SINGLETON(Type)                                                    \
public:                                                                           \
    static Type* instance() {                                                     \
        static Type* one = new Type;                                              \
        return one;                                                               \
    }                                                                             \
    static Type* create(QQmlEngine*, QJSEngine*) {                                \
        QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership);       \
        return instance();                                                        \
    }                                                                             \
                                                                                  \
private:                                                                          \
    Type();

/// A hidden window for what Windows tells every top level window.
class Native : public QObject {
    Q_OBJECT
public:
    static Native* instance();
    HWND window() const { return m_window; }
    /// Not right after signing in, `taskbarCreated` comes once it's there.
    bool hasTaskbar() const { return m_taskbar; }

Q_SIGNALS:
    void workAreaChanged();
    void displaysChanged();
    void settingChanged(const QString& area);
    void taskbarCreated();
    void powerChanged();
    void lockedChanged(bool locked);

private:
    Native();
    static LRESULT CALLBACK proc(HWND window, UINT message, WPARAM w, LPARAM l);
    HWND m_window = nullptr, m_taskbar = nullptr;
};
