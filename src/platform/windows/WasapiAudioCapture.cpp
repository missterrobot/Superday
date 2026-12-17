#include "platform/common/AudioCapture.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>
#include <audioclient.h>
#include <audiopolicy.h>
#include <functiondiscoverykeys_devpkey.h>
#include <mmdeviceapi.h>
#include <mmsystem.h>
#include <mmreg.h>

#include "audio/AudioConvert.h"

#include "platform/windows/ZoomCapture.h"
#include <QElapsedTimer>
#include <QFileInfo>
#include <QHash>
#include <QMetaObject>
#include <QSet>
#include <QTimer>

#include <atomic>
#include <memory>
#include <vector>

namespace ic {
namespace {

constexpr int kProcessLoopbackBuild = 20348;

enum ProcessLoopbackMode { ProcessLoopbackIncludeTree = 0 };

struct ProcessLoopbackParams {
    DWORD targetProcessId;
    DWORD mode;
};

struct AudioActivationParams {
    DWORD activationType;
    ProcessLoopbackParams loopback;
};

bool windowsBuildSupportsProcessLoopback()
{
    using RtlGetVersionPtr = LONG(WINAPI *)(OSVERSIONINFOW *);
    const auto rtl = reinterpret_cast<RtlGetVersionPtr>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
    if (!rtl)
        return false;
    OSVERSIONINFOW info{};
    info.dwOSVersionInfoSize = sizeof(info);
    if (rtl(&info) != 0)
        return false;
    return int(info.dwBuildNumber) >= kProcessLoopbackBuild;
}

QString processFileName(DWORD pid)
{
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process)
        return {};
    wchar_t path[MAX_PATH];
    DWORD size = MAX_PATH;
    QString name;
    if (QueryFullProcessImageNameW(process, 0, path, &size))
        name = QFileInfo(QString::fromWCharArray(path)).fileName().toLower();
    CloseHandle(process);
    return name;
}

class WasapiAudioCapture final : public AudioCaptureService {
public:
    explicit WasapiAudioCapture(QObject *parent = nullptr, bool microphone = false)
        : AudioCaptureService(parent)
        , microphone_(microphone)
        , processLoopbackSupported_(windowsBuildSupportsProcessLoopback())
        , pumpTimer_(new QTimer(this))
        , zoomTimer_(new QTimer(this))
    {
        const HRESULT apartment = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        releaseCom_ = SUCCEEDED(apartment);
        pumpTimer_->setInterval(20);
        zoomTimer_->setInterval(300);
        connect(pumpTimer_, &QTimer::timeout, this, &WasapiAudioCapture::pump);
        connect(zoomTimer_, &QTimer::timeout, this, &WasapiAudioCapture::scanZoom);
        // A COM notification may race object destruction. Let the callback
        // touch only an atomic flag, then refresh on the Qt thread.
        auto *refresh = new QTimer(this);
        connect(refresh, &QTimer::timeout, this, [this] {
            if (!devicesDirty_->exchange(false))
                return;
            refreshDevices();
            if (listening_ && !currentDeviceId_.isEmpty() && !idForLabel_.values().contains(currentDeviceId_))
                failCapture(QStringLiteral("The audio source disconnected."));
        });
        refresh->start(300);
        ensureEnumerator();
    }

