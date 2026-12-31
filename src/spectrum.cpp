#include "spectrum.h"

#include <ksmedia.h>
#include <mmdeviceapi.h>
#include <mmreg.h>

#include "audio.h"

using Microsoft::WRL::ComPtr;

static constexpr int SAMPLES = 4096;

AudioSpectrum::AudioSpectrum(QObject* parent) : QObject(parent), m_samples(SAMPLES) {
    m_timer.setTimerType(Qt::PreciseTimer);
    m_timer.setInterval(16);
    connect(&m_timer, &QTimer::timeout, this, &AudioSpectrum::step);
    // Other speakers, another stream.
    connect(Audio::instance(), &Audio::defaultsChanged, this, [this] {
        if (running()) open();
    });
}

void AudioSpectrum::setRunning(bool running) {
    if (running == m_timer.isActive()) return;
    if (running) {
        open();
        m_timer.start();
    } else {
        m_timer.stop();
        m_capture.Reset();
        m_client.Reset();
        m_values.clear();
        Q_EMIT valuesChanged();
    }
    Q_EMIT runningChanged();
}

bool AudioSpectrum::open() {
    m_capture.Reset();
    m_client.Reset();
    std::fill(m_samples.begin(), m_samples.end(), 0.f);
    ComPtr<IMMDeviceEnumerator> all;
    ComPtr<IMMDevice> device;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&all))) || FAILED(all->GetDefaultAudioEndpoint(eRender, eMultimedia, &device)) || FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &m_client))) return false;
    WAVEFORMATEX* format = nullptr;
    if (FAILED(m_client->GetMixFormat(&format))) return false;
    m_rate = int(format->nSamplesPerSec);
    m_channels = format->nChannels;
    const bool floats = format->wFormatTag == WAVE_FORMAT_IEEE_FLOAT || (format->wFormatTag == WAVE_FORMAT_EXTENSIBLE && reinterpret_cast<WAVEFORMATEXTENSIBLE*>(format)->SubFormat == KSDATAFORMAT_SUBTYPE_IEEE_FLOAT);
    const bool ok = floats && SUCCEEDED(m_client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, 2000000, 0, format, nullptr)) && SUCCEEDED(m_client->GetService(IID_PPV_ARGS(&m_capture))) && SUCCEEDED(m_client->Start());
    CoTaskMemFree(format);
    if (!ok) m_capture.Reset();
    return ok;
}

void AudioSpectrum::transform(Wave& wave) {
    const size_t count = wave.size();
    for (size_t i = 1, j = 0; i < count; i++) {
        size_t bit = count >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(wave[i], wave[j]);
    }
    for (size_t length = 2; length <= count; length <<= 1) {
        const auto turn = std::polar(1.f, float(-2 * M_PI / double(length)));
        for (size_t at = 0; at < count; at += length) {
            std::complex<float> w = 1;
            for (size_t k = 0; k < length / 2; k++, w *= turn) {
                const auto a = wave[at + k], b = wave[at + k + length / 2] * w;
                wave[at + k] = a + b;
                wave[at + k + length / 2] = a - b;
            }
        }
    }
}

QList<qreal> AudioSpectrum::strengths(const std::vector<float>& samples, int rate, int bars) {
    const auto count = int(samples.size());
    Wave wave(samples.size());
    for (int i = 0; i < count; i++) wave[i] = samples[i] * float(0.5 - 0.5 * std::cos(2 * M_PI * i / (count - 1)));
    transform(wave);
    QList<qreal> out;
    const auto place = [&](int bar) { return 50 * std::pow(200.0, double(bar) / bars) * count / rate; };
    for (int bar = 0; bar < bars; bar++) {
        const int from = qBound(1, int(place(bar)), count / 2 - 1), to = qBound(from + 1, int(place(bar + 1)), count / 2);
        float strongest = 0;
        for (int i = from; i < to; i++) strongest = qMax(strongest, std::abs(wave[i]));
        // High tones carry less energy than low ones and would hardly show.
        out.append(strongest * std::sqrt(from));
    }
    return out;
}

void AudioSpectrum::step() {
    if (!m_capture) return;
    UINT32 waiting = 0;
    bool heard = false;
    while (true) {
        const HRESULT result = m_capture->GetNextPacketSize(&waiting);
        // The format of the speakers has changed.
        if (result == AUDCLNT_E_DEVICE_INVALIDATED) return void(open());
        if (FAILED(result) || !waiting) break;
        BYTE* data = nullptr;
        UINT32 frames = 0;
        DWORD flags = 0;
        if (FAILED(m_capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr))) break;
        const auto* from = reinterpret_cast<const float*>(data);
        const int skip = qMax(0, int(frames) - SAMPLES), fresh = int(frames) - skip;
        std::move(m_samples.begin() + fresh, m_samples.end(), m_samples.begin());
        for (int i = 0; i < fresh; i++) {
            float sum = 0;
            for (int c = 0; c < m_channels && !(flags & AUDCLNT_BUFFERFLAGS_SILENT); c++) sum += from[(skip + i) * m_channels + c];
            m_samples[size_t(SAMPLES - fresh + i)] = sum / float(m_channels);
        }
        m_capture->ReleaseBuffer(frames);
        heard = true;
    }
    if (heard) m_silence.start();
    // Windows sends nothing at all while no program plays.
    else if (!m_silence.isValid() || m_silence.elapsed() > 100) std::fill(m_samples.begin(), m_samples.end(), 0.f);
    const QList<qreal> now = strengths(m_samples, m_rate, m_bars);
    const qreal loudest = now.isEmpty() ? 0 : *std::max_element(now.begin(), now.end());
    m_loudest = qMax(loudest, m_loudest * 0.995);
    QList<qreal> next(now.size());
    for (qsizetype i = 0; i < now.size(); i++) next[i] = qMax(m_loudest > 1e-3 ? now[i] / m_loudest : 0, m_values.value(i) * 0.85 - 0.002);
    if (next == m_values) return;
    m_values = next;
    Q_EMIT valuesChanged();
}
