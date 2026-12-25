/**************************************************************************/
/*  audio_driver_xsdk.cpp                                                 */
/**************************************************************************/
/* Godot Engine - xsdk audio output driver.                               */
/* Copyright (c) 2014-present Godot Engine contributors.                  */
/* This file is distributed under the MIT license; see LICENSE.           */
/**************************************************************************/

#include "audio_driver_xsdk.h"

#include "core/os/os.h"
#include "audio_frame_converter.h"
#include "audio_queue_helpers.h"
#include "xsdk/audio.h"
#include "xsdk/log.h"

#include <string.h>

static void close_audio_checked(const char *p_reason) {
    const NTSTATUS status = xsdk_audio_close();
    if (status != STATUS_SUCCESS) {
        xsdk_log_write("godot audio: xsdk_audio_close failed during %s: 0x%08X",
                p_reason, (unsigned)status);
    }
}

AudioDriverXsdk::AudioDriverXsdk() {
    samples = nullptr;
    channels = 2;
    speaker_mode = SPEAKER_MODE_STEREO;
    audio_opened = false;
    thread_started = false;
}

AudioDriverXsdk::~AudioDriverXsdk() {
    finish();
}

Error AudioDriverXsdk::init() {
    /* AudioServer may stop and reinitialize a driver. Finish the previous
     * queue/worker before resetting state, so a second init cannot leak the
     * device handle or overwrite a live thread's sample buffer. */
    finish();
    active.clear();
    exit_thread.clear();
    worker_failed.clear();
    audio_opened = false;
    thread_started = false;
    frame_timeout_count = 0;
    frame_error_count = 0;

    const NTSTATUS status = xsdk_audio_open(XSDK_AUDIO_FRAMES_AHEAD_DEFAULT);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("godot audio: xsdk_audio_open failed: 0x%08X", (unsigned)status);
        return ERR_UNAVAILABLE;
    }
    audio_opened = true;

    XsdkAudioSpeakers speakers = XSDK_AUDIO_SPEAKERS_STEREO;
    const NTSTATUS speaker_status = xsdk_audio_speakers(&speakers);
    if (!NT_SUCCESS(speaker_status)) {
        xsdk_log_write("godot audio: speaker configuration query failed: 0x%08X; using stereo",
                (unsigned)speaker_status);
    }
    if (NT_SUCCESS(speaker_status) && speakers == XSDK_AUDIO_SPEAKERS_SURROUND) {
        channels = 6;
        speaker_mode = SPEAKER_SURROUND_51;
    } else {
        if (NT_SUCCESS(speaker_status) && speakers != XSDK_AUDIO_SPEAKERS_STEREO) {
            xsdk_log_write("godot audio: unknown speaker configuration %u; using stereo", (unsigned)speakers);
        }
        channels = 2;
        speaker_mode = SPEAKER_MODE_STEREO;
    }

    samples = memnew_arr(int32_t, XSDK_AUDIO_FRAME_SAMPLES * channels);
    if (!samples) {
        close_audio_checked("sample allocation failure");
        audio_opened = false;
        return ERR_OUT_OF_MEMORY;
    }
    memset(samples, 0, sizeof(int32_t) * XSDK_AUDIO_FRAME_SAMPLES * channels);
    thread.start(AudioDriverXsdk::thread_func, this);
    if (!thread.is_started()) {
        close_audio_checked("worker creation failure");
        audio_opened = false;
        memdelete_arr(samples);
        samples = nullptr;
        return ERR_CANT_CREATE;
    }
    thread_started = true;
    return OK;
}

void AudioDriverXsdk::thread_func(void *p_userdata) {
    AudioDriverXsdk *driver = (AudioDriverXsdk *)p_userdata;
    while (!driver->exit_thread.is_set()) {
        if (!driver->active.is_set()) {
            OS::get_singleton()->delay_usec(1000);
            continue;
        }

        float *frame = nullptr;
        const NTSTATUS status = xsdk_audio_next_frame(250, &frame);
        const Xbox360AudioFrameWaitAction action = xbox360_audio_frame_wait_action(
                (uint32_t)status, frame != nullptr, driver->exit_thread.is_set(),
                STATUS_SUCCESS, STATUS_IO_TIMEOUT, STATUS_INVALID_HANDLE);
        switch (action) {
            case XBOX360_AUDIO_FRAME_STOP:
                /* INVALID_HANDLE is terminal. Count it once if the driver was
                 * not already shutting down; never spin on a closed queue. */
                if (!driver->exit_thread.is_set() && status == STATUS_INVALID_HANDLE) {
                    ++driver->frame_error_count;
                    driver->worker_failed.set();
                    driver->active.clear();
                    xsdk_log_write("godot audio: xsdk frame queue closed unexpectedly");
                }
                return;
            case XBOX360_AUDIO_FRAME_TIMEOUT:
                /* The queue is full: no mixer work is done until a slot frees. */
                ++driver->frame_timeout_count;
                OS::get_singleton()->delay_usec(1000);
                continue;
            case XBOX360_AUDIO_FRAME_ERROR:
                ++driver->frame_error_count;
                driver->worker_failed.set();
                driver->active.clear();
                xsdk_log_write("godot audio: xsdk frame wait failed: 0x%08X", (unsigned)status);
                return;
            case XBOX360_AUDIO_FRAME_READY:
                break;
        }

        if (driver->exit_thread.is_set()) return;
        driver->lock();
        driver->start_counting_ticks();
        driver->audio_server_process(XSDK_AUDIO_FRAME_SAMPLES, driver->samples);
        driver->stop_counting_ticks();
        driver->unlock();

        if (driver->exit_thread.is_set()) return;
        godot_interleaved_to_xsdk_planar(
                driver->samples, (uint32_t)driver->channels, frame, XSDK_AUDIO_FRAME_SAMPLES);
        xsdk_audio_queue_frame();
    }
}

void AudioDriverXsdk::start() {
    if (audio_opened && thread_started && !worker_failed.is_set()) active.set();
}

int AudioDriverXsdk::get_mix_rate() const { return XSDK_AUDIO_RATE_HZ; }
AudioDriver::SpeakerMode AudioDriverXsdk::get_speaker_mode() const { return speaker_mode; }
void AudioDriverXsdk::lock() { mutex.lock(); }
void AudioDriverXsdk::unlock() { mutex.unlock(); }
float AudioDriverXsdk::get_latency() { return (float)XSDK_AUDIO_FRAMES_AHEAD_DEFAULT * XSDK_AUDIO_FRAME_SAMPLES / (float)XSDK_AUDIO_RATE_HZ; }

void AudioDriverXsdk::finish() {
    active.clear();
    exit_thread.set();
    const bool close_audio = audio_opened;
    if (close_audio) {
        close_audio_checked("driver finish");
        audio_opened = false;
    }
    if (thread_started) {
        thread.wait_to_finish();
        thread_started = false;
    }
    if (close_audio) {
        XsdkAudioStats stats;
        memset(&stats, 0, sizeof(stats));
        xsdk_audio_stats(&stats);
        xsdk_log_write(
                "godot audio: played=%u silent=%u fewest_queued=%u longest_wait_us=%u timeouts=%u errors=%u",
                (unsigned)stats.played, (unsigned)stats.silent,
                (unsigned)stats.fewest_queued, (unsigned)stats.longest_wait_us,
                (unsigned)frame_timeout_count, (unsigned)frame_error_count);
    }
    if (samples) {
        memdelete_arr(samples);
        samples = nullptr;
    }
}
