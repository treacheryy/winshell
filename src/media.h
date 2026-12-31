#pragma once
#include "model.h"
#include "native.h"

struct MediaSession;

/// A program that plays music or a video.
class MediaPlayer : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("In Media.players")
    Q_PROPERTY(QString id READ id CONSTANT)
    /// Name of the program.
    Q_PROPERTY(QString identity READ identity NOTIFY identityChanged)
    Q_PROPERTY(QString desktopEntry READ id CONSTANT)
    Q_PROPERTY(QString dbusName READ id CONSTANT)
    /// Another number for each track.
    Q_PROPERTY(int uniqueId READ uniqueId NOTIFY trackChanged)
    Q_PROPERTY(QString icon READ icon CONSTANT)
    Q_PROPERTY(QString trackTitle READ title NOTIFY trackChanged)
    Q_PROPERTY(QString trackArtist READ artist NOTIFY trackChanged)
    Q_PROPERTY(QString trackAlbum READ album NOTIFY trackChanged)
    Q_PROPERTY(QString trackAlbumArtist READ albumArtist NOTIFY trackChanged)
    Q_PROPERTY(QString trackArtUrl READ art NOTIFY trackChanged)
    /// Seconds. Writing it seeks.
    Q_PROPERTY(qreal position READ position WRITE setPosition NOTIFY positionChanged)
    Q_PROPERTY(qreal length READ length NOTIFY positionChanged)
    Q_PROPERTY(bool positionSupported READ lengthSupported NOTIFY positionChanged)
    Q_PROPERTY(bool lengthSupported READ lengthSupported NOTIFY positionChanged)
    Q_PROPERTY(State playbackState READ state NOTIFY stateChanged)
    Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY stateChanged)
    Q_PROPERTY(bool canControl READ canControl CONSTANT)
    Q_PROPERTY(bool canPlay READ canPlay NOTIFY stateChanged)
    Q_PROPERTY(bool canPause READ canPause NOTIFY stateChanged)
    Q_PROPERTY(bool canTogglePlaying READ canToggle NOTIFY stateChanged)
    Q_PROPERTY(bool canGoNext READ canGoNext NOTIFY stateChanged)
    Q_PROPERTY(bool canGoPrevious READ canGoPrevious NOTIFY stateChanged)
    Q_PROPERTY(bool canSeek READ canSeek NOTIFY stateChanged)
    Q_PROPERTY(bool shuffle READ shuffle WRITE setShuffle NOTIFY stateChanged)
    Q_PROPERTY(bool shuffleSupported READ shuffleSupported NOTIFY stateChanged)
    Q_PROPERTY(Loop loopState READ loop WRITE setLoop NOTIFY stateChanged)
    Q_PROPERTY(bool loopSupported READ loopSupported NOTIFY stateChanged)
    /// Windows has the volume of a program in its mixer, see Audio.
    Q_PROPERTY(bool volumeSupported READ volumeSupported CONSTANT)

public:
    enum State { Stopped, Playing, Paused };
    Q_ENUM(State)
    enum Loop { None, Track, Playlist };
    Q_ENUM(Loop)

    struct Song {
        QString title, artist, album, albumArtist, art;
        bool operator==(const Song&) const = default;
    };
    struct Playback {
        State state = Stopped;
        bool play = false, pause = false, toggle = false, next = false, previous = false, seek = false, shuffle = false, canShuffle = false, canLoop = false;
        Loop loop = None;
        bool operator==(const Playback&) const = default;
    };
    struct Timeline {
        qreal position = 0, length = 0, age = 0;
    };

    MediaPlayer(const QString& id, QObject* parent);
    QString id() const { return m_id; }
    QString identity() const;
    QString icon() const;
    int uniqueId() const { return m_number; }
    bool volumeSupported() const { return false; }
    QString title() const { return m_track.title; }
    QString artist() const { return m_track.artist; }
    QString album() const { return m_track.album; }
    QString albumArtist() const { return m_track.albumArtist; }
    QString art() const { return m_track.art; }
    qreal position() const;
    void setPosition(qreal seconds);
    qreal length() const { return m_timeline.length; }
    bool lengthSupported() const { return m_timeline.length > 0; }
    State state() const { return m_playback.state; }
    bool isPlaying() const { return m_playback.state == Playing; }
    bool canControl() const { return true; }
    bool canPlay() const { return m_playback.play; }
    bool canPause() const { return m_playback.pause; }
    bool canToggle() const { return m_playback.toggle || m_playback.play || m_playback.pause; }
    bool canGoNext() const { return m_playback.next; }
    bool canGoPrevious() const { return m_playback.previous; }
    bool canSeek() const { return m_playback.seek; }
    bool shuffle() const { return m_playback.shuffle; }
    void setShuffle(bool on);
    bool shuffleSupported() const { return m_playback.canShuffle; }
    Loop loop() const { return m_playback.loop; }
    void setLoop(Loop loop);
    bool loopSupported() const { return m_playback.canLoop; }

    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void togglePlaying();
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    /// By seconds from where it is.
    Q_INVOKABLE void seek(qreal offset) { setPosition(position() + offset); }

Q_SIGNALS:
    void identityChanged();
    void trackChanged();
    void postTrackChanged();
    void positionChanged();
    void stateChanged();

private:
    friend class Media;
    void take(const Song& song);
    void take(const Playback& playback);
    void take(const Timeline& timeline);
    QString m_id;
    Song m_track;
    int m_number = 0;
    Playback m_playback;
    Timeline m_timeline;
    QElapsedTimer m_since;
    QTimer m_tick;
    std::shared_ptr<MediaSession> m_session;
};

/// Everything that shows up in the media controls of Windows.
class Media : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    SHARED_SINGLETON(Media)
    Q_PROPERTY(ObjectModel* players READ players CONSTANT)
    /// The one the media keys would reach. Null when nothing plays.
    Q_PROPERTY(MediaPlayer* activePlayer READ activePlayer NOTIFY activePlayerChanged)

public:
    ObjectModel* players() { return &m_model; }
    MediaPlayer* activePlayer() const { return m_active; }

Q_SIGNALS:
    void activePlayerChanged();

private:
    enum Part { TrackPart = 1, PlaybackPart = 2, TimelinePart = 4 };
    void begin();
    void list();
    void read(const QString& id, int parts);
    MediaPlayer* find(const QString& id) const;
    ObjectModel m_model;
    QPointer<MediaPlayer> m_active;
    /// One after the other, programs take their time to answer.
    QThreadPool m_work;
};
