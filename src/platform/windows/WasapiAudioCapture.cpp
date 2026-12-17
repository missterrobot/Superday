#include "platform/common/AudioCapture.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <mmreg.h>
#include <mmsystem.h>
#include <tlhelp32.h>

#if defined(__has_include)
#  if __has_include(<audioclientactivationparams.h>)
#    include <audioclientactivationparams.h>
#    define IC_HAVE_AUDIO_ACTIVATION_PARAMS 1
#  endif
#endif

#ifndef IC_HAVE_AUDIO_ACTIVATION_PARAMS
typedef enum {
    AUDIOCLIENT_ACTIVATION_TYPE_DEFAULT = 0,
    AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK = 1
} AUDIOCLIENT_ACTIVATION_TYPE;

typedef enum {
    PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE = 0,
    PROCESS_LOOPBACK_MODE_EXCLUDE_TARGET_PROCESS_TREE = 1
} PROCESS_LOOPBACK_MODE;

typedef struct {
    DWORD TargetProcessId;
    PROCESS_LOOPBACK_MODE ProcessLoopbackMode;
} AUDIOCLIENT_PROCESS_LOOPBACK_PARAMS;

typedef struct {
    AUDIOCLIENT_ACTIVATION_TYPE ActivationType;
    union {
        AUDIOCLIENT_PROCESS_LOOPBACK_PARAMS ProcessLoopbackParams;
    };
} AUDIOCLIENT_ACTIVATION_PARAMS;

#ifndef VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK
#define VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK L"VAD\\Process_Loopback"
#endif
#endif

#include "audio/AudioConvert.h"

#include <QCoreApplication>
#include <QHash>
#include <QMetaObject>
#include <QSet>
#include <QTimer>

#include <cstring>
#include <memory>
#include <vector>

namespace ic {
namespace {

void releaseMarshalled(IStream *stream)
{
    if (!stream)
        return;
    IUnknown *unknown = nullptr;
    if (SUCCEEDED(CoGetInterfaceAndReleaseStream(stream, IID_IUnknown, reinterpret_cast<void **>(&unknown))) && unknown)
        unknown->Release();
}

struct CaptureLife {
    bool alive = true;
};

// MinGW does not export PKEY_Device_FriendlyName. The key is DEVPKEY_Device_FriendlyName.
const PROPERTYKEY kFriendlyName{ {0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}}, 14 };

bool audioSubformat(const GUID &guid, unsigned long kind)
{
    const unsigned char tail[8] = {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71};
    return guid.Data1 == kind && guid.Data2 == 0x0000 && guid.Data3 == 0x0010 && std::memcmp(guid.Data4, tail, 8) == 0;
}

bool describeFormat(const WAVEFORMATEX *mix, AudioFormat &format)
{
    if (!mix || mix->nChannels < 1 || mix->nSamplesPerSec < 1)
        return false;
    format.sampleRate = int(mix->nSamplesPerSec);
    format.channels = int(mix->nChannels);
    const auto accept = [&](AudioFormat::Encoding encoding, int bits) {
        if (mix->wBitsPerSample != bits)
            return false;
        format.encoding = encoding;
        return true;
    };
    if (mix->wFormatTag == WAVE_FORMAT_PCM)
        return accept(AudioFormat::Encoding::S16LE, 16);
    if (mix->wFormatTag == WAVE_FORMAT_IEEE_FLOAT)
        return accept(AudioFormat::Encoding::F32LE, 32);
    if (mix->wFormatTag == WAVE_FORMAT_EXTENSIBLE && mix->cbSize >= sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX)) {
        const auto *extensible = reinterpret_cast<const WAVEFORMATEXTENSIBLE *>(mix);
        if (audioSubformat(extensible->SubFormat, 1))
            return accept(AudioFormat::Encoding::S16LE, 16);
        if (audioSubformat(extensible->SubFormat, 3))
            return accept(AudioFormat::Encoding::F32LE, 32);
    }
    return false;
}

class WasapiAudioCapture;

