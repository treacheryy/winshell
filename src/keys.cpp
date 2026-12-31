#include "keys.h"

#include "shell.h"

/// Marks what we send, so the hook lets it through.
static constexpr ULONG_PTR OWN = 0x57534845;
/// Means nothing to any program. Pressed while Win is down it keeps the start menu closed.
static constexpr WORD NOTHING = 0xE8;

static DWORD keyCode(const QString& name) {
    static const QHash<QString, DWORD> names{
        {"space", VK_SPACE}, {"tab", VK_TAB}, {"enter", VK_RETURN}, {"return", VK_RETURN}, {"escape", VK_ESCAPE}, {"esc", VK_ESCAPE},
        {"backspace", VK_BACK}, {"delete", VK_DELETE}, {"insert", VK_INSERT}, {"home", VK_HOME}, {"end", VK_END},
        {"pageup", VK_PRIOR}, {"pagedown", VK_NEXT}, {"left", VK_LEFT}, {"right", VK_RIGHT}, {"up", VK_UP}, {"down", VK_DOWN},
        {"print", VK_SNAPSHOT}, {"pause", VK_PAUSE}, {"capslock", VK_CAPITAL}, {"menu", VK_APPS},
        {"volumeup", VK_VOLUME_UP}, {"volumedown", VK_VOLUME_DOWN}, {"volumemute", VK_VOLUME_MUTE},
        {"medianext", VK_MEDIA_NEXT_TRACK}, {"mediaprevious", VK_MEDIA_PREV_TRACK}, {"mediaplay", VK_MEDIA_PLAY_PAUSE}, {"mediastop", VK_MEDIA_STOP},
        {"plus", VK_OEM_PLUS}, {"minus", VK_OEM_MINUS}, {"comma", VK_OEM_COMMA}, {"period", VK_OEM_PERIOD},
        {"slash", VK_OEM_2}, {"backslash", VK_OEM_5}, {"semicolon", VK_OEM_1}, {"apostrophe", VK_OEM_7}, {"grave", VK_OEM_3}, {"equal", VK_OEM_PLUS}, {"bracketleft", VK_OEM_4}, {"bracketright", VK_OEM_6}};
    const QString key = name.toLower();
    if (names.contains(key)) return names.value(key);
    if (key.size() == 1) {
        // Their codes are the same on every layout, also on one without Latin letters.
        if (const char16_t c = key[0].toUpper().unicode(); (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return c;
        const SHORT code = VkKeyScanW(key[0].unicode());
        return code == -1 ? 0 : LOBYTE(code);
    }
    static const QRegularExpression number(QStringLiteral("^(f|num)(\\d+)$"));
    if (const auto m = number.match(key); m.hasMatch()) {
        const int n = m.capturedView(2).toInt();
        if (m.capturedView(1) == u"f") return n >= 1 && n <= 24 ? VK_F1 + n - 1 : 0;
        return n <= 9 ? VK_NUMPAD0 + n : 0;
    }
    return 0;
}

Combo Combo::parse(const QString& text) {
    Combo combo;
    for (const QString& part : text.split(u'+')) {
        const QString name = part.trimmed().toLower();
        if (name == u"ctrl" || name == u"control") combo.mods |= Ctrl;
        else if (name == u"shift") combo.mods |= Shift;
        else if (name == u"alt") combo.mods |= Alt;
        else if (name == u"super" || name == u"win" || name == u"meta") combo.mods |= Super;
        else if (combo.key || !(combo.key = keyCode(name))) return {};
    }
    return combo;
}

static void send(const QList<QPair<WORD, bool>>& keys) {
    QList<INPUT> inputs;
    for (const auto& [key, down] : keys) {
        INPUT input{.type = INPUT_KEYBOARD};
        const bool extended = (key >= VK_PRIOR && key <= VK_DOWN) || key == VK_INSERT || key == VK_DELETE || key == VK_LWIN || key >= VK_VOLUME_MUTE && key <= VK_MEDIA_PLAY_PAUSE;
        input.ki = {.wVk = key, .wScan = WORD(MapVirtualKeyW(key, MAPVK_VK_TO_VSC)), .dwFlags = (down ? 0u : KEYEVENTF_KEYUP) | (extended ? KEYEVENTF_EXTENDEDKEY : 0u), .dwExtraInfo = OWN};
        inputs.append(input);
    }
    SendInput(UINT(inputs.size()), inputs.data(), sizeof(INPUT));
}

bool pressKeys(const QString& text) {
    QList<QPair<WORD, bool>> keys;
    // What is held from the shortcut that asked for this would mix in.
    for (const WORD held : {VK_LSHIFT, VK_RSHIFT, VK_LCONTROL, VK_RCONTROL, VK_LMENU, VK_RMENU, VK_LWIN, VK_RWIN})
        if (GetAsyncKeyState(held) & 0x8000) keys.append({held, false});
    if (!keys.isEmpty()) keys.prepend({NOTHING, false});
    for (const QString& part : text.split(u' ', Qt::SkipEmptyParts)) {
        const Combo combo = Combo::parse(part);
        if (!combo.isValid()) return false;
        QList<WORD> chord;
        if (combo.mods & Combo::Super) chord.append(VK_LWIN);
        if (combo.mods & Combo::Ctrl) chord.append(VK_CONTROL);
        if (combo.mods & Combo::Alt) chord.append(VK_MENU);
        if (combo.mods & Combo::Shift) chord.append(VK_SHIFT);
        if (combo.key) chord.append(WORD(combo.key));
        for (const WORD key : std::as_const(chord)) keys.append({key, true});
        for (auto it = chord.crbegin(); it != chord.crend(); ++it) keys.append({*it, false});
    }
    if (keys.isEmpty()) return false;
    send(keys);
    return true;
}

// Hooks

static Hooks* hooks = nullptr;
static HHOOK mouseHook = nullptr;
enum { StartMouse = WM_APP + 1, StopMouse };

Hooks* Hooks::instance() {
    if (!hooks) new Hooks;
    return hooks;
}

Hooks::Hooks() {
    hooks = this;
    QSemaphore ready;
    QThread* thread = QThread::create([this, &ready] {
        MSG message;
        PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE);
        m_thread = GetCurrentThreadId();
        const HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, keyboard, GetModuleHandleW(nullptr), 0);
        ready.release();
        while (GetMessageW(&message, nullptr, 0, 0) > 0) {
            if (message.message == StartMouse && !mouseHook) mouseHook = SetWindowsHookExW(WH_MOUSE_LL, mouseProc, GetModuleHandleW(nullptr), 0);
            if (message.message == StopMouse && mouseHook) UnhookWindowsHookEx(std::exchange(mouseHook, nullptr));
        }
        if (mouseHook) UnhookWindowsHookEx(mouseHook);
        UnhookWindowsHookEx(hook);
    });
    thread->start(QThread::TimeCriticalPriority);
    ready.acquire();
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this, thread] {
        PostThreadMessageW(m_thread, WM_QUIT, 0, 0);
        thread->wait(1000);
    });
}

