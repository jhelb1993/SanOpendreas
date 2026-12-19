#pragma once
#include <SDL.h>

#if defined(__linux__) && defined(__i386__) && __has_include(<pulse/simple.h>)
#include <pulse/simple.h>
#define PC_PULSE_FALLBACK 1
#endif

// The movie queues PCM, gameplay supplies a callback. Both use stereo float
// samples. Keep the SDL device lock semantics on either output path.
class PcAudioOutput {
    SDL_AudioDeviceID id{};
    bool owner{};
#ifdef PC_PULSE_FALLBACK
    void* library{};
    decltype(&pa_simple_free) release{};
    decltype(&pa_simple_write) writeSamples{};
    pa_simple* stream{};
    SDL_mutex* mutex{};
    SDL_Thread* thread{};
    SDL_AudioStream* queue{};
    SDL_AudioCallback callback{};
    bool paused{},stopping{};

    static int SDLCALL pump(void* data) {
        auto& out=*static_cast<PcAudioOutput*>(data);
        float samples[512*2];
        while (true) {
            SDL_LockMutex(out.mutex);
            if (out.stopping) {
                SDL_UnlockMutex(out.mutex);
                break;
            }
            int bytes=0;
            if (!out.paused) {
                if (out.callback) {
                    bytes=sizeof samples;
                    out.callback(nullptr,reinterpret_cast<Uint8*>(samples),bytes);
                } else bytes=SDL_AudioStreamGet(out.queue,samples,sizeof samples);
            }
            SDL_UnlockMutex(out.mutex);
            // Never hold the mix lock while waiting for the sound server.
            if (bytes<=0) SDL_Delay(4);
            else if (out.writeSamples(out.stream,samples,bytes,nullptr)<0) {
                SDL_Log("PulseAudio playback stopped");
                return 1;
            }
        }
        return 0;
    }

    bool openPulse(const SDL_AudioSpec& spec) {
        library=SDL_LoadObject("libpulse-simple.so.0");
        if (!library) return false;
        auto create=reinterpret_cast<decltype(&pa_simple_new)>(SDL_LoadFunction(library,"pa_simple_new"));
        release=reinterpret_cast<decltype(release)>(SDL_LoadFunction(library,"pa_simple_free"));
        writeSamples=reinterpret_cast<decltype(writeSamples)>(SDL_LoadFunction(library,"pa_simple_write"));
        if (!create || !release || !writeSamples) return false;
        const pa_sample_spec format={PA_SAMPLE_FLOAT32NE,Uint32(spec.freq),2};
        const pa_buffer_attr buffers={Uint32(-1),2048*2*sizeof(float),Uint32(-1),Uint32(-1),Uint32(-1)};
        callback=spec.callback;
        stream=create(nullptr,"SanOpendreas",PA_STREAM_PLAYBACK,nullptr,callback?"Game":"Intro",
                      &format,nullptr,&buffers,nullptr);
        if (!stream) return false;
        mutex=SDL_CreateMutex();
        if (!mutex) return false;
        if (!callback) {
            queue=SDL_NewAudioStream(spec.format,2,spec.freq,spec.format,2,spec.freq);
            if (!queue) return false;
        }
        paused=true;
        stopping=false;
        thread=SDL_CreateThread(pump,"game-audio",this);
        if (thread) SDL_Log("Audio: PulseAudio (%d Hz)",spec.freq);
        return thread!=nullptr;
    }
#endif
public:
    bool open(const SDL_AudioSpec& spec) {
        bool ready=SDL_WasInit(SDL_INIT_AUDIO)!=0;
        if (!ready) owner=SDL_InitSubSystem(SDL_INIT_AUDIO)==0;
        if (ready || owner) id=SDL_OpenAudioDevice(nullptr,0,&spec,nullptr,0);
        if (id) return true;
        SDL_Log("SDL audio unavailable: %s",SDL_GetError());
#ifdef PC_PULSE_FALLBACK
        // Multilib ALSA may lack the Pulse plugin even when the native
        // client library is present. Respect explicit SDL driver choices.
        if (!SDL_getenv("SDL_AUDIODRIVER") && openPulse(spec)) return true;
#endif
        close();
        return false;
    }
    explicit operator bool() const {
#ifdef PC_PULSE_FALLBACK
        if (thread) return true;
#endif
        return id!=0;
    }
    void lock() {
        if (id) SDL_LockAudioDevice(id);
#ifdef PC_PULSE_FALLBACK
        else if (mutex) SDL_LockMutex(mutex);
#endif
    }
    void unlock() {
        if (id) SDL_UnlockAudioDevice(id);
#ifdef PC_PULSE_FALLBACK
        else if (mutex) SDL_UnlockMutex(mutex);
#endif
    }
    void pause(bool value) {
        if (id) SDL_PauseAudioDevice(id,value);
#ifdef PC_PULSE_FALLBACK
        else if (thread) { lock(); paused=value; unlock(); }
#endif
    }
    void push(const float* data,int bytes) {
        if (id) SDL_QueueAudio(id,data,bytes);
#ifdef PC_PULSE_FALLBACK
        else if (queue) {
            lock();
            if (SDL_AudioStreamAvailable(queue)<256*1024) SDL_AudioStreamPut(queue,data,bytes);
            unlock();
        }
#endif
    }
    void close() {
#ifdef PC_PULSE_FALLBACK
        if (thread) {
            lock(); stopping=true; unlock();
            SDL_WaitThread(thread,nullptr);
            thread=nullptr;
        }
        if (queue) { SDL_FreeAudioStream(queue); queue=nullptr; }
        if (mutex) { SDL_DestroyMutex(mutex); mutex=nullptr; }
        if (stream) { release(stream); stream=nullptr; }
        if (library) { SDL_UnloadObject(library); library=nullptr; }
#endif
        if (id) SDL_CloseAudioDevice(id);
        if (owner) SDL_QuitSubSystem(SDL_INIT_AUDIO);
        id=0;
        owner=false;
    }
};
