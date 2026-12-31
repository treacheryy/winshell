#include "media.h"

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Storage.Streams.h>

#include "apps.h"

using namespace winrt::Windows::Media::Control;
using Manager = GlobalSystemMediaTransportControlsSessionManager;
using Session = GlobalSystemMediaTransportControlsSession;
using Status = GlobalSystemMediaTransportControlsSessionPlaybackStatus;
using Repeat = winrt::Windows::Media::MediaPlaybackAutoRepeatMode;

struct MediaSession {
    Session session{nullptr};
    Session::MediaPropertiesChanged_revoker track;
    Session::PlaybackInfoChanged_revoker playback;
    Session::TimelinePropertiesChanged_revoker timeline;
};

static QString text(const winrt::hstring& from) {
    return QString::fromWCharArray(from.c_str(), qsizetype(from.size()));
}

static qreal seconds(winrt::Windows::Foundation::TimeSpan span) {
    return std::chrono::duration<double>(span).count();
}

/// Programs close while they're being asked.
template <class F>
static void attempt(F&& work) {
    try {
        work();
    } catch (const winrt::hresult_error& error) {
        qDebug().noquote() << "Media:" << text(error.message());
    }
}

// MediaPlayer

MediaPlayer::MediaPlayer(const QString& id, QObject* parent) : QObject(parent), m_id(id) {
    m_tick.setInterval(1000);
    connect(&m_tick, &QTimer::timeout, this, &MediaPlayer::positionChanged);
    connect(DesktopEntries::instance()->applications(), &ObjectModel::valuesChanged, this, &MediaPlayer::identityChanged);
}

QString MediaPlayer::identity() const {
    const QString id = m_id.section(u'#', 0, 0);
    const DesktopEntry* entry = DesktopEntries::instance()->heuristicLookup(id);
    return entry ? entry->name : QFileInfo(id).completeBaseName();
}

QString MediaPlayer::icon() const {
    const QString id = m_id.section(u'#', 0, 0);
    const DesktopEntry* entry = DesktopEntries::instance()->heuristicLookup(id);
    return entry ? iconUrl(entry->id, {entry->name, entry->path}) : iconUrl(id);
}

void MediaPlayer::take(const Song& song) {
    if (song == m_track) return;
    m_track = song;
    m_number++;
    Q_EMIT trackChanged();
    Q_EMIT postTrackChanged();
}

void MediaPlayer::take(const Playback& playback) {
    if (playback == m_playback) return;
    // Where it stands now is where it goes on from.
    m_timeline.position = position();
    m_timeline.age = 0;
    m_since.start();
    m_playback = playback;
    isPlaying() ? m_tick.start() : m_tick.stop();
    Q_EMIT stateChanged();
    Q_EMIT positionChanged();
}

void MediaPlayer::take(const Timeline& timeline) {
    m_timeline = timeline;
    m_since.start();
    Q_EMIT positionChanged();
}

qreal MediaPlayer::position() const {
    const qreal at = m_timeline.position + (isPlaying() && m_since.isValid() ? m_timeline.age + m_since.elapsed() / 1000.0 : 0);
    return m_timeline.length > 0 ? qMin(at, m_timeline.length) : at;
}

void MediaPlayer::setPosition(qreal to) {
    to = qBound(0.0, to, m_timeline.length > 0 ? m_timeline.length : to);
    attempt([&] { m_session->session.TryChangePlaybackPositionAsync(qint64(to * 1e7)); });
    take(Timeline{to, m_timeline.length, 0});
}

void MediaPlayer::play() {
    attempt([&] { m_session->session.TryPlayAsync(); });
}

void MediaPlayer::pause() {
    attempt([&] { m_session->session.TryPauseAsync(); });
}

void MediaPlayer::stop() {
    attempt([&] { m_session->session.TryStopAsync(); });
}

void MediaPlayer::togglePlaying() {
    attempt([&] { m_session->session.TryTogglePlayPauseAsync(); });
}

void MediaPlayer::next() {
    attempt([&] { m_session->session.TrySkipNextAsync(); });
}

void MediaPlayer::previous() {
    attempt([&] { m_session->session.TrySkipPreviousAsync(); });
}

void MediaPlayer::setShuffle(bool on) {
    attempt([&] { m_session->session.TryChangeShuffleActiveAsync(on); });
}

void MediaPlayer::setLoop(Loop loop) {
    attempt([&] { m_session->session.TryChangeAutoRepeatModeAsync(loop == Track ? Repeat::Track : loop == Playlist ? Repeat::List : Repeat::None); });
}

// Media

static Manager manager{nullptr};

Media::Media() {
    m_work.setMaxThreadCount(1);
    m_work.setExpiryTimeout(-1);
    m_work.start([this] {
        needCom();
        // Pictures of the day before.
        const QDir old(QDir::tempPath() + QStringLiteral("/winshell-art"));
        for (const QFileInfo& file : old.entryInfoList(QDir::Files))
            if (file.lastModified().daysTo(QDateTime::currentDateTime()) > 0) QFile::remove(file.filePath());
    });
    begin();
}

void Media::begin() {
    m_work.start([this] {
        needCom();
        attempt([this] {
            manager = Manager::RequestAsync().get();
            if (!manager) return;
            manager.SessionsChanged([this](auto&&...) { queue(this, [this] { list(); }); });
            manager.CurrentSessionChanged([this](auto&&...) { queue(this, [this] { list(); }); });
        });
        queue(this, [this, ready = bool(manager)] {
            if (ready) list();
            // Its service starts together with everything else when signing in.
            else QTimer::singleShot(3000, this, &Media::begin);
        });
    });
}

MediaPlayer* Media::find(const QString& id) const {
    for (QObject* o : m_model.values())
        if (static_cast<MediaPlayer*>(o)->id() == id) return static_cast<MediaPlayer*>(o);
    return nullptr;
}

