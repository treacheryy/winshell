#include "pch.h"

#include <QtTest>

#include "colors.h"
#include "engine.h"
#include "system.h"
#include "file.h"
#include "icons.h"
#include "io.h"
#include "ipc.h"
#include "keys.h"
#include "model.h"
#include "notifications.h"
#include "panel.h"
#include "popup.h"
#include "shell.h"
#include "snapshot.h"
#include "spectrum.h"
#include "toplevels.h"

Q_IMPORT_QML_PLUGIN(WinshellPlugin)

// Nothing of it on the screens
static const bool offscreen = qputenv("QT_QPA_PLATFORM", "offscreen");

class Tests : public QObject {
    Q_OBJECT
    QTemporaryDir m_folder;

    QString write(const QString& name, const QByteArray& text) {
        const QString path = m_folder.filePath(name);
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.size()) qFatal("Can't write %s", qPrintable(path));
        return path;
    }

    /// The root object of some QML.
    std::unique_ptr<QObject> make(QQmlEngine& engine, const QByteArray& qml) {
        QQmlComponent component(&engine);
        component.setData("import QtQuick\nimport Winshell\n" + qml, QUrl::fromLocalFile(m_folder.filePath("test.qml")));
        std::unique_ptr<QObject> made(component.create());
        if (!made) qWarning().noquote() << component.errorString();
        return made;
    }