    ~WasapiAudioCapture() override
    {
        stopPlayback();
        stop();
        if (enumerator_ && notifier_)
            enumerator_->UnregisterEndpointNotificationCallback(notifier_);
        if (notifier_)
            notifier_->Release();
        if (enumerator_)
            enumerator_->Release();
        if (releaseCom_)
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
        if (!ensureEnumerator()) {
            emit captureError(QStringLiteral("WASAPI device enumeration failed."));
            emit devicesChanged();
            return;
        }
        const EDataFlow flow = microphone_ ? eCapture : eRender;
        QString defaultId;
        IMMDevice *defaultDevice = nullptr;
        if (SUCCEEDED(enumerator_->GetDefaultAudioEndpoint(flow, eConsole, &defaultDevice)) && defaultDevice) {
            defaultId = deviceId(defaultDevice);
            defaultDevice->Release();
        }
        IMMDeviceCollection *collection = nullptr;
        if (FAILED(enumerator_->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &collection)) || !collection) {
            emit captureError(QStringLiteral("WASAPI device enumeration failed."));
            emit devicesChanged();
            return;
        }
        UINT count = 0;
        collection->GetCount(&count);
        QString defaultLabel;
        QStringList rest;
        for (UINT index = 0; index < count; ++index) {
            IMMDevice *device = nullptr;
            if (FAILED(collection->Item(index, &device)) || !device)
                continue;
            const QString id = deviceId(device);
            QString friendly = friendlyName(device);
            device->Release();
            if (friendly.isEmpty())
                friendly = id;
            QString label = microphone_ ? friendly : QStringLiteral("PC output — ") + friendly;
            if (idForLabel_.contains(label))
                label += QStringLiteral(" (") + QString::number(index) + QLatin1Char(')');
            idForLabel_.insert(label, id);
            if (!defaultId.isEmpty() && id == defaultId)
                defaultLabel = label;
            else
                rest.push_back(label);
        }
        collection->Release();
        if (!defaultLabel.isEmpty())
            devices_.push_back(defaultLabel);
        devices_ += rest;
        emit devicesChanged();
    }

    QStringList devices() const override
    {
        QStringList result = devices_;
        if (!microphone_)
            result.append(QStringLiteral("Zoom only"));
        return result;
    }

    void start(const QString &source) override
    {
        stop();
        zoomOnly_ = !microphone_ && source == QStringLiteral("Zoom only");
        if (zoomOnly_) {
            zoomTimer_->start();
            postState(QStringLiteral("waiting-zoom"));
            scanZoom();
            return;
        }
        const QString id = idForLabel_.value(source);
        if (id.isEmpty() && !source.isEmpty() && source != QStringLiteral("default")) {
            emit captureError(microphone_ ? QStringLiteral("The selected microphone is unavailable.")
                                           : QStringLiteral("Choose a PC output."));
            return;
        }
        QString error;
        if (!openEndpoint(microphone_ ? eCapture : eRender, id, !microphone_, &error)) {
            emit captureError(error.isEmpty() ? QStringLiteral("Could not open the selected audio source.") : error);
            return;
        }
        postState(QStringLiteral("listening"));
    }

