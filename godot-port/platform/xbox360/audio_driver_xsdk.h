#ifndef AUDIO_DRIVER_XSDK_H
#define AUDIO_DRIVER_XSDK_H

#include "servers/audio_server.h"
#include "core/os/mutex.h"
#include "core/os/thread.h"
#include "core/safe_refcount.h"

class AudioDriverXsdk : public AudioDriver {
    Thread thread;
    Mutex mutex;
    int32_t *samples;
    int channels;
    SpeakerMode speaker_mode;
    SafeFlag active;
    SafeFlag exit_thread;
    bool audio_opened;
    bool thread_started;

    static void thread_func(void *p_userdata);

public:
    virtual const char *get_name() const { return "xsdk"; }
    virtual Error init();
    virtual void start();
    virtual int get_mix_rate() const;
    virtual SpeakerMode get_speaker_mode() const;
    virtual void lock();
    virtual void unlock();
    virtual void finish();
    virtual float get_latency();

    AudioDriverXsdk();
    virtual ~AudioDriverXsdk();
};

#endif
