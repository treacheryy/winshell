#pragma once
#include "native.h"
#include "screens.h"

/// Still pictures of the screens, and what is on them.
class Snapshot : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    SHARED_SINGLETON(Snapshot)

public:
    /// Saves a whole screen as a picture. The folder is made if needed.
    Q_INVOKABLE bool save(ShellScreen* screen, const QString& file) const;
    /// Cuts a part out of a picture, in its pixels. Without a file to save to it goes to the clipboard.
    Q_INVOKABLE bool crop(const QString& picture, const QRect& area, const QString& file = {}) const;
    /// Saves the picture on the clipboard. False when there's none.
    Q_INVOKABLE bool paste(const QString& file) const;
    /// The colour at a place on the screens.
    Q_INVOKABLE QColor colorAt(qreal x, qreal y) const;
};

/// Finds text in a picture, in the languages installed in Windows.
class TextReader : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    /// Each with `text`, `x`, `y`, `width` and `height`, in the pixels of the picture.
    Q_PROPERTY(QVariantList lines READ lines NOTIFY finished)
    Q_PROPERTY(QString text READ text NOTIFY finished)

public:
    using QObject::QObject;
    bool running() const { return m_running; }
    QVariantList lines() const { return m_lines; }
    QString text() const;
    /// An empty area is the whole picture.
    Q_INVOKABLE void read(const QString& picture, const QRect& area = {});

Q_SIGNALS:
    void runningChanged();
    void finished();

private:
    QVariantList m_lines;
    bool m_running = false;
};