class ActivationHandler final : public IActivateAudioInterfaceCompletionHandler {
public:
    ActivationHandler(WasapiAudioCapture *owner, std::shared_ptr<CaptureLife> life, unsigned generation, DWORD pid)
        : owner_(owner)
        , life_(std::move(life))
        , generation_(generation)
        , pid_(pid)
    {
    }

    STDMETHODIMP QueryInterface(REFIID riid, void **out) override
    {
        if (!out)
            return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IActivateAudioInterfaceCompletionHandler)) {
            *out = static_cast<IActivateAudioInterfaceCompletionHandler *>(this);
            AddRef();
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }

    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&refs_); }

    STDMETHODIMP_(ULONG) Release() override
    {
        const ULONG left = InterlockedDecrement(&refs_);
        if (left == 0)
            delete this;
        return left;
    }

    STDMETHODIMP ActivateCompleted(IActivateAudioInterfaceAsyncOperation *operation) override;

private:
    WasapiAudioCapture *owner_ = nullptr;
    std::shared_ptr<CaptureLife> life_;
    unsigned generation_ = 0;
    DWORD pid_ = 0;
    LONG refs_ = 1;
};

class EndpointNotifications final : public IMMNotificationClient {
public:
    EndpointNotifications(WasapiAudioCapture *owner, std::shared_ptr<CaptureLife> life)
        : owner_(owner)
        , life_(std::move(life))
    {
    }

    void detach() { owner_ = nullptr; }

    STDMETHODIMP QueryInterface(REFIID riid, void **out) override
    {
        if (!out)
            return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IMMNotificationClient)) {
            *out = static_cast<IMMNotificationClient *>(this);
            AddRef();
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }

    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&refs_); }

    STDMETHODIMP_(ULONG) Release() override
    {
        const ULONG left = InterlockedDecrement(&refs_);
        if (left == 0)
            delete this;
        return left;
    }

    STDMETHODIMP OnDeviceStateChanged(LPCWSTR, DWORD) override { return poke(); }
    STDMETHODIMP OnDeviceAdded(LPCWSTR) override { return poke(); }
    STDMETHODIMP OnDeviceRemoved(LPCWSTR) override { return poke(); }
    STDMETHODIMP OnDefaultDeviceChanged(EDataFlow, ERole, LPCWSTR) override { return poke(); }
    STDMETHODIMP OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }

private:
    HRESULT poke();

    WasapiAudioCapture *owner_ = nullptr;
    std::shared_ptr<CaptureLife> life_;
    LONG refs_ = 1;
};

