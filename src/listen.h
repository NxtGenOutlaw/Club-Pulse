#pragma once
// The sound of this program only (the game), as Windows hands it over: no microphone, and nothing of other programs.
// Windows' own "process loopback", from Windows 10 build 20348 / Windows 11 on.
#include <windows.h>
#include <audioclient.h>
#include <audioclientactivationparams.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>
#include <wrl/ftm.h>
#include <wrl/implements.h>
#include <new>
namespace hearing_ {
using Microsoft::WRL::ComPtr;
class Done : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, Microsoft::WRL::FtmBase,
                                                 IActivateAudioInterfaceCompletionHandler> {
public:
    HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    ~Done() { if (event) CloseHandle(event); }
    STDMETHOD(ActivateCompleted)(IActivateAudioInterfaceAsyncOperation*) override { SetEvent(event); return S_OK; }
};
class Ear {
public:
    const char* step = "";  // which part failed, for the log
    ~Ear() { close(); }
    HRESULT open() {
        AUDIOCLIENT_ACTIVATION_PARAMS p = {};
        p.ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
        p.ProcessLoopbackParams.ProcessLoopbackMode = PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
        p.ProcessLoopbackParams.TargetProcessId = GetCurrentProcessId();
        PROPVARIANT v = {};
        v.vt = VT_BLOB; v.blob.cbSize = sizeof p; v.blob.pBlobData = reinterpret_cast<BYTE*>(&p);
        const ComPtr<Done> done = Microsoft::WRL::Make<Done>();
        if (!done || !done->event) return E_OUTOFMEMORY;
        ComPtr<IActivateAudioInterfaceAsyncOperation> asked;
        step = "asking";
        HRESULT hr = ActivateAudioInterfaceAsync(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK, __uuidof(IAudioClient), &v, done.Get(), &asked);
        if (FAILED(hr)) return hr;
        if (WaitForSingleObject(done->event, 5000) != WAIT_OBJECT_0) return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
        step = "answer";
        HRESULT answer = E_FAIL;
        ComPtr<IUnknown> it;
        hr = asked->GetActivateResult(&answer, &it);
        if (FAILED(hr)) return hr;
        if (FAILED(answer)) return answer;
        if (FAILED(hr = it.As(&client_))) return hr;
        WAVEFORMATEX f = {WAVE_FORMAT_IEEE_FLOAT, 2, 48000, 48000 * 8, 8, 32, 0};
        step = "format";
        hr = client_->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM,
                                 200000, 0, &f, nullptr);
        if (FAILED(hr)) return hr;
        step = "start";
        ready_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (FAILED(hr = client_->SetEventHandle(ready_))) return hr;
        if (FAILED(hr = client_->GetService(IID_PPV_ARGS(&packets_)))) return hr;
        return client_->Start();
    }
    // Waits up to 50 ms for sound and calls GOT(sample) for each, both ears mixed.
    template <class F> HRESULT hear(F got) {
        WaitForSingleObject(ready_, 50);
        for (;;) {
            UINT32 next = 0, n = 0;
            HRESULT hr = packets_->GetNextPacketSize(&next);
            if (FAILED(hr) || !next) return hr;
            BYTE* data = nullptr; DWORD flags = 0;
            hr = packets_->GetBuffer(&data, &n, &flags, nullptr, nullptr);
            if (FAILED(hr)) return hr;
            const float* s = reinterpret_cast<const float*>(data);
            const bool silent = (flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0;
            for (UINT32 i = 0; i < n; i++) got(silent ? 0.f : (s[2 * i] + s[2 * i + 1]) * 0.5f);
            packets_->ReleaseBuffer(n);
        }
    }
    void close() {
        if (client_) client_->Stop();
        packets_.Reset(); client_.Reset();
        if (ready_) CloseHandle(ready_);
        ready_ = nullptr;
    }
private:
    ComPtr<IAudioClient> client_;
    ComPtr<IAudioCaptureClient> packets_;
    HANDLE ready_ = nullptr;
};
}  // namespace hearing_
