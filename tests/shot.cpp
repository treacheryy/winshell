// shot <folder with shell.qml> <folder for pictures> <milliseconds> [<milliseconds between pictures>]
// Runs a shell with all its windows moved off the screens and saves what they show at the end, or again and again.
// With SHOT_HOVER=<pixels> the pointer first passes over every window in steps of that size, and what opens is saved too.
// SHOT_DO="wheel 1700 20 -2; click 1650 20" does that to the smallest window at each place and saves it after every step.
#include "pch.h"

#include <QQuickStyle>

#include "engine.h"
#include "shell.h"
#include "window.h"

Q_IMPORT_QML_PLUGIN(WinshellPlugin)

struct Away : QAbstractNativeEventFilter {
    bool nativeEventFilter(const QByteArray&, void* message, qintptr*) override {
        const auto* m = static_cast<MSG*>(message);
        // Windows places some of them itself.
        if (RECT rect; m->message == WM_SHOWWINDOW && m->wParam && GetWindowRect(m->hwnd, &rect) && rect.left < 20000) SetWindowPos(m->hwnd, nullptr, rect.left, rect.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        if (m->message != WM_WINDOWPOSCHANGING) return false;
        auto* place = reinterpret_cast<WINDOWPOS*>(m->lParam);
        // Whoever works at the PC keeps the keyboard.
        place->flags |= SWP_NOACTIVATE;
        if (!(place->flags & SWP_NOMOVE) && place->x < 20000) place->x += 30000;
        return false;
    }
};

int main(int argc, char** argv) {
    if (argc < 4) return 1;
    Shell::readPragmas(QString::fromLocal8Bit(argv[1]) + QStringLiteral("/shell.qml"));
    QQuickWindow::setDefaultAlphaBuffer(true);
    engine::slim();
    engine::hurry();
    QQuickStyle::setStyle(QStringLiteral("Basic"));
    QGuiApplication app(argc, argv);
    QGuiApplication::setQuitOnLastWindowClosed(false);
    Away away;
    app.installNativeEventFilter(&away);
    Shell::instance()->start(QFileInfo(QString::fromLocal8Bit(argv[1]) + QStringLiteral("/shell.qml")).absoluteFilePath(), QStringLiteral("shot"), false);
    int round = 0;
    const auto shoot = [&] {
        int n = 0;
        for (QWindow* window : QGuiApplication::allWindows()) {
            auto* quick = qobject_cast<QQuickWindow*>(window);
            if (!quick || !quick->QWindow::isVisible()) continue;
            const QImage image = quick->grabWindow();
            const QString name = QStringLiteral("%1/%2%3-%4.png").arg(QString::fromLocal8Bit(argv[2]), argc > 4 ? QStringLiteral("%1-").arg(round, 2, 10, QLatin1Char('0')) : QString()).arg(n++).arg(QString::fromLatin1(quick->metaObject()->className()).section(u'_', 0, 0));
            QImage solid(image.size(), QImage::Format_RGB32);
            solid.fill(QColor(110, 120, 130));
            QPainter(&solid).drawImage(QRect({}, image.size()), image);
            solid.save(name);
            qInfo().noquote() << name << image.size() << quick->position();
        }
        round++;
    };
    QTimer again;
    if (argc > 4) again.callOnTimeout(shoot), again.start(atoi(argv[4]));
    QTimer::singleShot(atoi(argv[3]), [&] {
        if (argc <= 4 && !qEnvironmentVariableIsSet("SHOT_DO")) shoot();
        const auto shown = [] {
            QList<QPointer<QQuickWindow>> all;
            for (QWindow* w : QGuiApplication::allWindows())
                if (auto* quick = qobject_cast<QQuickWindow*>(w); quick && quick->QWindow::isVisible()) all.append(quick);
            return all;
        };
        const int step = qEnvironmentVariableIntValue("SHOT_HOVER");
        int done = 0;
        for (const QString& one : qEnvironmentVariable("SHOT_DO").split(u';', Qt::SkipEmptyParts)) {
            const QStringList words = one.simplified().split(u' ');
            const QPoint place(words.value(1).toInt() + 30000, words.value(2).toInt());
            QQuickWindow* window = nullptr;
            for (const auto& w : shown())
                if (w->geometry().contains(place) && (!window || w->width() * w->height() < window->width() * window->height())) window = w;
            if (!window) continue;
            const QPointF at = place - window->position();
            if (words[0] == u"wheel") {
                QWheelEvent event(at, place, {}, {0, words.value(3).toInt() * 120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
                QCoreApplication::sendEvent(window, &event);
            } else {
                for (const auto type : {QEvent::MouseMove, QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
                    QMouseEvent event(type, at, place, type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
                    QCoreApplication::sendEvent(window, &event);
                }
            }
            QEventLoop loop;
            QTimer::singleShot(700, &loop, &QEventLoop::quit);
            loop.exec();
            done++;
            // With what it opened
            for (const auto& w : shown())
                if (w == window || w->transientParent() == window || w->width() * w->height() < 200000) w->grabWindow().save(QStringLiteral("%1/do-%2 %3x%4.png").arg(QString::fromLocal8Bit(argv[2])).arg(done).arg(w->width()).arg(w->height()));
            qInfo().noquote() << "DO" << one.simplified() << "on" << window->size() << "at" << window->position();
        }
        const auto wait = [](int ms) {
            QEventLoop loop;
            QTimer::singleShot(ms, &loop, &QEventLoop::quit);
            loop.exec();
        };
        const auto move = [&](QQuickWindow* window, QPointF at) {
            QMouseEvent event(QEvent::MouseMove, at, window->mapToGlobal(at), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
            QCoreApplication::sendEvent(window, &event);
        };
        QSet<QString> seen;
        for (const auto& window : step ? shown() : QList<QPointer<QQuickWindow>>()) {
            for (int y = step / 2; window && y < window->height(); y += step) {
                for (int x = step / 2; window && x < window->width(); x += step) {
                    const auto before = shown();
                    move(window, QPointF(x, y));
                    wait(30);
                    for (const auto& opened : shown()) {
                        if (!opened || before.contains(opened)) continue;
                        wait(600);
                        const QString about = QStringLiteral("%1 %2x%3 at %4,%5").arg(QString::fromLatin1(opened->metaObject()->className()).section(u'_', 0, 0)).arg(opened->width()).arg(opened->height()).arg(opened->x()).arg(opened->y());
                        if (seen.contains(about)) continue;
                        seen.insert(about);
                        qInfo().noquote() << "HOVER" << x << y << "in" << window->width() << "x" << window->height() << "at" << window->position() << "opens" << about;
                        opened->grabWindow().save(QStringLiteral("%1/hover-%2.png").arg(QString::fromLocal8Bit(argv[2])).arg(seen.size()));
                    }
                }
            }
            if (window) move(window, QPointF(-50, -50));
            wait(300);
        }
        QGuiApplication::quit();
    });
    return QGuiApplication::exec();
}