class WasapiAudioCapture final : public AudioCaptureService {
public:
    explicit WasapiAudioCapture(QObject *parent = nullptr, bool microphone = false)
        : AudioCaptureService(parent)
        , life_(std::make_shared<CaptureLife>())
        , microphone_(microphone)
        , timer_(new QTimer(this))
    {
        timer_->setInterval(20);
        connect(timer_, &QTimer::timeout, this, &WasapiAudioCapture::pump);
        zoomPoll_.setInterval(300);
        zoomPoll_.setParent(this);
        connect(&zoomPoll_, &QTimer::timeout, this, [this] { pollZoom(); });

        const HRESULT apartment = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        comReady_ = apartment == S_OK || apartment == S_FALSE;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator_)))) {
            enumerator_ = nullptr;
            return;
        }
        notifications_ = new EndpointNotifications(this, life_);
        if (FAILED(enumerator_->RegisterEndpointNotificationCallback(notifications_))) {
            notifications_->Release();
            notifications_ = nullptr;
        }
    }

    ~WasapiAudioCapture() override
    {
        shuttingDown_ = true;
        if (life_)
            life_->alive = false;
        stop();
        if (enumerator_) {
            if (notifications_) {
                notifications_->detach();
                enumerator_->UnregisterEndpointNotificationCallback(notifications_);
                notifications_->Release();
                notifications_ = nullptr;
            }
            enumerator_->Release();
            enumerator_ = nullptr;
        }
        if (comReady_)
            CoUninitialize();
    }

    QString backendName() const override { return QStringLiteral("WASAPI"); }

    AudioCaptureService *createMicrophone(QObject *parent) override
    {
        return new WasapiAudioCapture(parent, true);
    }

    void refreshDevices() override
    {
        devices_.clear();
        idForLabel_.clear();
        if (!enumerator_) {
            emit captureError(QStringLiteral("WASAPI device enumeration failed."));
            return;
        }
        const EDataFlow flow = microphone_ ? eCapture : eRender;
        LPWSTR defaultId = nullptr;
        IMMDevice *defaultDevice = nullptr;
        if (SUCCEEDED(enumerator_->GetDefaultAudioEndpoint(flow, eConsole, &defaultDevice)) && defaultDevice) {
            defaultDevice->GetId(&defaultId);
            defaultDevice->Release();
        }
        IMMDeviceCollection *collection = nullptr;
        enumerator_->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &collection);
        UINT count = 0;
        if (collection)
            collection->GetCount(&count);
        QString defaultLabel;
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
                if (SUCCEEDED(store->GetValue(kFriendlyName, &value)) && value.vt == VT_LPWSTR && value.pwszVal)
                    friendly = QString::fromWCharArray(value.pwszVal);
                PropVariantClear(&value);
                store->Release();
            }
            LPWSTR id = nullptr;
            if (SUCCEEDED(device->GetId(&id)) && id) {
                const QString idText = QString::fromWCharArray(id);
                QString label = friendly.isEmpty() ? idText : friendly;
                if (!microphone_)
                    label = QStringLiteral("PC output — ") + label;
                if (idForLabel_.contains(label))
                    label += QStringLiteral(" (") + QString::number(i) + QLatin1Char(')');
                idForLabel_.insert(label, idText);
                if (defaultId && idText == QString::fromWCharArray(defaultId))
                    defaultLabel = label;
                else
                    devices_.push_back(label);
                CoTaskMemFree(id);
            }
            device->Release();
        }
        if (!defaultLabel.isEmpty())
            devices_.push_front(defaultLabel);
        if (defaultId)
            CoTaskMemFree(defaultId);
        if (collection)
            collection->Release();
        if (!zoomOnly_ && client_ && !activeId_.isEmpty() && !idForLabel_.values().contains(activeId_)) {
            stop();
            emit captureError(QStringLiteral("The selected audio device is no longer available."));
            return;
        }
        emit devicesChanged();
    }

    QStringList devices() const override
    {
        QStringList result = devices_;
        if (!microphone_)
            result.append(zoomLabel());
        return result;
    }

    void start(const QString &source) override
    {
        stop();
        if (!enumerator_) {
            emit captureError(QStringLiteral("WASAPI is unavailable."));
            return;
        }
        if (!microphone_ && source == zoomLabel()) {
            zoomOnly_ = true;
            apiFailed_ = false;
            zoomPoll_.start();
            emit captureState(QStringLiteral("waiting-zoom"));
            pollZoom();
            return;
        }
        const QString id = idForLabel_.value(source);
        IMMDevice *device = nullptr;
        HRESULT found = E_FAIL;
        if (!id.isEmpty())
            found = enumerator_->GetDevice(reinterpret_cast<LPCWSTR>(id.utf16()), &device);
        else
            found = enumerator_->GetDefaultAudioEndpoint(microphone_ ? eCapture : eRender, eConsole, &device);
        if (FAILED(found) || !device) {
            emit captureError(microphone_ ? QStringLiteral("The selected microphone is unavailable.")
                                          : QStringLiteral("No default audio endpoint is available."));
            return;
        }
        LPWSTR openedId = nullptr;
        if (SUCCEEDED(device->GetId(&openedId)) && openedId) {
            activeId_ = QString::fromWCharArray(openedId);
            CoTaskMemFree(openedId);
        } else {
            activeId_ = id;
        }
        IAudioClient *client = nullptr;
        const HRESULT activated = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void **>(&client));
        device->Release();
        if (FAILED(activated) || !client) {
            if (client)
                client->Release();
            emit captureError(QStringLiteral("Could not activate the audio client."));
            return;
        }
        if (!takeClient(client, !microphone_)) {
            activeId_.clear();
            return;
        }
        timer_->start();
        emit captureState(QStringLiteral("listening"));
    }

    void stop() override
    {
        ++generation_;
        zoomOnly_ = false;
        apiFailed_ = false;
        zoomPoll_.stop();
        pendingPid_ = 0;
        activating_ = false;
        activeId_.clear();
        releaseClient();
        stopPlayback();
        if (!shuttingDown_)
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
        reapPlayback();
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

    void finishLoopback(IStream *marshalled, HRESULT hr, unsigned generation, DWORD pid)
    {
        IAudioClient *client = nullptr;
        if (marshalled) {
            if (FAILED(CoGetInterfaceAndReleaseStream(marshalled, IID_PPV_ARGS(&client))))
                client = nullptr;
        }
        if (generation != generation_ || !zoomOnly_ || pid != pendingPid_) {
            if (client)
                client->Release();
            return;
        }
        activating_ = false;
        if (FAILED(hr) || !client) {
            apiFailed_ = true;
            zoomPoll_.stop();
            emit captureError(QStringLiteral("Could not capture Zoom's audio (%1). Other application audio was not included.")
                                  .arg(QString::number(quint32(hr), 16)));
            if (client)
                client->Release();
            return;
        }
        if (!takeClient(client, true))
            return;
        attachedPid_ = pid;
        timer_->start();
        emit captureState(QStringLiteral("listening"));
    }

private:
    static QString zoomLabel() { return QStringLiteral("Zoom only"); }

    struct PlaybackChunk {
        QByteArray data;
        WAVEHDR header{};
    };

    void releaseClient()
    {
        timer_->stop();
        attachedPid_ = 0;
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
    }

    bool takeClient(IAudioClient *client, bool loopback)
    {
        if (!client) {
            emit captureError(QStringLiteral("Could not activate the audio client."));
            return false;
        }
        WAVEFORMATEX *mix = nullptr;
        HRESULT formatted = client->GetMixFormat(&mix);
        WAVEFORMATEX fallback{};
        fallback.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
        fallback.nChannels = 2;
        fallback.nSamplesPerSec = 48000;
        fallback.wBitsPerSample = 32;
        fallback.nBlockAlign = 8;
        fallback.nAvgBytesPerSec = 48000 * 8;
        const bool usingFallback = FAILED(formatted) || !mix;
        const WAVEFORMATEX *chosen = usingFallback ? &fallback : mix;
        AudioFormat format;
        const bool known = describeFormat(chosen, format);
        DWORD flags = loopback ? AUDCLNT_STREAMFLAGS_LOOPBACK : 0;
        if (usingFallback)
            flags |= AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
        const REFERENCE_TIME buffer = loopback && !usingFallback ? 0 : 2000000;
        const HRESULT initialized = known ? client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, buffer, 0, chosen, nullptr) : E_FAIL;
        if (known && SUCCEEDED(initialized))
            mix_ = *chosen;
        if (mix)
            CoTaskMemFree(mix);
        if (!known || FAILED(initialized)) {
            client->Release();
            emit captureError(known ? QStringLiteral("Could not initialize WASAPI capture.")
                                    : QStringLiteral("The audio source uses an unsupported sample format."));
            return false;
        }
        format_ = format;
        if (FAILED(client->GetService(IID_PPV_ARGS(&capture_)))) {
            client->Release();
            emit captureError(QStringLiteral("Could not open the WASAPI capture client."));
            return false;
        }
        if (FAILED(client->Start())) {
            capture_->Release();
            capture_ = nullptr;
            client->Release();
            emit captureError(QStringLiteral("Could not start WASAPI capture."));
            return false;
        }
        client_ = client;
        return true;
    }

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
            QByteArray raw;
            if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) && bytes > 0)
                raw = QByteArray(bytes, '\0');
            else if (data && bytes > 0)
                raw = QByteArray(reinterpret_cast<const char *>(data), bytes);
            capture_->ReleaseBuffer(frames);
            if (raw.isEmpty())
                continue;
            const QByteArray pcm = AudioConvert::toPcm16Mono(raw, format_, 24000);
            if (pcm.isEmpty())
                continue;
            packetTime_ = clockMs();
            emit levelChanged(AudioConvert::rmsLevel(pcm));
            emit pcmReady(pcm);
        }
    }

    void pollZoom()
    {
        if (!zoomOnly_ || apiFailed_)
            return;
        const DWORD pid = chooseZoomPid();
        if (pid == 0) {
            if (client_ || activating_ || attachedPid_) {
                ++generation_;
                activating_ = false;
                pendingPid_ = 0;
                releaseClient();
                emit captureState(QStringLiteral("waiting-zoom"));
            }
            return;
        }
        if (client_ && pid == attachedPid_)
            return;
        if (activating_ && pid == pendingPid_)
            return;
        ++generation_;
        activating_ = false;
        releaseClient();
        pendingPid_ = pid;
        beginProcessLoopback(pid, generation_);
    }

    void beginProcessLoopback(DWORD pid, unsigned generation)
    {
        activating_ = true;
        AUDIOCLIENT_ACTIVATION_PARAMS params{};
        params.ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
#if defined(IC_HAVE_AUDIO_ACTIVATION_PARAMS) && defined(NONAMELESSUNION)
        params.u.ProcessLoopbackParams.TargetProcessId = pid;
        params.u.ProcessLoopbackParams.ProcessLoopbackMode = PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
#else
        params.ProcessLoopbackParams.TargetProcessId = pid;
        params.ProcessLoopbackParams.ProcessLoopbackMode = PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
#endif
        PROPVARIANT activate;
        PropVariantInit(&activate);
        activate.vt = VT_BLOB;
        activate.blob.cbSize = sizeof(params);
        activate.blob.pBlobData = reinterpret_cast<BYTE *>(&params);
        auto *handler = new ActivationHandler(this, life_, generation, pid);
        IActivateAudioInterfaceAsyncOperation *operation = nullptr;
        const HRESULT hr = ActivateAudioInterfaceAsync(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK, __uuidof(IAudioClient),
                                                       &activate, handler, &operation);
        if (operation)
            operation->Release();
        handler->Release();
        if (FAILED(hr)) {
            activating_ = false;
            apiFailed_ = true;
            zoomPoll_.stop();
            emit captureError(QStringLiteral("Could not capture Zoom's audio (%1). Other application audio was not included.")
                                  .arg(QString::number(quint32(hr), 16)));
        }
    }

    static QList<DWORD> zoomProcessIds()
    {
        QList<DWORD> ids;
        const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snapshot == INVALID_HANDLE_VALUE)
            return ids;
        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        if (Process32FirstW(snapshot, &entry)) {
            do {
                if (QString::fromWCharArray(entry.szExeFile).compare(QStringLiteral("Zoom.exe"), Qt::CaseInsensitive) == 0)
                    ids.append(entry.th32ProcessID);
            } while (Process32NextW(snapshot, &entry));
        }
        CloseHandle(snapshot);
        return ids;
    }

    static DWORD chooseZoomPid()
    {
        const QList<DWORD> ids = zoomProcessIds();
        if (ids.isEmpty())
            return 0;
        struct Search {
            const QList<DWORD> *ids;
            QSet<DWORD> meetings;
        } search{&ids, {}};
        EnumWindows(
            [](HWND hwnd, LPARAM param) -> BOOL {
                auto *found = reinterpret_cast<Search *>(param);
                if (!IsWindowVisible(hwnd))
                    return TRUE;
                DWORD pid = 0;
                GetWindowThreadProcessId(hwnd, &pid);
                if (!found->ids->contains(pid))
                    return TRUE;
                wchar_t title[512];
                const int length = GetWindowTextW(hwnd, title, 512);
                if (length > 0 && QString::fromWCharArray(title, length).contains(QStringLiteral("Meeting"), Qt::CaseInsensitive))
                    found->meetings.insert(pid);
                return TRUE;
            },
            reinterpret_cast<LPARAM>(&search));
        if (search.meetings.size() == 1)
            return *search.meetings.constBegin();
        if (!search.meetings.isEmpty())
            return 0;
        return ids.size() == 1 ? ids.first() : 0;
    }

    void reapPlayback()
    {
        if (!wave_)
            return;
        std::vector<std::unique_ptr<PlaybackChunk>> pending;
        for (auto &chunk : playbackChunks_) {
            if (chunk->header.dwFlags & WHDR_DONE) {
                waveOutUnprepareHeader(wave_, &chunk->header, sizeof(WAVEHDR));
            } else {
                pending.push_back(std::move(chunk));
            }
        }
        playbackChunks_.swap(pending);
    }

    std::shared_ptr<CaptureLife> life_;
    const bool microphone_;
    bool shuttingDown_ = false;
    bool comReady_ = false;
    bool zoomOnly_ = false;
    bool activating_ = false;
    bool apiFailed_ = false;
    unsigned generation_ = 0;
    DWORD pendingPid_ = 0;
    DWORD attachedPid_ = 0;
    QTimer *timer_ = nullptr;
    QTimer zoomPoll_;
    QStringList devices_;
    QHash<QString, QString> idForLabel_;
    QString activeId_;
    AudioFormat format_;
    std::vector<std::unique_ptr<PlaybackChunk>> playbackChunks_;
    HWAVEOUT wave_ = nullptr;
    IMMDeviceEnumerator *enumerator_ = nullptr;
    EndpointNotifications *notifications_ = nullptr;
    IAudioClient *client_ = nullptr;
    IAudioCaptureClient *capture_ = nullptr;
    WAVEFORMATEX mix_{};
};

