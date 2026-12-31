#pragma once
#include "native.h"

/// Pictures as icons, and the ones in the `icons` folder of the shell.
namespace pictures {
bool isPicture(const QString& file);
/// The first of these names, or a part of one, that has a file in the folder. Empty when there's none.
/// What is in a folder called symbols is only for `symbol`, a program with the same name doesn't get it.
QString find(const QStringList& names, const QString& symbol = {});
/// The folder is read again.
void forget();
/// `ink` takes the place of currentColor in an SVG.
QImage load(const QString& file, int side, const QColor& ink = Qt::black);
/// As .ico, or as .cur with the point it clicks with, from 0 to 1.
bool convert(const QString& picture, const QString& to, const QPointF& hotspot = {});
}

/// Icons and mouse pointers of Windows itself. They stay when the shell ends, reset() brings the old ones back.
class WindowsIcons : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    SHARED_SINGLETON(WindowsIcons)
    /// What was changed, with the picture it got.
    Q_PROPERTY(QVariantMap changed READ changed NOTIFY changedChanged)
    /// Things that go by name: "this pc", "recycle bin", "cursor arrow" and so on.
    Q_PROPERTY(QStringList names READ names CONSTANT)

public:
    QVariantMap changed() const;
    QStringList names() const;
    /// `target` is one of `names`, a shortcut, a folder, a drive such as "D:" or a file type such as ".txt". `picture` is an ico, svg, png, cur or ani. `hotspot` is the point a cursor clicks with, from 0 to 1.
    Q_INVOKABLE bool set(const QString& target, const QString& picture, const QPointF& hotspot = {});
    Q_INVOKABLE bool reset(const QString& target);
    Q_INVOKABLE void resetAll();

Q_SIGNALS:
    void changedChanged();

private:
    void save();
    QJsonObject m_state;
};
