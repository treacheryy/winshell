#pragma once
#include <audioclient.h>
#include <wrl/client.h>

#include <complex>

#include "native.h"

/// What the speakers play right now, as bars from low to high tones.
class AudioSpectrum : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(int bars MEMBER m_bars NOTIFY barsChanged)
    /// 0 to 1 for each bar. Quiet music fills them as well as loud.
    Q_PROPERTY(QList<qreal> values READ values NOTIFY valuesChanged)

public:
    explicit AudioSpectrum(QObject* parent = nullptr);
    ~AudioSpectrum() override { setRunning(false); }
    bool running() const { return m_timer.isActive(); }
    void setRunning(bool running);
    QList<qreal> values() const { return m_values; }

    using Wave = std::vector<std::complex<float>>;
    /// As many samples as a power of two.
    static void transform(Wave& wave);
    /// The strongest tone in each bar, between 50 and 10000 Hz.
    static QList<qreal> strengths(const std::vector<float>& samples, int rate, int bars);

Q_SIGNALS:
    void runningChanged();
    void barsChanged();
    void valuesChanged();

private:
    bool open();
    void step();
    QTimer m_timer;
    Microsoft::WRL::ComPtr<IAudioClient> m_client;
    Microsoft::WRL::ComPtr<IAudioCaptureClient> m_capture;
    int m_bars = 50, m_rate = 48000, m_channels = 2;
    qreal m_loudest = 0;
    std::vector<float> m_samples;
    QList<qreal> m_values;
    QElapsedTimer m_silence;
};