HRESULT EndpointNotifications::poke()
{
    const auto life = life_;
    auto *owner = owner_;
    if (!life || !owner)
        return S_OK;
    QMetaObject::invokeMethod(
        owner, [life, owner] {
            if (life->alive)
                owner->refreshDevices();
        },
        Qt::QueuedConnection);
    return S_OK;
}

STDMETHODIMP ActivationHandler::ActivateCompleted(IActivateAudioInterfaceAsyncOperation *operation)
{
    HRESULT activate = E_FAIL;
    IUnknown *unknown = nullptr;
    HRESULT hr = operation ? operation->GetActivateResult(&activate, &unknown) : E_FAIL;
    if (SUCCEEDED(hr))
        hr = activate;
    IAudioClient *client = nullptr;
    if (SUCCEEDED(hr) && unknown)
        hr = unknown->QueryInterface(IID_PPV_ARGS(&client));
    if (unknown)
        unknown->Release();
    IStream *marshalled = nullptr;
    if (SUCCEEDED(hr) && client) {
        hr = CoMarshalInterThreadInterfaceInStream(__uuidof(IAudioClient), client, &marshalled);
        client->Release();
    }
    auto *app = QCoreApplication::instance();
    const auto life = life_;
    auto *owner = owner_;
    if (!app || !life || !owner) {
        releaseMarshalled(marshalled);
        return S_OK;
    }
    const unsigned generation = generation_;
    const DWORD pid = pid_;
    const HRESULT result = hr;
    QMetaObject::invokeMethod(
        app, [life, owner, marshalled, result, generation, pid] {
            if (!life->alive) {
                releaseMarshalled(marshalled);
                return;
            }
            owner->finishLoopback(marshalled, result, generation, pid);
        },
        Qt::QueuedConnection);
    return S_OK;
}

}  // namespace

AudioCaptureService *createAudioCapture(QObject *parent)
{
    return new WasapiAudioCapture(parent);
}

}  // namespace ic
#endif