private Q_SLOTS:
    void initTestCase() {
        // What is written down goes to a folder for tests.
        QStandardPaths::setTestModeEnabled(true);
    }
    void cleanupTestCase() { QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/winshell").removeRecursively(); }

    void panelsTakeTheirPlace_data() {
        QTest::addColumn<QString>("anchors");
        QTest::addColumn<int>("edge");
        QTest::addColumn<QRect>("place");
        // A panel of 200x40 with margins of 1 left, 2 right, 3 top, 4 bottom, on 1000x500 at 100,50
        QTest::newRow("top bar") << "tlr" << int(layout::Top) << QRect(101, 53, 997, 40);
        QTest::newRow("bottom bar") << "blr" << int(layout::Bottom) << QRect(101, 506, 997, 40);
        QTest::newRow("right side") << "tbr" << int(layout::Right) << QRect(898, 53, 200, 493);
        QTest::newRow("top only") << "t" << int(layout::Top) << QRect(500, 53, 200, 40);
        QTest::newRow("corner") << "tr" << -1 << QRect(898, 53, 200, 40);
        QTest::newRow("all") << "tblr" << -1 << QRect(101, 53, 997, 493);
        QTest::newRow("none") << "" << -1 << QRect(500, 280, 200, 40);
    }
    void panelsTakeTheirPlace() {
        QFETCH(QString, anchors);
        layout::Panel panel;
        panel.anchors.top = anchors.contains('t');
        panel.anchors.bottom = anchors.contains('b');
        panel.anchors.left = anchors.contains('l');
        panel.anchors.right = anchors.contains('r');
        panel.margins = {.left = 1, .right = 2, .top = 3, .bottom = 4};
        panel.size = {200, 40};
        QTEST(layout::edgeOf(panel.anchors), "edge");
        QTEST(layout::place(panel, {100, 50, 1000, 500}), "place");
    }

    void popupsStayOnTheScreen() {
        const QRect screen(0, 0, 1000, 500);
        const QRectF button(400, 0, 100, 40);
        const auto placed = [&](const QRectF& at, int adjustment) { return PopupAnchor::placed(at, {200, 100}, edges::Bottom, edges::Bottom, adjustment, screen); };
        QCOMPARE(placed(button, PopupAdjustment::None), QRect(350, 40, 200, 100));
        QCOMPARE(placed(button.translated(-400, 0), PopupAdjustment::Slide), QRect(0, 40, 200, 100));
        QCOMPARE(placed(button.translated(0, 460), PopupAdjustment::Flip), QRect(350, 360, 200, 100));
    }

    void popupsFollowTheirItem() {
        QQuickWindow window;
        QQuickItem item(window.contentItem());
        PopupAnchor anchor;
        anchor.setItem(&item);
        QSignalSpy moved(&anchor, &PopupAnchor::changed);
        window.setX(window.x() + 50);
        QCOMPARE(moved.count(), 1);
        item.setX(10);
        QCOMPARE(moved.count(), 2);
    }

    void panelsMove() {
        const motion::Pose gone{}, there{1, 1};
        QCOMPARE(motion::after(0, gone, true).place, 0.0);
        QCOMPARE(motion::after(motion::LENGTH, gone, true).place, 1.0);
        QCOMPARE(motion::after(motion::LENGTH, there, false).opacity, 0.0);
        // Turned around half way it goes on from where it is.
        const auto half = motion::after(120, there, false);
        QVERIFY(half.place > 0 && half.place < 1);
        QCOMPARE(motion::after(0, half, true).place, half.place);
    }

    void panelsStayUntilTheyAreGone() {
        QQmlEngine engine;
        const auto panel = make(engine, "PanelWindow { motion: PanelMotion.Slide; exclusiveZone: 0; property int told: 0; onVisibleChanged: told++ }");
        QVERIFY(panel);
        const auto shown = [&] { return panel->property("backingWindowVisible").toBool(); };
        QTRY_VERIFY(shown());
        panel->setProperty("visible", false);
        QVERIFY(shown());
        QCOMPARE(panel->property("told").toInt(), 2);
        // Wanted again before it's gone
        panel->setProperty("visible", true);
        QTRY_COMPARE(panel->property("told").toInt(), 3);
        QTest::qWait(motion::LENGTH + 100);
        QVERIFY(shown());
        panel->setProperty("visible", false);
        QTRY_VERIFY(!shown());
    }

    void overlaysAreListedApart() {
        auto* manager = ToplevelManager::instance();
        const auto of = [](ObjectModel* model, const QString& path) {
            return std::count_if(model->values().begin(), model->values().end(), [&](QObject* t) { return static_cast<Toplevel*>(t)->path() == path; });
        };
        if (!manager->toplevels()->count()) QSKIP("No window is open");
        const QString path = static_cast<Toplevel*>(manager->toplevels()->get(0))->path();
        const auto before = of(manager->toplevels(), path);
        manager->setOverlays({QFileInfo(path).fileName().toUpper()});
        QCOMPARE(of(manager->toplevels(), path), 0);
        QVERIFY(of(manager->overlayToplevels(), path) >= before);
        manager->setOverlays({});
        QCOMPARE(manager->overlayToplevels()->count(), 0);
        QCOMPARE(of(manager->toplevels(), path), before);
    }

    void helpersAreNoOverlays() {
        const auto open = [](DWORD ex) {
            const HWND window = CreateWindowExW(WS_EX_TOOLWINDOW | ex, L"Static", L"overlay", WS_POPUP, 30000, 0, 16, 16, nullptr, nullptr, nullptr, nullptr);
            ShowWindow(window, SW_SHOWNOACTIVATE);
            return window;
        };
        const HWND launcher = open(0), helper = open(WS_EX_NOACTIVATE);
        auto* manager = ToplevelManager::instance();
        manager->setOverlays({QDir::toNativeSeparators(QCoreApplication::applicationFilePath())});
        const auto& listed = manager->overlayToplevels()->values();
        const auto has = [&](HWND window) { return std::any_of(listed.begin(), listed.end(), [&](QObject* t) { return static_cast<Toplevel*>(t)->hwnd() == window; }); };
        const bool one = has(launcher), other = has(helper);
        manager->setOverlays({});
        DestroyWindow(launcher);
        DestroyWindow(helper);
        QVERIFY(one);
        QVERIFY(!other);
    }

    void windowsTellWhenTheyMove() {
        const auto open = [] {
            const HWND window = CreateWindowExW(WS_EX_TOOLWINDOW, L"Static", L"mover", WS_POPUP, 30000, 0, 16, 16, nullptr, nullptr, nullptr, nullptr);
            ShowWindow(window, SW_SHOWNOACTIVATE);
            return window;
        };
        const HWND moved = open(), still = open();
        auto* manager = ToplevelManager::instance();
        manager->setOverlays({QDir::toNativeSeparators(QCoreApplication::applicationFilePath())});
        const Toplevel *one = manager->find(moved), *other = manager->find(still);
        QVERIFY(one && other);
        QCoreApplication::processEvents();
        QSignalSpy hears(one, &Toplevel::geometryChanged), silent(other, &Toplevel::geometryChanged);
        SetWindowPos(moved, nullptr, 30100, 0, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        QTRY_COMPARE(hears.count(), 1);
        QCOMPARE(silent.count(), 0);
        DestroyWindow(moved);
        DestroyWindow(still);
        QTRY_VERIFY(!manager->find(moved));
        manager->setOverlays({});
    }

    void fontsLoad() {
        const int id = engine::addFont(QStringLiteral("C:/Windows/Fonts/consola.ttf"));
        QVERIFY(id >= 0);
        QCOMPARE(QFontDatabase::applicationFontFamilies(id).value(0), QStringLiteral("Consolas"));
        QVERIFY(engine::addFont(QStringLiteral(__FILE__)) < 0);
    }

    void windowsPlaceTheirItems() {
        QQmlEngine engine;
        // A popup in a loader belongs to no item itself.
        const auto window = make(engine, R"(FloatingWindow {
            visible: false
            property alias popup: popup
            Item {
                x: 100
                Item { id: icon; x: 20; width: 30; height: 10 }
                QtObject {
                    id: popup
                    property real middle: QsWindow.mapFromItem(icon, icon.width / 2, 0).x
                    property bool found: QsWindow.window !== null
                }
            }
        })");
        QVERIFY(window);
        auto* popup = window->property("popup").value<QObject*>();
        QVERIFY(popup->property("found").toBool());
        QCOMPARE(popup->property("middle").toReal(), 135.0);
    }

    void keysAreRead() {
        QCOMPARE(Combo::parse("Ctrl+Shift+K"), (Combo{Combo::Ctrl | Combo::Shift, 'K'}));
        QCOMPARE(Combo::parse("super+tab"), (Combo{Combo::Super, VK_TAB}));
        QCOMPARE(Combo::parse("F5"), (Combo{0, VK_F5}));
        QCOMPARE(Combo::parse("Super+Slash"), (Combo{Combo::Super, VK_OEM_2}));
        QVERIFY(Combo::parse("Super").isValid());
        QVERIFY(!Combo::parse("Ctrl").isValid());
        QVERIFY(!Combo::parse("Ctrl+K+J").isValid());
        QVERIFY(!Combo::parse("nonsense").isValid());
        QVERIFY(!Combo::parse("").isValid());
    }

    void modelsKeepWhatStays() {
        QQmlEngine engine;
        const auto root = make(engine, R"(Item {
            property list<string> made
            property alias model: script
            ScriptModel { id: script; values: ["a", "b", "c"] }
            Repeater { model: script; Item { required property string modelData; Component.onCompleted: parent.made.push(modelData) } }
            function set(values) { script.values = values }
        })");
        QVERIFY(root);
        QCOMPARE(root->property("made").toStringList(), QStringList({"a", "b", "c"}));
        QMetaObject::invokeMethod(root.get(), "set", Q_ARG(QVariant, QVariant(QVariantList{"c", "x", "a"})));
        QCOMPARE(root->property("made").toStringList(), QStringList({"a", "b", "c", "x"}));
    }

    void outputIsSplit() {
        SplitParser parser;
        QStringList lines;
        connect(&parser, &SplitParser::read, [&](const QString& line) { lines.append(line); });
        parser.feed("one\ntw");
        QCOMPARE(lines, QStringList({"one"}));
        parser.feed("o\r\nth\xC3");
        parser.feed("\xA9");
        parser.end();
        QCOMPARE(lines, QStringList({"one", "two", QString::fromUtf8("th\xC3\xA9")}));
    }

    void processesRun() {
        QQmlEngine engine;
        const auto root = make(engine, R"(Process {
            property int code: -1
            property alias text: out.text
            command: ["cmd", "/c", "echo %WORD%& exit 3"]
            environment: ({ WORD: "hello" })
            running: true
            stdout: StdioCollector { id: out }
            onExited: result => code = result
        })");
        QVERIFY(root);
        QTRY_COMPARE(root->property("code").toInt(), 3);
        QCOMPARE(root->property("text").toString().trimmed(), "hello");
    }

    void settingsAreKept() {
        const QString path = write("settings.json", R"({"name": "from file", "deep": {"n": 5}, "other": true})");
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("file", path);
        const auto root = make(engine, R"(FileView {
            path: file
            watchChanges: true
            onFileChanged: reload()
            onAdapterUpdated: writeAdapter()
            JsonAdapter { property string name: "none"; property int size: 3; property JsonObject deep: JsonObject { property int n: 1 } }
        })");
        QVERIFY(root);
        auto* adapter = root->property("adapter").value<QObject*>();
        QVERIFY(adapter);
        QCOMPARE(adapter->property("name").toString(), "from file");
        QCOMPARE(adapter->property("size").toInt(), 3);
        QCOMPARE(adapter->property("deep").value<QObject*>()->property("n").toInt(), 5);

        const auto saved = [&] {
            QFile file(path);
            return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
        };
        adapter->property("deep").value<QObject*>()->setProperty("n", 6);
        QTRY_COMPARE(saved()["deep"].toObject()["n"].toInt(), 6);
        QCOMPARE(saved()["name"].toString(), "from file");

        write("settings.json", R"({"name": "by hand"})");
        QTRY_COMPARE(adapter->property("name").toString(), "by hand");
    }

    /// Shells wait for the file they write on the first start, and for those that come later.
    void filesCanComeLater() {
        FileView own, watching;
        QSignalSpy loaded(&own, &FileView::loaded), changed(&watching, &FileView::fileChanged);
        own.setPath(m_folder.filePath("later/deep/one.txt"));
        own.componentComplete();
        watching.setWatchChanges(true);
        watching.setPath(m_folder.filePath("later/deep/one.txt"));
        watching.componentComplete();
        QVERIFY(!own.isLoaded() && !watching.isLoaded());
        own.setText("first");
        QCOMPARE(loaded.size(), 1);
        QTRY_VERIFY(!changed.isEmpty());
        watching.reload();
        QCOMPARE(watching.text(), "first");
        changed.clear();
        own.setText("second");
        QTRY_VERIFY(!changed.isEmpty());
        QCOMPARE(loaded.size(), 1);
    }

    void filesWaitForTheirReaders() {
        const QString path = write("read.txt", "old");
        FileView file;
        file.setPath(path);
        file.componentComplete();
        QSignalSpy failed(&file, &FileView::saveFailed);
        const HANDLE reader = CreateFileW(path.toStdWString().c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        QVERIFY(reader != INVALID_HANDLE_VALUE);
        std::thread soon([reader] {
            Sleep(60);
            CloseHandle(reader);
        });
        file.setText("new");
        soon.join();
        QVERIFY(failed.isEmpty());
        QFile now(path);
        QVERIFY(now.open(QIODevice::ReadOnly));
        QCOMPARE(now.readAll(), "new");
    }

    void picturesBecomeIcons() {
        const QString svg = write("dot.svg", "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 10 10'><rect width='10' height='10' fill='currentColor'/></svg>");
        QCOMPARE(pictures::load(svg, 20, Qt::red).pixelColor(10, 10), QColor(Qt::red));
        const QString ico = m_folder.filePath("dot.ico");
        QVERIFY(pictures::convert(svg, ico));
        QCOMPARE(QImageReader(ico).imageCount(), 10);
        for (const int side : {16, 48, 256}) {
            const HICON icon = HICON(LoadImageW(nullptr, ico.toStdWString().c_str(), IMAGE_ICON, side, side, LR_LOADFROMFILE));
            QVERIFY(icon);
            DestroyIcon(icon);
        }
        const QString cur = m_folder.filePath("dot.cur");
        QVERIFY(pictures::convert(svg, cur, {0.5, 1}));
        const auto cursor = HICON(LoadImageW(nullptr, cur.toStdWString().c_str(), IMAGE_CURSOR, 32, 32, LR_LOADFROMFILE));
        ICONINFO info{};
        QVERIFY(cursor && GetIconInfo(cursor, &info));
        QCOMPARE(info.xHotspot, 16);
        QCOMPARE(info.yHotspot, 31);
        QVERIFY(!pictures::convert(write("no.png", "text"), ico));
    }

    /// With a registry of its own.
    void iconsOfWindowsComeBack() {
        HKEY hive;
        QVERIFY(!RegLoadAppKeyW(m_folder.filePath("hive").toStdWString().c_str(), &hive, KEY_ALL_ACCESS, 0, 0));
        QVERIFY(!RegOverridePredefKey(HKEY_CURRENT_USER, hive));
        const auto back = qScopeGuard([&] {
            RegOverridePredefKey(HKEY_CURRENT_USER, nullptr);
            RegCloseKey(hive);
        });
        const QString picture = write("dot.svg", "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 10 10'><rect width='10' height='10'/></svg>");
        const QString key = "HKCU\\Software\\Classes\\.winshelltest\\DefaultIcon";
        registry::write(key, {}, "old.ico,3");
        const auto known = [](const QString& target) { return WindowsIcons::instance()->changed().value(target); };
        QVERIFY(WindowsIcons::instance()->set(".winshelltest", picture));
        QVERIFY(registry::read(key, {}).toString().endsWith(".ico,0"));
        QVERIFY(WindowsIcons::instance()->set(".winshelltest", picture));
        QCOMPARE(known(".winshelltest"), picture);
        QVERIFY(WindowsIcons::instance()->reset(".winshelltest"));
        QCOMPARE(registry::read(key, {}).toString(), "old.ico,3");
        QVERIFY(!known(".winshelltest").isValid());

        const QString folder = QDir::toNativeSeparators(m_folder.filePath("with icon")), link = QDir::toNativeSeparators(m_folder.filePath("to it.lnk"));
        QVERIFY(QDir().mkpath(folder));
        QVERIFY(QFile::link(folder, link));
        for (const QString& target : {folder, link}) {
            QVERIFY(WindowsIcons::instance()->set(target, picture));
            QCOMPARE(known(target), picture);
            QVERIFY(WindowsIcons::instance()->reset(target));
        }
        QFile ini(folder + "\\desktop.ini");
        QVERIFY(!ini.open(QIODevice::ReadOnly) || !ini.readAll().contains(".ico"));
        QVERIFY(!WindowsIcons::instance()->set(m_folder.filePath("nothing.txt"), picture));

        // Kinds of values stay what they are.
        const std::wstring path = L"%SystemRoot%\\a";
        RegSetKeyValueW(hive, L"T", L"v", REG_EXPAND_SZ, path.c_str(), DWORD((path.size() + 1) * 2));
        QCOMPARE(registry::read("HKCU/T", "v").toString(), "%SystemRoot%\\a");
        registry::write("HKCU/T", "v", "%SystemRoot%\\b");
        DWORD type = 0;
        RegGetValueW(hive, L"T", L"v", RRF_RT_ANY | RRF_NOEXPAND, &type, nullptr, nullptr);
        QCOMPARE(type, DWORD(REG_EXPAND_SZ));
        registry::write("HKCU/T", "list", QStringList{"a", "b c"});
        QCOMPARE(registry::read("HKCU/T", "list").toStringList(), QStringList({"a", "b c"}));
        registry::write("HKCU/T", "number", 0xff112233u);
        QCOMPARE(registry::read("HKCU/T", "number").toUInt(), 0xff112233u);

        // The task takes the place of what an older version left in the registry.
        registry::write("HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Run", "winshell", "old");
        QCOMPARE(Global::autostartCommand(), "old");
        QVERIFY(Global::setAutostartFile("C:/a & b/shell.qml"));
        QVERIFY(Global::autostartCommand().endsWith("winshellw.exe\" -p \"C:\\a & b\\shell.qml\""));
        QVERIFY(Global::setAutostartFile({}));
        QVERIFY(Global::autostartCommand().isEmpty());
        QVERIFY(Global::setAutostartFile({}));
    }

    void tonesAreHeard() {
        std::vector<float> samples(4096);
        for (size_t i = 0; i < samples.size(); i++) samples[i] = std::sin(float(i) * 1000 * 6.2831853f / 48000);
        const QList<qreal> bars = AudioSpectrum::strengths(samples, 48000, 50);
        QCOMPARE(bars.size(), 50);
        // From 50 to 10000 Hz in equal steps of pitch.
        QCOMPARE_LE(qAbs(int(std::max_element(bars.begin(), bars.end()) - bars.begin()) - int(50 * std::log(1000 / 50.) / std::log(10000 / 50.))), 1);
    }

    void calmPlacesAreFound() {
        QImage image(200, 100, QImage::Format_RGB32);
        for (int x = 0; x < 200; x++)
            for (int y = 0; y < 100; y++) image.setPixelColor(x, y, x < 120 && (x / 2 + y / 2) % 2 ? Qt::white : Qt::black);
        QCOMPARE_GE(CalmSpot::find(image, {40, 40}, 10, false).left(), 118);
        QCOMPARE_LE(CalmSpot::find(image, {40, 40}, 10, true).right(), 120);
        QVERIFY(QRect(10, 10, 180, 80).contains(CalmSpot::find(image, {40, 40}, 10, false)));
        QImage grey(20, 20, QImage::Format_RGB32);
        grey.fill(Qt::gray);
        QCOMPARE_LT(ColorQuantizer::colorfulness(grey), 3);
        QCOMPARE_GT(ColorQuantizer::colorfulness([&] { grey.fill(Qt::red); return grey; }()), 40);
    }

    void lightGetsWarmer() {
        const auto none = ScreenFilter::tint(6500), warm = ScreenFilter::tint(3000);
        for (const float part : none) QCOMPARE_GT(part, 0.97f);
        QVERIFY(warm[0] > 0.97f && warm[0] > warm[1] && warm[1] > warm[2] && warm[2] > 0);
    }

    void textIsRead() {
        // Drawn by Windows, Qt has no fonts off screen.
        const HDC dc = CreateCompatibleDC(nullptr);
        BITMAPINFO about{.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER), .biWidth = 600, .biHeight = -120, .biPlanes = 1, .biBitCount = 32}};
        void* bits = nullptr;
        const HBITMAP bitmap = CreateDIBSection(dc, &about, DIB_RGB_COLORS, &bits, nullptr, 0);
        const HFONT font = CreateFontW(-48, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
        SelectObject(dc, bitmap);
        SelectObject(dc, font);
        memset(bits, 255, 600 * 120 * 4);
        TextOutW(dc, 20, 20, L"Hello winshell", 14);
        GdiFlush();
        const QString file = m_folder.filePath("text.png");
        QVERIFY(QImage(static_cast<uchar*>(bits), 600, 120, QImage::Format_RGB32).save(file));
        DeleteDC(dc);
        DeleteObject(bitmap);
        DeleteObject(font);
        TextReader reader;
        QSignalSpy finished(&reader, &TextReader::finished);
        reader.read(file);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 10000);
        QCOMPARE(reader.text(), "Hello winshell");
        QCOMPARE(reader.lines().size(), 1);
    }

    /// The shell of end-4 names them after the screen, "image-DISPLAY 1".
    void picturesNeedNoSuffix() {
        QImage image(30, 20, QImage::Format_RGB32);
        image.fill(Qt::red);
        const QString from = m_folder.filePath("red.png"), to = m_folder.filePath("shots/image-Some Screen 1.0");
        QVERIFY(image.save(from));
        QVERIFY(Snapshot::instance()->crop(from, {5, 5, 10, 8}, to));
        QCOMPARE(QImage(to).size(), QSize(10, 8));
        QVERIFY(Snapshot::instance()->crop(to, {}, m_folder.filePath("shots/red.jpg")));
        QCOMPARE(QImageReader(m_folder.filePath("shots/red.jpg")).format(), "jpeg");
        QVERIFY(!Snapshot::instance()->crop(m_folder.filePath("none"), {}, to));
    }

    void shellsNotify() {
        auto* all = Notifications::instance();
        QPointer<Notification> one = all->send("Title", "Text", {{"appName", "Me"}, {"urgency", 2}, {"timeout", 60}});
        QVERIFY(one);
        QCOMPARE(one->summary(), "Title");
        QCOMPARE(one->appName(), "Me");
        QCOMPARE(one->urgency(), 2);
        QVERIFY(all->model()->values().contains(one.data()));
        one->dismiss();
        QTRY_VERIFY(!all->model()->values().contains(one.data()));
    }

    void regionsAreCut() {
        QQmlEngine engine;
        const auto root = make(engine, R"(Region {
            width: 100; height: 100
            Region { x: 40; y: 40; width: 20; height: 20; intersection: Region.Subtract }
        })");
        const auto* region = qobject_cast<Region*>(root.get());
        QVERIFY(region);
        QVERIFY(region->contains({10, 10}));
        QVERIFY(!region->contains({50, 50}));
        QVERIFY(!region->contains({150, 10}));
    }

    void coloursAreFound() {
        QImage image(10, 10, QImage::Format_ARGB32);
        image.fill(Qt::red);
        for (int x = 0; x < 3; x++)
            for (int y = 0; y < 10; y++) image.setPixelColor(x, y, Qt::blue);
        QCOMPARE(ColorQuantizer::quantize(image, 1), QList<QColor>({QColor(Qt::red), QColor(Qt::blue)}));
        QVERIFY(ColorQuantizer::quantize({}, 3).isEmpty());
    }

    void functionsAreCalled() {
        QQmlEngine engine;
        const auto root = make(engine, R"(IpcHandler {
            target: "sum"
            property int last: 0
            function add(a: int, b: int): int { return last = a + b }
            function list(): var { return [1, "two"] }
            function nothing(): void {}
        })");
        QVERIFY(root);
        IpcHandler* handler = IpcHandler::find("sum");
        QVERIFY(handler);
        bool ok = false;
        QCOMPARE(handler->call("add", {"2", "-5"}, ok), "-3");
        QVERIFY(ok);
        QCOMPARE(handler->get("last", ok), "-3");
        QCOMPARE(handler->call("list", {}, ok), R"([1,"two"])");
        QCOMPARE(handler->call("nothing", {}, ok), "");
        QVERIFY(ok);
        handler->call("add", {"2"}, ok);
        QVERIFY(!ok);
        handler->call("add", {"2", "x"}, ok);
        QVERIFY(!ok);
        handler->call("deleteLater", {}, ok);
        QVERIFY(!ok);
    }

    /// A file is only opened to look for singletons when its folder has changed.
    void foldersAreRemembered() {
        const QString look = write("remembered/Look.qml", "pragma Singleton\nimport QtQml\nQtObject {}\n"), folder = QFileInfo(look).path();
        const QUrl asked = QUrl::fromLocalFile(folder + "/qmldir");
        const auto answer = [&] { return Folders(folder).intercept(asked, QQmlAbstractUrlInterceptor::QmldirFile); };
        const QUrl made = answer();
        QVERIFY(made != asked);
        QFile list(made.toLocalFile());
        QVERIFY(list.open(QIODevice::ReadOnly) && list.readAll().contains("singleton Look 1.0 Look.qml"));
        list.close();

        const HANDLE locked = CreateFileW(QDir::toNativeSeparators(look).toStdWString().c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        QVERIFY(locked != INVALID_HANDLE_VALUE);
        QCOMPARE(answer(), made);
        CloseHandle(locked);

        write("remembered/Look.qml", "import QtQml\nQtObject {}\n");
        QCOMPARE(answer(), asked);
        QCOMPARE(answer(), asked);
    }

    /// Saved with a mistake the old shell stays, and what is kept across reloads is kept.
    void shellsLoadAgain() {
        const auto shell = [](const QByteArray& more) {
            return QByteArray("import QtQuick\nimport Winshell; import qs.parts.deep\nShellRoot {\n Part { id: part }\n PersistentProperties { id: kept; reloadableId: \"x\"; property int n: 0 }\n"
                              " IpcHandler { target: \"kept\"; property int size: Look.size; property int part: part.n; function add(): int { return ++kept.n } }\n" + more + "\n}\n");
        };
        // Folders are modules.
        write("shell/parts/deep/Part.qml", "import QtQuick\nItem { property int n: 7 }\n");
        write("shell/icons/firefox.svg", "<svg/>");
        write("shell/Look.qml", "pragma Singleton\nimport Winshell\nSingleton { property int size: 1 }\n");
        const QString file = write("shell/shell.qml", shell(""));
        QSignalSpy done(Shell::instance(), &Shell::reloadCompleted), failed(Shell::instance(), &Shell::reloadFailed);
        Shell::instance()->start(file, "winshell-test", true);
        QCOMPARE(done.size(), 0);
        bool ok = false;
        QCOMPARE(IpcHandler::find("kept")->get("size", ok), "1");
        QCOMPARE(IpcHandler::find("kept")->get("part", ok), "7");
        QCOMPARE(IpcHandler::find("kept")->call("add", {}, ok), "1");
        const QString icon = m_folder.filePath("shell/icons/firefox.svg");
        QCOMPARE(QFileInfo(pictures::find({"C:\\Mozilla\\Firefox.exe"})), QFileInfo(icon));
        QCOMPARE(QFileInfo(pictures::find({"Mozilla.Firefox_n80bbvh6b1yt2!App"})), QFileInfo(icon));
        QCOMPARE(pictures::find({"fire"}), "");

        write("shell/Look.qml", "pragma Singleton\nimport Winshell\nSingleton { property int size: 2 }\n");
        QTRY_COMPARE(done.size(), 1);
        QCOMPARE(IpcHandler::find("kept")->get("size", ok), "2");
        QCOMPARE(IpcHandler::find("kept")->call("add", {}, ok), "2");
        QTest::qWait(250);

        write("shell/shell.qml", shell("Nonsense {}"));
        QTRY_COMPARE(failed.size(), 1);
        QVERIFY(failed[0][0].toString().startsWith("shell.qml:7:"));
        QCOMPARE(IpcHandler::find("kept")->call("add", {}, ok), "3");
    }
};

QTEST_MAIN(Tests)
#include "tests.moc"