int Hooks::add(const Combo& combo) {
    const QWriteLocker lock(&m_lock);
    m_entries.append({m_next, combo});
    return m_next++;
}

void Hooks::remove(int id) {
    const QWriteLocker lock(&m_lock);
    m_entries.removeIf([id](const Entry& e) { return e.id == id; });
}

void Hooks::connectNotify(const QMetaMethod& signal) {
    if (signal == QMetaMethod::fromSignal(&Hooks::pressed)) mouse(true);
}

void Hooks::disconnectNotify(const QMetaMethod&) {
    // Qt still holds the lock that isSignalConnected() needs.
    queue(this, [this] { mouse(isSignalConnected(QMetaMethod::fromSignal(&Hooks::pressed))); });
}

void Hooks::mouse(bool wanted) {
    if (wanted != std::exchange(m_mouse, wanted)) PostThreadMessageW(m_thread, wanted ? StartMouse : StopMouse, 0, 0);
}

LRESULT CALLBACK Hooks::mouseProc(int code, WPARAM w, LPARAM l) {
    if (code == HC_ACTION && (w == WM_LBUTTONDOWN || w == WM_RBUTTONDOWN || w == WM_MBUTTONDOWN)) {
        const POINT at = reinterpret_cast<MSLLHOOKSTRUCT*>(l)->pt;
        Q_EMIT hooks->pressed({at.x, at.y});
    }
    return CallNextHookEx(nullptr, code, w, l);
}

