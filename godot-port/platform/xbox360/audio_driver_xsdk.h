#ifndef AUDIO_DRIVER_XSDK_H
#define AUDIO_DRIVER_XSDK_H

#include "servers/audio_server.h"
#include "core/os/mutex.h"
#include "core/os/thread.h"
#include "core/safe_refcount.h"
#include <stdint.h>

class AudioDriverXsdk : public AudioDriver {
    Thread thread;
    Mutex mutex;
    int32_t *samples;
    int channels;
    SpeakerMode speaker_mode;
    SafeFlag active;
    SafeFlag exit_thread;
    SafeFlag worker_failed;
    bool audio_opened;
    bool thread_started;
    /* Written only by the feeder thread; read after its join in finish(). */
    uint32_t frame_timeout_count;
    uint32_t frame_error_count;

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
