#include "platform/common/AudioCapture.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <audioclient.h>
#include <audiopolicy.h>
#include <functiondiscoverykeys_devpkey.h>
#include <mmdeviceapi.h>
#include <mmsystem.h>
#include <windows.h>

#include "audio/AudioConvert.h"

#include <QFileInfo>
#include <QHash>
#include <QTimer>

#include <atomic>
#include <cstring>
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
        , alive_(std::make_shared<std::atomic_bool>(true))
        , processLoopbackSupported_(windowsBuildSupportsProcessLoopback())
        , pumpTimer_(new QTimer(this))
        , zoomTimer_(new QTimer(this))
    {
        const HRESULT apartment = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        releaseCom_ = apartment == S_OK;
        pumpTimer_->setInterval(20);
        zoomTimer_->setInterval(300);
        connect(pumpTimer_, &QTimer::timeout, this, &WasapiAudioCapture::pump);
        connect(zoomTimer_, &QTimer::timeout, this, &WasapiAudioCapture::scanZoom);
        ensureEnumerator();
    }

    ~WasapiAudioCapture() override
    {
        alive_->store(false);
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
            waitingPosted_ = true;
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
        currentDeviceId_ = id.isEmpty() ? currentDeviceId_ : id;
        postState(QStringLiteral("listening"));
    }

    void stop() override
    {
        const bool hadCapture = listening_ || zoomOnly_;
        zoomTimer_->stop();
        ++captureId_;
        zoomOnly_ = false;
        waitingPosted_ = false;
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

    void endpointGone(const QString &id)
    {
        if (!listening_ || currentDeviceId_.isEmpty() || id != currentDeviceId_)
            return;
        releaseAudio();
        emit captureError(QStringLiteral("The audio source disconnected."));
    }

private:
    struct PlaybackChunk {
        QByteArray data;
        WAVEHDR header{};
    };

    struct ZoomTarget {
        DWORD pid = 0;
        QString deviceId;
        bool processLoopback = false;
        bool valid = false;
    };

    class EndpointNotifier final : public IMMNotificationClient {
    public:
        EndpointNotifier(WasapiAudioCapture *owner, std::shared_ptr<std::atomic_bool> alive)
            : owner_(owner)
            , alive_(std::move(alive))
        {
        }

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
        HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR id, DWORD newState) override
        {
            if (newState == DEVICE_STATE_ACTIVE || !id)
                return S_OK;
            queue(QString::fromWCharArray(id));
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return S_OK; }
        HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR id) override
        {
            if (id)
                queue(QString::fromWCharArray(id));
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow, ERole, LPCWSTR) override { return S_OK; }
        HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }

    private:
        void queue(const QString &id)
        {
            auto alive = alive_;
            auto *owner = owner_;
            QMetaObject::invokeMethod(owner, [owner, alive, id] {
                if (alive->load())
                    owner->endpointGone(id);
            }, Qt::QueuedConnection);
        }

        WasapiAudioCapture *owner_ = nullptr;
        std::shared_ptr<std::atomic_bool> alive_;
        LONG refs_ = 1;
    };

    class ActivateHandler final : public IActivateAudioInterfaceCompletionHandler {
    public:
        explicit ActivateHandler(HANDLE done)
            : done_(done)
        {
        }

        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **object) override
        {
            if (!object)
                return E_POINTER;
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
        HRESULT STDMETHODCALLTYPE ActivateCompleted(IActivateAudioInterfaceAsyncOperation *operation) override
        {
            IUnknown *unknown = nullptr;
            HRESULT status = E_FAIL;
            const HRESULT call = operation->GetActivateResult(&status, &unknown);
            result_ = FAILED(call) ? call : status;
            if (SUCCEEDED(result_) && unknown) {
                unknown->QueryInterface(__uuidof(IAudioClient), reinterpret_cast<void **>(&client_));
                unknown->Release();
            }
            SetEvent(done_);
            return S_OK;
        }

        ~ActivateHandler()
        {
            if (client_)
                client_->Release();
        }

        IAudioClient *client_ = nullptr;
        HRESULT result_ = E_FAIL;

    private:
        HANDLE done_ = nullptr;
        LONG refs_ = 1;
    };

    bool ensureEnumerator()
    {
        if (enumerator_)
            return true;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator_))))
            return false;
        notifier_ = new EndpointNotifier(this, alive_);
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

    void releaseAudio()
    {
        pumpTimer_->stop();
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
        usingProcessLoopback_ = false;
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
        WAVEFORMATEX *mix = nullptr;
        if (FAILED(client->GetMixFormat(&mix)) || !mix) {
            client->Release();
            if (error)
                *error = QStringLiteral("The audio device did not report a mix format.");
            return false;
        }
        mix_ = *mix;
        const bool described = describeMix(mix);
        const DWORD flags = loopback ? AUDCLNT_STREAMFLAGS_LOOPBACK : 0;
        const HRESULT initialized = client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 1000000, 0, mix, nullptr);
        CoTaskMemFree(mix);
        if (FAILED(initialized)) {
            client->Release();
            if (error)
                *error = QStringLiteral("Could not initialize WASAPI capture (%1).").arg(quint32(initialized), 0, 16);
            return false;
        }
        if (!described) {
            client->Release();
            if (error)
                *error = QStringLiteral("The audio source uses an unsupported sample format.");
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
        usingProcessLoopback_ = false;
        return true;
    }

    bool openProcessLoopback(DWORD pid, QString *error)
    {
        AudioActivationParams params{};
        params.activationType = 1;
        params.loopback.targetProcessId = pid;
        params.loopback.mode = ProcessLoopbackIncludeTree;
        PROPVARIANT activate;
        PropVariantInit(&activate);
        activate.vt = VT_BLOB;
        activate.blob.cbSize = sizeof(params);
        activate.blob.pBlobData = reinterpret_cast<BYTE *>(CoTaskMemAlloc(sizeof(params)));
        if (!activate.blob.pBlobData) {
            if (error)
                *error = QStringLiteral("Could not prepare Zoom audio capture.");
            return false;
        }
        memcpy(activate.blob.pBlobData, &params, sizeof(params));
        HANDLE done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        auto *handler = new ActivateHandler(done);
        IActivateAudioInterfaceAsyncOperation *operation = nullptr;
        const HRESULT started = ActivateAudioInterfaceAsync(L"VAD\\Process_Loopback", __uuidof(IAudioClient), &activate, handler, &operation);
        PropVariantClear(&activate);
        if (FAILED(started)) {
            handler->Release();
            CloseHandle(done);
            if (error)
                *error = QStringLiteral("Zoom process capture is unavailable on this Windows version.");
            return false;
        }
        const DWORD wait = WaitForSingleObject(done, 3000);
        if (operation)
            operation->Release();
        if (wait != WAIT_OBJECT_0) {
            if (error)
                *error = QStringLiteral("Zoom process capture did not start.");
            return false;
        }
        IAudioClient *client = handler->client_;
        const HRESULT result = handler->result_;
        handler->client_ = nullptr;
        handler->Release();
        CloseHandle(done);
        if (FAILED(result) || !client) {
            if (error)
                *error = QStringLiteral("Could not capture the Zoom process (%1).").arg(quint32(result), 0, 16);
            return false;
        }
        if (!adoptClient(client, true, error))
            return false;
        usingProcessLoopback_ = true;
        currentDeviceId_.clear();
        return true;
    }

    ZoomTarget findZoomTarget()
    {
        ZoomTarget chosen;
        if (!ensureEnumerator())
            return chosen;
        IMMDeviceCollection *collection = nullptr;
        if (FAILED(enumerator_->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &collection)) || !collection)
            return chosen;
        UINT count = 0;
        collection->GetCount(&count);
        struct DeviceActivity {
            QString id;
            QList<DWORD> zoomPids;
            int others = 0;
        };
        QList<DeviceActivity> activity;
        QList<DWORD> allZoom;
        const DWORD self = GetCurrentProcessId();
        for (UINT index = 0; index < count; ++index) {
            IMMDevice *device = nullptr;
            if (FAILED(collection->Item(index, &device)) || !device)
                continue;
            DeviceActivity row;
            row.id = deviceId(device);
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
                        if (processFileName(pid) == QStringLiteral("zoom.exe")) {
                            if (!row.zoomPids.contains(pid))
                                row.zoomPids.append(pid);
                            if (!allZoom.contains(pid))
                                allZoom.append(pid);
                        } else {
                            ++row.others;
                        }
                    }
                    enumerator->Release();
                }
                sessions->Release();
            }
            device->Release();
            activity.append(row);
        }
        collection->Release();
        if (processLoopbackSupported_ && allZoom.size() == 1) {
            chosen.valid = true;
            chosen.pid = allZoom.first();
            chosen.processLoopback = true;
            return chosen;
        }
        const DeviceActivity *match = nullptr;
        for (const auto &row : activity) {
            if (row.zoomPids.size() == 1 && row.others == 0) {
                if (match)
                    return {};
                match = &row;
            }
        }
        if (!match)
            return {};
        chosen.valid = true;
        chosen.pid = match->zoomPids.first();
        chosen.deviceId = match->id;
        return chosen;
    }

    void scanZoom()
    {
        if (!zoomOnly_)
            return;
        const ZoomTarget target = findZoomTarget();
        const bool same = listening_ && target.valid && zoomPid_ == target.pid && usingProcessLoopback_ == target.processLoopback
                          && currentDeviceId_ == target.deviceId;
        if (same)
            return;
        if (!target.valid) {
            if (listening_) {
                releaseAudio();
                zoomPid_ = 0;
                waitingPosted_ = true;
                postState(QStringLiteral("waiting-zoom"));
            }
            return;
        }
        const unsigned id = ++captureId_;
        releaseAudio();
        QString error;
        ZoomTarget selected = target;
        bool opened = false;
        if (selected.processLoopback) {
            opened = openProcessLoopback(selected.pid, &error);
            if (!opened) {
                processLoopbackSupported_ = false;
                error.clear();
                selected = findZoomTarget();
            }
        }
        if (!opened)
            opened = selected.valid && !selected.processLoopback && openEndpoint(eRender, selected.deviceId, true, &error);
        if (!opened) {
            zoomPid_ = 0;
            if (!error.isEmpty() && !zoomErrorPosted_) {
                zoomErrorPosted_ = true;
                emit captureError(error);
                return;
            }
            waitingPosted_ = true;
            postState(QStringLiteral("waiting-zoom"));
            return;
        }
        captureId_ = id;
        zoomPid_ = selected.pid;
        zoomErrorPosted_ = false;
        waitingPosted_ = false;
        postState(QStringLiteral("listening"));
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
            const int bytes = int(frames) * int(mix_.nBlockAlign);
            QByteArray raw;
            if (bytes > 0) {
                if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) || !data)
                    raw = QByteArray(bytes, 0);
                else
                    raw = QByteArray(reinterpret_cast<const char *>(data), bytes);
            }
            capture_->ReleaseBuffer(frames);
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
    std::shared_ptr<std::atomic_bool> alive_;
    bool processLoopbackSupported_ = false;
    bool releaseCom_ = false;
    bool zoomOnly_ = false;
    bool listening_ = false;
    bool usingProcessLoopback_ = false;
    bool waitingPosted_ = false;
    bool zoomErrorPosted_ = false;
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

}  // namespace

AudioCaptureService *createAudioCapture(QObject *parent)
{
    return new WasapiAudioCapture(parent);
}

}  // namespace ic
#endif
