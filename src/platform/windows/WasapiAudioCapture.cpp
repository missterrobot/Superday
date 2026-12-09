#include "platform/common/AudioCapture.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <windows.h>

#include "audio/AudioConvert.h"

#include <QHash>
#include <QTimer>
#include <mmsystem.h>

#include <memory>
#include <vector>

namespace ic {
namespace {

class WasapiAudioCapture final : public AudioCaptureService {
public:
    explicit WasapiAudioCapture(QObject *parent = nullptr)
        : AudioCaptureService(parent)
        , timer_(new QTimer(this))
    {
        timer_->setInterval(20);
        connect(timer_, &QTimer::timeout, this, &WasapiAudioCapture::pump);
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        comReady_ = true;
    }

    ~WasapiAudioCapture() override
    {
        stop();
        if (comReady_)
            CoUninitialize();
    }

    QString backendName() const override { return QStringLiteral("WASAPI"); }

    void refreshDevices() override
    {
        devices_.clear();
        IMMDeviceEnumerator *enumerator = nullptr;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator)))) {
            emit captureError(QStringLiteral("WASAPI device enumeration failed."));
            return;
        }
        outputForLabel_.clear();
        IMMDeviceCollection *collection = nullptr;
        enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &collection);
        UINT count = 0;
        if (collection)
            collection->GetCount(&count);
        for (UINT i = 0; i < count; ++i) {
            IMMDevice *device = nullptr;
            collection->Item(i, &device);
            if (!device)
                continue;
            QString friendly;
            IPropertyStore *store = nullptr;
            if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &store)) && store) {
                PROPVARIANT value;
                PropVariantInit(&value);
                if (SUCCEEDED(store->GetValue(PKEY_Device_FriendlyName, &value)) && value.vt == VT_LPWSTR && value.pwszVal)
                    friendly = QString::fromWCharArray(value.pwszVal);
                PropVariantClear(&value);
                store->Release();
            }
            LPWSTR id = nullptr;
            if (SUCCEEDED(device->GetId(&id)) && id) {
                QString label = QStringLiteral("PC output — ") + (friendly.isEmpty() ? QString::fromWCharArray(id) : friendly);
                if (outputForLabel_.contains(label))
                    label += QStringLiteral(" (") + QString::number(i) + QLatin1Char(')');
                outputForLabel_.insert(label, QString::fromWCharArray(id));
                devices_.push_back(label);
                CoTaskMemFree(id);
            }
            device->Release();
        }
        if (collection)
            collection->Release();
        enumerator->Release();
        emit devicesChanged();
    }

    QStringList devices() const override { return devices_; }

    void start(const QString &source) override
    {
        stop();
        IMMDeviceEnumerator *enumerator = nullptr;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator)))) {
            emit captureError(QStringLiteral("WASAPI is unavailable."));
            return;
        }
        IMMDevice *device = nullptr;
        const QString id = outputForLabel_.value(source);
        HRESULT found = E_FAIL;
        if (!id.isEmpty())
            found = enumerator->GetDevice(reinterpret_cast<LPCWSTR>(id.utf16()), &device);
        else
            found = enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device);
        enumerator->Release();
        if (FAILED(found) || !device) {
            emit captureError(QStringLiteral("No default audio endpoint is available."));
            return;
        }
        if (FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void **>(&client_)))) {
            device->Release();
            emit captureError(QStringLiteral("Could not activate the audio client."));
            return;
        }
        device->Release();
        WAVEFORMATEX *mix = nullptr;
        client_->GetMixFormat(&mix);
        if (!mix) {
            emit captureError(QStringLiteral("The audio device did not report a mix format."));
            return;
        }
        mix_ = *mix;
        const DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_LOOPBACK;
        if (FAILED(client_->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 200000, 0, mix, nullptr))) {
            CoTaskMemFree(mix);
            emit captureError(QStringLiteral("Could not initialize WASAPI capture."));
            return;
        }
        CoTaskMemFree(mix);
        client_->GetService(IID_PPV_ARGS(&capture_));
        client_->Start();
        timer_->start();
        emit captureState(QStringLiteral("listening"));
    }

    void stop() override
    {
        timer_->stop();
        if (client_)
            client_->Stop();
        if (capture_) {
            capture_->Release();
            capture_ = nullptr;
        }
        if (client_) {
            client_->Release();
            client_ = nullptr;
        }
        emit captureState(QStringLiteral("stopped"));
    }

    bool startPlayback(const QByteArray &pcm16, int sampleRate, int channels) override
    {
        Q_UNUSED(pcm16);
        stopPlayback();
        if (sampleRate <= 0 || channels <= 0)
            return false;
        WAVEFORMATEX format{};
        format.wFormatTag = WAVE_FORMAT_PCM;
        format.nChannels = WORD(qBound(1, channels, 8));
        format.nSamplesPerSec = DWORD(sampleRate);
        format.wBitsPerSample = 16;
        format.nBlockAlign = format.nChannels * 2;
        format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
        return waveOutOpen(&wave_, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR;
    }

    void writePlayback(const QByteArray &pcm16) override
    {
        if (pcm16.isEmpty() || !wave_)
            return;
        auto chunk = std::make_unique<PlaybackChunk>();
        chunk->data = pcm16;
        chunk->header.lpData = chunk->data.data();
        chunk->header.dwBufferLength = DWORD(chunk->data.size());
        if (waveOutPrepareHeader(wave_, &chunk->header, sizeof(WAVEHDR)) != MMSYSERR_NOERROR)
            return;
        if (waveOutWrite(wave_, &chunk->header, sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
            waveOutUnprepareHeader(wave_, &chunk->header, sizeof(WAVEHDR));
            return;
        }
        playbackChunks_.push_back(std::move(chunk));
    }

    void stopPlayback() override
    {
        if (wave_) {
            waveOutReset(wave_);
            for (auto &chunk : playbackChunks_)
                waveOutUnprepareHeader(wave_, &chunk->header, sizeof(WAVEHDR));
            waveOutClose(wave_);
            wave_ = nullptr;
        }
        playbackChunks_.clear();
    }

    void setPlaybackPaused(bool paused) override
    {
        if (!wave_)
            return;
        if (paused)
            waveOutPause(wave_);
        else
            waveOutRestart(wave_);
    }

private:
    void pump()
    {
        if (!capture_)
            return;
        UINT32 packet = 0;
        while (SUCCEEDED(capture_->GetNextPacketSize(&packet)) && packet > 0) {
            BYTE *data = nullptr;
            UINT32 frames = 0;
            DWORD flags = 0;
            if (FAILED(capture_->GetBuffer(&data, &frames, &flags, nullptr, nullptr)))
                break;
            const int bytes = int(frames * mix_.nBlockAlign);
            QByteArray raw(reinterpret_cast<const char *>(data), bytes);
            capture_->ReleaseBuffer(frames);
            if (flags & AUDCLNT_BUFFERFLAGS_SILENT)
                continue;
            AudioFormat format;
            format.sampleRate = int(mix_.nSamplesPerSec);
            format.channels = mix_.nChannels;
            if (mix_.wFormatTag != WAVE_FORMAT_PCM || mix_.wBitsPerSample != 16)
                continue;
            const QByteArray pcm = AudioConvert::toPcm16Mono(raw, format, 24000);
            emit levelChanged(AudioConvert::rmsLevel(pcm));
            emit pcmReady(pcm);
        }
    }

    struct PlaybackChunk {
        QByteArray data;
        WAVEHDR header{};
    };

    QTimer *timer_ = nullptr;
    QStringList devices_;
    QHash<QString, QString> outputForLabel_;
    std::vector<std::unique_ptr<PlaybackChunk>> playbackChunks_;
    HWAVEOUT wave_ = nullptr;
    IAudioClient *client_ = nullptr;
    IAudioCaptureClient *capture_ = nullptr;
    WAVEFORMATEX mix_{};
    bool comReady_ = false;
};

}  // namespace

AudioCaptureService *createAudioCapture(QObject *parent)
{
    return new WasapiAudioCapture(parent);
}

}  // namespace ic
#endif