LRESULT CALLBACK Hooks::keyboard(int code, WPARAM w, LPARAM l) {
    const auto& event = *reinterpret_cast<KBDLLHOOKSTRUCT*>(l);
    if (code != HC_ACTION || event.dwExtraInfo == OWN) return CallNextHookEx(nullptr, code, w, l);

    // Only this thread touches them.
    static QHash<DWORD, QList<int>> held;
    static bool alone = false;
    const bool down = w == WM_KEYDOWN || w == WM_SYSKEYDOWN;
    const DWORD key = event.vkCode;
    const bool super = key == VK_LWIN || key == VK_RWIN;

    if (!down) {
        if (super && std::exchange(alone, false)) {
            QList<int> ids;
            {
                const QReadLocker lock(&hooks->m_lock);
                for (const Entry& e : std::as_const(hooks->m_entries))
                    if (e.combo == Combo{Combo::Super, 0}) ids.append(e.id);
            }
            if (!ids.isEmpty()) send({{NOTHING, true}, {NOTHING, false}});
            for (const int id : ids) {
                Q_EMIT hooks->down(id);
                Q_EMIT hooks->up(id);
            }
        }
        if (const auto it = held.constFind(key); it != held.cend()) {
            for (const int id : *it) Q_EMIT hooks->up(id);
            held.erase(it);
            return 1;
        }
        return CallNextHookEx(nullptr, code, w, l);
    }

    // Repeats of a key that is already ours.
    if (held.contains(key)) return 1;
    const auto on = [](int k) { return (GetAsyncKeyState(k) & 0x8000) != 0; };
    const int mods = (on(VK_CONTROL) ? Combo::Ctrl : 0) | (on(VK_SHIFT) ? Combo::Shift : 0) | (on(VK_MENU) ? Combo::Alt : 0) | (on(VK_LWIN) || on(VK_RWIN) ? Combo::Super : 0);
    if (super) {
        if (!(mods & Combo::Super)) alone = mods == 0;
        return CallNextHookEx(nullptr, code, w, l);
    }
    alone = false;
    QList<int> ids;
    {
        const QReadLocker lock(&hooks->m_lock);
        for (const Entry& e : std::as_const(hooks->m_entries))
            if (e.combo.key == key && e.combo.mods == mods) ids.append(e.id);
    }
    if (ids.isEmpty()) {
        // Tab, Enter, Escape and Backspace are characters too, below the space.
        if (!(mods & ~Combo::Shift) && MapVirtualKeyW(key, MAPVK_VK_TO_CHAR) >= ' ') Q_EMIT hooks->typed();
        return CallNextHookEx(nullptr, code, w, l);
    }
    if (mods & (Combo::Super | Combo::Alt)) send({{NOTHING, true}, {NOTHING, false}});
    held.insert(key, ids);
    for (const int id : ids) Q_EMIT hooks->down(id);
    return 1;
}

// GlobalShortcut

GlobalShortcut::GlobalShortcut(QObject* parent) : QObject(parent) {
    connect(Hooks::instance(), &Hooks::down, this, [this](int id) {
        if (id != m_id || Generation::isRetired(this)) return;
        m_pressed = true;
        Q_EMIT isPressedChanged();
        Q_EMIT pressed();
    });
    connect(Hooks::instance(), &Hooks::up, this, [this](int id) {
        if (id != m_id || !m_pressed) return;
        m_pressed = false;
        Q_EMIT isPressedChanged();
        Q_EMIT released();
    });
}

GlobalShortcut::~GlobalShortcut() {
    if (m_id) Hooks::instance()->remove(m_id);
}

void GlobalShortcut::setKeys(const QString& keys) {
    if (keys == m_keys) return;
    m_keys = keys;
    Q_EMIT keysChanged();
    if (m_complete) update();
}

void GlobalShortcut::setEnabled(bool enabled) {
    if (enabled == m_enabled) return;
    m_enabled = enabled;
    Q_EMIT enabledChanged();
    if (m_complete) update();
}

void GlobalShortcut::componentComplete() {
    m_complete = true;
    update();
}

void GlobalShortcut::update() {
    if (m_id) Hooks::instance()->remove(std::exchange(m_id, 0));
    if (!m_enabled || m_keys.isEmpty()) return;
    const Combo combo = Combo::parse(m_keys);
    if (!combo.isValid()) return void(qmlWarning(this) << "Not a key combination: " << m_keys);
    m_id = Hooks::instance()->add(combo);
}

// Keyboard

static QString localeInfo(HKL layout, LCTYPE what) {
    wchar_t text[128]{};
    GetLocaleInfoW(MAKELCID(LOWORD(layout), SORT_DEFAULT), what, text, 128);
    return QString::fromWCharArray(text);
}

Keyboard::Keyboard() {
    // Windows only tells the window that has the keyboard.
    const auto look = [this] {
        QList<HKL> all(GetKeyboardLayoutList(0, nullptr));
        GetKeyboardLayoutList(int(all.size()), all.data());
        const HKL now = GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(), nullptr));
        if ((!now || now == m_now) && all == m_all) return;
        if (now) m_now = now;
        m_all = all;
        Q_EMIT changed();
    };
    connect(&m_timer, &QTimer::timeout, this, look);
    m_timer.start(500);
    look();
}

QString Keyboard::name() const {
    return localeInfo(m_now, LOCALE_SENGLISHDISPLAYNAME);
}

QString Keyboard::code() const {
    return localeInfo(m_now, LOCALE_SISO3166CTRYNAME).toLower();
}

QVariantList Keyboard::layouts() const {
    QVariantList list;
    for (const HKL layout : m_all) list.append(QVariantMap{{"name", localeInfo(layout, LOCALE_SENGLISHDISPLAYNAME)}, {"code", localeInfo(layout, LOCALE_SISO3166CTRYNAME).toLower()}});
    return list;
}

void Keyboard::send(int scanCode, bool down) {
    INPUT input{.type = INPUT_KEYBOARD};
    input.ki = {.wScan = WORD(scanCode & 0xFF), .dwFlags = KEYEVENTF_SCANCODE | (scanCode > 0xFF ? KEYEVENTF_EXTENDEDKEY : 0u) | (down ? 0u : KEYEVENTF_KEYUP), .dwExtraInfo = OWN};
    SendInput(1, &input, sizeof input);
}