    void stop() override
    {
        const bool hadCapture = listening_ || zoomOnly_;
        zoomTimer_->stop();
        ++captureId_;
        zoomOnly_ = false;
        zoomPid_ = 0;
        releaseAudio();
        if (hadCapture)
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
        if (!wave_)
            return;
        reclaimPlayback();
        if (pcm16.isEmpty())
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
        if (!wave_)
            return;
        waveOutReset(wave_);
        for (auto &chunk : playbackChunks_)
            waveOutUnprepareHeader(wave_, &chunk->header, sizeof(WAVEHDR));
        waveOutClose(wave_);
        wave_ = nullptr;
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
    struct PlaybackChunk {
        QByteArray data;
        WAVEHDR header{};
    };

    class EndpointNotifier final : public IMMNotificationClient {
    public:
        explicit EndpointNotifier(std::shared_ptr<std::atomic_bool> dirty)
            : dirty_(std::move(dirty)) {}

        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **object) override
        {
            if (!object)
                return E_POINTER;
            if (riid == __uuidof(IUnknown) || riid == __uuidof(IMMNotificationClient)) {
                *object = static_cast<IMMNotificationClient *>(this);
                AddRef();
                return S_OK;
            }
            *object = nullptr;
            return E_NOINTERFACE;
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return ULONG(InterlockedIncrement(&refs_)); }
        ULONG STDMETHODCALLTYPE Release() override
        {
            const LONG count = InterlockedDecrement(&refs_);
            if (count == 0)
                delete this;
            return ULONG(count);
        }
        HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return changed(); }
        HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return changed(); }
        HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return changed(); }
        HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow, ERole, LPCWSTR) override { return changed(); }
        HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }

    private:
        HRESULT changed() {
            dirty_->store(true);
            return S_OK;
        }
        std::shared_ptr<std::atomic_bool> dirty_;
        LONG refs_ = 1;
    };

    // No GUI pointers or COM interfaces cross threads. Poll completion on
    // the normal audio timer and obtain the result on the calling apartment.
    class ActivateHandler final : public IActivateAudioInterfaceCompletionHandler, public IAgileObject {
    public:
        std::atomic_bool completed{false};

        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **object) override
        {
            if (!object)
                return E_POINTER;
            if (riid == __uuidof(IAgileObject)) {
                *object = static_cast<IAgileObject *>(this);
                AddRef();
                return S_OK;
            }
            if (riid == __uuidof(IUnknown) || riid == __uuidof(IActivateAudioInterfaceCompletionHandler)) {
                *object = static_cast<IActivateAudioInterfaceCompletionHandler *>(this);
                AddRef();
                return S_OK;
            }
            *object = nullptr;
            return E_NOINTERFACE;
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return ULONG(InterlockedIncrement(&refs_)); }
        ULONG STDMETHODCALLTYPE Release() override
        {
            const LONG count = InterlockedDecrement(&refs_);
            if (count == 0)
                delete this;
            return ULONG(count);
        }
        HRESULT STDMETHODCALLTYPE ActivateCompleted(IActivateAudioInterfaceAsyncOperation *) override
        {
            completed.store(true);
            return S_OK;
        }

    private:
        LONG refs_ = 1;
    };

    bool ensureEnumerator()
    {
        if (enumerator_)
            return true;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator_))))
            return false;
        notifier_ = new EndpointNotifier(devicesDirty_);
        if (FAILED(enumerator_->RegisterEndpointNotificationCallback(notifier_))) {
            notifier_->Release();
            notifier_ = nullptr;
        }
        return true;
    }

    static QString deviceId(IMMDevice *device)
    {
        LPWSTR id = nullptr;
        QString text;
        if (SUCCEEDED(device->GetId(&id)) && id) {
            text = QString::fromWCharArray(id);
            CoTaskMemFree(id);
        }
        return text;
    }

    static QString friendlyName(IMMDevice *device)
    {
        IPropertyStore *store = nullptr;
        if (FAILED(device->OpenPropertyStore(STGM_READ, &store)) || !store)
            return {};
        PROPVARIANT value;
        PropVariantInit(&value);
        QString name;
        if (SUCCEEDED(store->GetValue(PKEY_Device_FriendlyName, &value)) && value.vt == VT_LPWSTR && value.pwszVal)
            name = QString::fromWCharArray(value.pwszVal);
        PropVariantClear(&value);
        store->Release();
        return name;
    }

    void postState(const QString &state)
    {
        const unsigned id = captureId_;
        QMetaObject::invokeMethod(this, [this, state, id] {
            if (id != captureId_)
                return;
            emit captureState(state);
        }, Qt::QueuedConnection);
    }

    void failCapture(const QString &message)
    {
        stop();
        emit captureError(message);
    }

    void releaseActivation()
    {
        if (operation_)
            operation_->Release();
        operation_ = nullptr;
        if (handler_)
            handler_->Release();
        handler_ = nullptr;
    }

    void releaseAudio()
    {
        pumpTimer_->stop();
        releaseActivation();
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
        listening_ = false;
        currentDeviceId_.clear();
    }

    bool describeMix(const WAVEFORMATEX *mix)
    {
        format_ = {};
        format_.sampleRate = int(mix->nSamplesPerSec);
        format_.channels = mix->nChannels;
        if (format_.sampleRate < 1 || format_.channels < 1 || mix->nBlockAlign < 1)
            return false;
        if (mix->wFormatTag == WAVE_FORMAT_IEEE_FLOAT && mix->wBitsPerSample == 32) {
            format_.encoding = AudioFormat::Encoding::F32LE;
            return true;
        }
        if (mix->wFormatTag == WAVE_FORMAT_PCM && mix->wBitsPerSample == 16) {
            format_.encoding = AudioFormat::Encoding::S16LE;
            return true;
        }
        if (mix->wFormatTag == WAVE_FORMAT_EXTENSIBLE && mix->cbSize >= 22) {
            const auto *extended = reinterpret_cast<const WAVEFORMATEXTENSIBLE *>(mix);
            const auto subtype = [](DWORD code) {
                return GUID{code, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
            };
            if (IsEqualGUID(extended->SubFormat, subtype(WAVE_FORMAT_IEEE_FLOAT)) && mix->wBitsPerSample == 32) {
                format_.encoding = AudioFormat::Encoding::F32LE;
                return true;
            }
            if (IsEqualGUID(extended->SubFormat, subtype(WAVE_FORMAT_PCM)) && mix->wBitsPerSample == 16) {
                format_.encoding = AudioFormat::Encoding::S16LE;
                return true;
            }
        }
        return false;
    }

    bool adoptClient(IAudioClient *client, bool loopback, QString *error)
    {
        WAVEFORMATEX *allocated = nullptr;
        WAVEFORMATEX processFormat{};
        if (zoomOnly_) {
            // The virtual process device need not expose a physical mix format.
            processFormat.wFormatTag = WAVE_FORMAT_PCM;
            processFormat.nChannels = 2;
            processFormat.nSamplesPerSec = 44100;
            processFormat.wBitsPerSample = 16;
            processFormat.nBlockAlign = 4;
            processFormat.nAvgBytesPerSec = processFormat.nSamplesPerSec * processFormat.nBlockAlign;
        } else if (FAILED(client->GetMixFormat(&allocated)) || !allocated) {
            client->Release();
            if (error)
                *error = QStringLiteral("The audio device did not report a mix format.");
            return false;
        }
        const WAVEFORMATEX *mix = zoomOnly_ ? &processFormat : allocated;
        mix_ = *mix;
        if (!describeMix(mix)) {
            CoTaskMemFree(allocated);
            client->Release();
            if (error)
                *error = QStringLiteral("The audio source uses an unsupported sample format.");
            return false;
        }
        DWORD flags = loopback ? AUDCLNT_STREAMFLAGS_LOOPBACK : 0;
        if (zoomOnly_)
            flags |= AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM;
        const HRESULT initialized = client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 1000000, 0, mix, nullptr);
        CoTaskMemFree(allocated);
        if (FAILED(initialized)) {
            client->Release();
            if (error)
                *error = QStringLiteral("Could not initialize WASAPI capture (%1).").arg(quint32(initialized), 0, 16);
            return false;
        }
        if (FAILED(client->GetService(IID_PPV_ARGS(&capture_)))) {
            client->Release();
            if (error)
                *error = QStringLiteral("Could not open the WASAPI capture service.");
            return false;
        }
        if (FAILED(client->Start())) {
            capture_->Release();
            capture_ = nullptr;
            client->Release();
            if (error)
                *error = QStringLiteral("Could not start WASAPI capture.");
            return false;
        }
        client_ = client;
        listening_ = true;
        pumpTimer_->start();
        return true;
    }

    bool openEndpoint(EDataFlow flow, const QString &id, bool loopback, QString *error)
    {
        // Device loopback includes other applications. Never use it for Zoom only.
        if (zoomOnly_) {
            if (error)
                *error = QStringLiteral("Mixed PC audio is disabled for Zoom only.");
            return false;
        }
        if (!ensureEnumerator()) {
            if (error)
                *error = QStringLiteral("WASAPI is unavailable.");
            return false;
        }
        IMMDevice *device = nullptr;
        HRESULT found = E_FAIL;
        if (!id.isEmpty())
            found = enumerator_->GetDevice(reinterpret_cast<LPCWSTR>(id.utf16()), &device);
        else
            found = enumerator_->GetDefaultAudioEndpoint(flow, eConsole, &device);
        if (FAILED(found) || !device) {
            if (error)
                *error = QStringLiteral("No audio endpoint is available.");
            return false;
        }
        const QString openedId = deviceId(device);
        IAudioClient *client = nullptr;
        const HRESULT activated = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void **>(&client));
        device->Release();
        if (FAILED(activated) || !client) {
            if (error)
                *error = QStringLiteral("Could not activate the audio client.");
            return false;
        }
        if (!adoptClient(client, loopback, error))
            return false;
        currentDeviceId_ = openedId;
        return true;
    }

    void beginProcessLoopback(DWORD pid)
    {
        AudioActivationParams params{};
        params.activationType = 1;
        params.loopback.targetProcessId = pid;
        params.loopback.mode = ProcessLoopbackIncludeTree;
        PROPVARIANT activate{};
        activate.vt = VT_BLOB;
        activate.blob.cbSize = sizeof(params);
        activate.blob.pBlobData = reinterpret_cast<BYTE *>(&params);
        handler_ = new ActivateHandler;
        zoomPid_ = pid;
        activationTime_.start();
        const HRESULT started = ActivateAudioInterfaceAsync(L"VAD\\Process_Loopback", __uuidof(IAudioClient),
                                                            &activate, handler_, &operation_);
        if (FAILED(started) || !operation_) {
            failCapture(QStringLiteral("Could not start isolated Zoom capture. No PC audio was captured."));
            return;
        }
        pumpTimer_->start();
    }

    void finishProcessLoopback()
    {
        if (!handler_->completed.load()) {
            if (activationTime_.elapsed() >= 3000)
                failCapture(QStringLiteral("Isolated Zoom capture timed out. Audio capture is off."));
            return;
        }
        IUnknown *unknown = nullptr;
        IAudioClient *client = nullptr;
        HRESULT status = E_FAIL;
        const HRESULT result = operation_->GetActivateResult(&status, &unknown);
        if (SUCCEEDED(result) && SUCCEEDED(status) && unknown)
            status = unknown->QueryInterface(IID_PPV_ARGS(&client));
        if (unknown)
            unknown->Release();
        releaseActivation();
        if (!client) {
            failCapture(QStringLiteral("Could not isolate Zoom (%1). Audio capture is off.")
                            .arg(quint32(FAILED(result) ? result : status), 0, 16));
            return;
        }
        if (findZoomTarget().target() != zoomPid_) {
            client->Release();
            releaseAudio();
            zoomPid_ = 0;
            return;
        }
        QString error;
        if (!adoptClient(client, true, &error)) {
            failCapture(error);
            return;
        }
        postState(QStringLiteral("listening"));
    }

    ZoomCapture findZoomTarget()
    {
        ZoomCapture chosen;
        if (!ensureEnumerator())
            return chosen;
        IMMDeviceCollection *collection = nullptr;
        if (FAILED(enumerator_->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &collection)) || !collection)
            return chosen;
        UINT count = 0;
        collection->GetCount(&count);
        const DWORD self = GetCurrentProcessId();
        for (UINT index = 0; index < count; ++index) {
            IMMDevice *device = nullptr;
            if (FAILED(collection->Item(index, &device)) || !device)
                continue;
            IAudioSessionManager2 *sessions = nullptr;
            if (SUCCEEDED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, reinterpret_cast<void **>(&sessions))) && sessions) {
                IAudioSessionEnumerator *enumerator = nullptr;
                if (SUCCEEDED(sessions->GetSessionEnumerator(&enumerator)) && enumerator) {
                    int sessionCount = 0;
                    enumerator->GetCount(&sessionCount);
                    for (int sessionIndex = 0; sessionIndex < sessionCount; ++sessionIndex) {
                        IAudioSessionControl *control = nullptr;
                        if (FAILED(enumerator->GetSession(sessionIndex, &control)) || !control)
                            continue;
                        IAudioSessionControl2 *control2 = nullptr;
                        if (FAILED(control->QueryInterface(__uuidof(IAudioSessionControl2), reinterpret_cast<void **>(&control2))) || !control2) {
                            control->Release();
                            continue;
                        }
                        AudioSessionState state = AudioSessionStateInactive;
                        control2->GetState(&state);
                        const bool system = control2->IsSystemSoundsSession() == S_OK;
                        DWORD pid = 0;
                        control2->GetProcessId(&pid);
                        control2->Release();
                        control->Release();
                        if (system || state != AudioSessionStateActive || pid == 0 || pid == self)
                            continue;
                        if (processFileName(pid) == QStringLiteral("zoom.exe"))
                            chosen.observe(pid);
                    }
                    enumerator->Release();
                }
                sessions->Release();
            }
            device->Release();
        }
        collection->Release();
        return chosen;
    }

    void scanZoom()
    {
        if (!zoomOnly_)
            return;
        const auto target = processLoopbackSupported_ ? findZoomTarget() : ZoomCapture{};
        switch (target.decide(processLoopbackSupported_, zoomPid_)) {
        case ZoomCapture::Action::Keep:
            return;
        case ZoomCapture::Action::Fail:
            failCapture(QStringLiteral("Zoom only requires Windows build 20348 or later. Audio capture is off."));
            return;
        case ZoomCapture::Action::Wait:
            if (zoomPid_) {
                ++captureId_;
                releaseAudio();
                zoomPid_ = 0;
                postState(QStringLiteral("waiting-zoom"));
            }
            return;
        case ZoomCapture::Action::Activate:
            ++captureId_;
            releaseAudio();
            postState(QStringLiteral("waiting-zoom"));
            beginProcessLoopback(target.target());
            return;
        }
    }

    void pump()
    {
        if (handler_) {
            finishProcessLoopback();
            return;
        }
        while (capture_) {
            UINT32 packet = 0;
            if (FAILED(capture_->GetNextPacketSize(&packet))) {
                failCapture(QStringLiteral("Audio capture was interrupted. Check the selected source and restart."));
                return;
            }
            if (!packet)
                break;
            BYTE *data = nullptr;
            UINT32 frames = 0;
            DWORD flags = 0;
            const HRESULT read = capture_->GetBuffer(&data, &frames, &flags, nullptr, nullptr);
            if (read == AUDCLNT_S_BUFFER_EMPTY)
                break;
            if (FAILED(read)) {
                failCapture(QStringLiteral("The audio stream could not be read. Check the source and restart."));
                return;
            }
            const int bytes = int(frames) * int(mix_.nBlockAlign);
            QByteArray raw;
            if (bytes > 0) {
                if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) || !data)
                    raw = QByteArray(bytes, 0);
                else
                    raw = QByteArray(reinterpret_cast<const char *>(data), bytes);
            }
            if (FAILED(capture_->ReleaseBuffer(frames))) {
                failCapture(QStringLiteral("The audio stream was interrupted. Check the source and restart."));
                return;
            }
            if (flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY)
                emit captureOverrun();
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

    void reclaimPlayback()
    {
        std::vector<std::unique_ptr<PlaybackChunk>> pending;
        for (auto &chunk : playbackChunks_) {
            if (chunk->header.dwFlags & WHDR_DONE)
                waveOutUnprepareHeader(wave_, &chunk->header, sizeof(WAVEHDR));
            else
                pending.push_back(std::move(chunk));
        }
        playbackChunks_.swap(pending);
    }

    const bool microphone_;
    std::shared_ptr<std::atomic_bool> devicesDirty_ = std::make_shared<std::atomic_bool>(false);
    const bool processLoopbackSupported_;
    bool releaseCom_ = false;
    bool zoomOnly_ = false;
    bool listening_ = false;
    QElapsedTimer activationTime_;
    ActivateHandler *handler_ = nullptr;
    IActivateAudioInterfaceAsyncOperation *operation_ = nullptr;
    unsigned captureId_ = 0;
    DWORD zoomPid_ = 0;
    QTimer *pumpTimer_ = nullptr;
    QTimer *zoomTimer_ = nullptr;
    QStringList devices_;
    QHash<QString, QString> idForLabel_;
    QString currentDeviceId_;
    AudioFormat format_;
    WAVEFORMATEX mix_{};
    IAudioClient *client_ = nullptr;
    IAudioCaptureClient *capture_ = nullptr;
    IMMDeviceEnumerator *enumerator_ = nullptr;
    EndpointNotifier *notifier_ = nullptr;
    HWAVEOUT wave_ = nullptr;
    std::vector<std::unique_ptr<PlaybackChunk>> playbackChunks_;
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
