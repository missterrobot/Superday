#include "platform/common/AudioCapture.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <windows.h>

#include "audio/AudioConvert.h"

#include <QTimer>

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
        IMMDeviceCollection *collection = nullptr;
        enumerator->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, &collection);
        UINT count = 0;
        if (collection)
            collection->GetCount(&count);
        for (UINT i = 0; i < count; ++i) {
            IMMDevice *device = nullptr;
            collection->Item(i, &device);
            LPWSTR id = nullptr;
            if (device && SUCCEEDED(device->GetId(&id)) && id) {
                devices_.push_back(QString::fromWCharArray(id));
                CoTaskMemFree(id);
            }
            if (device)
                device->Release();
        }
        if (collection)
            collection->Release();
        enumerator->Release();
        devices_.push_front(QStringLiteral("default-microphone"));
        devices_.push_back(QStringLiteral("default-loopback"));
        emit devicesChanged();
    }

    QStringList devices() const override { return devices_; }

    void start(const QString &source) override
    {
        stop();
        const bool loopback = source == QStringLiteral("default-loopback");
        IMMDeviceEnumerator *enumerator = nullptr;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator)))) {
            emit captureError(QStringLiteral("WASAPI is unavailable."));
            return;
        }
        IMMDevice *device = nullptr;
        const HRESULT found = enumerator->GetDefaultAudioEndpoint(loopback ? eRender : eCapture, eConsole, &device);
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
        const DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | (loopback ? AUDCLNT_STREAMFLAGS_LOOPBACK : 0);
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

    QTimer *timer_ = nullptr;
    QStringList devices_;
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