void Media::list() {
    m_work.start([this] {
        needCom();
        attempt([this] {
            if (!manager) return;
            QList<QPair<QString, Session>> found;
            QString active;
            const Session current = manager.GetCurrentSession();
            const auto sessions = manager.GetSessions();
            if (!sessions) return;
            for (const Session& session : sessions) {
                QString id = text(session.SourceAppUserModelId());
                // A browser can have several.
                for (int n = 2; std::any_of(found.begin(), found.end(), [&](const auto& f) { return f.first == id; }); n++) id = id.section(u'#', 0, 0) + u'#' + QString::number(n);
                if (current && active.isEmpty() && session.SourceAppUserModelId() == current.SourceAppUserModelId()) active = id;
                found.append({id, session});
            }
            queue(this, [this, found, active] {
                const QList<QObject*> old = m_model.values();
                QList<QObject*> next;
                for (const auto& [id, session] : found) {
                    MediaPlayer* player = find(id);
                    if (!player) player = new MediaPlayer(id, this);
                    auto state = std::make_shared<MediaSession>();
                    const auto again = [this, id](int part) { return [this, id, part](auto&&...) { queue(this, [this, id, part] { read(id, part); }); }; };
                    attempt([&] {
                        state->session = session;
                        state->track = session.MediaPropertiesChanged(winrt::auto_revoke, again(TrackPart));
                        state->playback = session.PlaybackInfoChanged(winrt::auto_revoke, again(PlaybackPart));
                        state->timeline = session.TimelinePropertiesChanged(winrt::auto_revoke, again(TimelinePart));
                    });
                    player->m_session = state;
                    next.append(player);
                }
                m_model.sync(next);
                for (QObject* o : old)
                    if (!next.contains(o)) o->deleteLater();
                for (const auto& [id, session] : found) read(id, TrackPart | PlaybackPart | TimelinePart);
                MediaPlayer* player = find(active);
                // Windows names none when all of them are paused.
                if (!player && !next.isEmpty()) player = next.contains(m_active) ? m_active.get() : static_cast<MediaPlayer*>(next[0]);
                if (player != m_active) {
                    m_active = player;
                    Q_EMIT activePlayerChanged();
                }
            });
        });
    });
}

/// Saves the picture, so that anything can show it. Empty without one.
static QString picture(const winrt::Windows::Storage::Streams::IRandomAccessStreamReference& reference) {
    if (!reference) return {};
    const auto stream = reference.OpenReadAsync().get();
    if (!stream) return {};
    const auto size = uint32_t(qMin<uint64_t>(stream.Size(), 32 << 20));
    winrt::Windows::Storage::Streams::Buffer buffer(size);
    const auto read = stream.ReadAsync(buffer, size, winrt::Windows::Storage::Streams::InputStreamOptions::None).get();
    const QByteArray data(reinterpret_cast<const char*>(read.data()), read.Length());
    if (data.isEmpty()) return {};
    const QString folder = QDir::tempPath() + QStringLiteral("/winshell-art/");
    const QString path = folder + QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha1).toHex());
    if (!QFile::exists(path)) {
        QDir().mkpath(folder);
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) return {};
    }
    return QUrl::fromLocalFile(path).toString();
}

void Media::read(const QString& id, int parts) {
    const MediaPlayer* player = find(id);
    if (!player) return;
    m_work.start([this, id, parts, session = player->m_session->session] {
        needCom();
        const auto give = [this, id](auto value) {
            queue(this, [this, id, value] {
                if (MediaPlayer* to = find(id)) to->take(value);
            });
        };
        attempt([&] {
            if (!(parts & PlaybackPart)) return;
            // Of a program that just closed they come back empty, without an error.
            const auto info = session.GetPlaybackInfo();
            const auto can = info ? info.Controls() : nullptr;
            if (!can) return;
            MediaPlayer::Playback p;
            p.state = info.PlaybackStatus() == Status::Playing ? MediaPlayer::Playing : info.PlaybackStatus() == Status::Paused ? MediaPlayer::Paused : MediaPlayer::Stopped;
            p.play = can.IsPlayEnabled();
            p.pause = can.IsPauseEnabled();
            p.toggle = can.IsPlayPauseToggleEnabled();
            p.next = can.IsNextEnabled();
            p.previous = can.IsPreviousEnabled();
            p.seek = can.IsPlaybackPositionEnabled();
            p.canShuffle = can.IsShuffleEnabled();
            p.canLoop = can.IsRepeatEnabled();
            if (const auto shuffle = info.IsShuffleActive()) p.shuffle = shuffle.Value();
            if (const auto repeat = info.AutoRepeatMode()) p.loop = repeat.Value() == Repeat::Track ? MediaPlayer::Track : repeat.Value() == Repeat::List ? MediaPlayer::Playlist : MediaPlayer::None;
            give(p);
        });
        attempt([&] {
            if (!(parts & TimelinePart)) return;
            const auto line = session.GetTimelineProperties();
            if (!line) return;
            const qreal age = seconds(winrt::clock::now() - line.LastUpdatedTime());
            give(MediaPlayer::Timeline{seconds(line.Position() - line.StartTime()), seconds(line.EndTime() - line.StartTime()), age > 0 && age < 86400 ? age : 0});
        });
        attempt([&] {
            if (!(parts & TrackPart)) return;
            const auto media = session.TryGetMediaPropertiesAsync().get();
            if (!media) return;
            MediaPlayer::Song song{text(media.Title()), text(media.Artist()), text(media.AlbumTitle()), text(media.AlbumArtist()), {}};
            attempt([&] { song.art = picture(media.Thumbnail()); });
            give(song);
        });
    });
}
