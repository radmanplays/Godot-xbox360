#!/usr/bin/env python3
"""Patch the pinned xsdk audio queue with a callback generation/quiescence barrier."""

import argparse
from pathlib import Path
import subprocess

PINNED_XSDK_COMMIT = "9e6de98f6b5d737bce0fecd2864edae94bdd2637"


def find_matching_brace(text, open_brace):
    depth = 0
    quote = None
    escaped = False
    line_comment = False
    block_comment = False
    index = open_brace
    while index < len(text):
        char = text[index]
        next_char = text[index + 1] if index + 1 < len(text) else ""
        if line_comment:
            if char == "\n":
                line_comment = False
        elif block_comment:
            if char == "*" and next_char == "/":
                block_comment = False
                index += 1
        elif quote:
            if escaped:
                escaped = False
            elif char == chr(92):
                escaped = True
            elif char == quote:
                quote = None
        elif char == "/" and next_char == "/":
            line_comment = True
            index += 1
        elif char == "/" and next_char == "*":
            block_comment = True
            index += 1
        elif char == '"' or char == "'":
            quote = char
        elif char == "{":
            depth += 1
        elif char == "}":
            depth -= 1
            if depth == 0:
                return index
        index += 1
    return -1


def replace_function(text, signature, next_signature, replacement, marker):
    start = text.find(signature)
    if start < 0:
        raise RuntimeError("Pinned xsdk function not found: " + signature)
    end = text.find(next_signature, start)
    if end < 0:
        raise RuntimeError("Pinned xsdk function boundary not found: " + signature)
    brace = text.find("{", start, end)
    close = find_matching_brace(text, brace) if brace >= 0 else -1
    if brace < 0 or close < 0 or close >= end:
        raise RuntimeError("Malformed pinned xsdk function: " + signature)
    if marker in text[brace:close]:
        return text
    return text[:start] + replacement + text[close + 1:]


CALLBACK = """static void callback(const uint32_t *context)
{
    /* A callback can outlive unregister. Reject stale generations before touching
     * the queue, and let close wait for callbacks already in flight. */
    __atomic_add_fetch(&audio.callback_active, 1, __ATOMIC_ACQ_REL);
    const uint32_t callback_generation = context ? context[0] : 0;
    if (callback_generation != __atomic_load_n(&audio.generation, __ATOMIC_ACQUIRE))
        goto done;
    const uint32_t driver = __atomic_load_n(&audio.driver, __ATOMIC_ACQUIRE);
    if (!driver)
        goto done;
    const uint32_t taken = audio.taken;
    const uint32_t queued = __atomic_load_n(&audio.queued, __ATOMIC_ACQUIRE);
    const uint32_t waiting = queued - taken;
    const float *frame = slot_frame(SILENCE_SLOT);
    if (waiting) {
        frame = slot_frame(taken % audio.slots);
        audio.freed_tick[(taken + 1) % audio.slots] = time_base();
        __atomic_store_n(&audio.taken, taken + 1, __ATOMIC_RELEASE);
    } else if (queued) {
        __atomic_store_n(&audio.silent, audio.silent + 1, __ATOMIC_RELAXED);
    }
    if (queued && waiting < audio.fewest_queued)
        __atomic_store_n(&audio.fewest_queued, waiting, __ATOMIC_RELAXED);
    (void)XAudioSubmitRenderDriverFrame(driver, frame);
    if (waiting)
        (void)KeSetEvent((void *)(uintptr_t)audio.event_object, 0, 0);
done:
    __atomic_sub_fetch(&audio.callback_active, 1, __ATOMIC_RELEASE);
}"""


CLOSE = """NTSTATUS xsdk_audio_close(void)
{
    const uint32_t driver = __atomic_exchange_n(&audio.driver, 0, __ATOMIC_ACQ_REL);
    if (!driver)
        return STATUS_INVALID_HANDLE;
    /* Invalidate queued callbacks before unregistering the client. */
    __atomic_add_fetch(&audio.generation, 1, __ATOMIC_ACQ_REL);
    const NTSTATUS status = NtSetEvent(audio.event, NULL);
    const uint32_t result = XAudioUnregisterRenderDriverClient(driver);
    NTSTATUS close_status = STATUS_SUCCESS;
    if (result != ERROR_SUCCESS) {
        xsdk_log_write("xsdk_audio_close: XAudioUnregisterRenderDriverClient failed: 0x%08X", (unsigned)result);
        close_status = STATUS_UNSUCCESSFUL;
    }
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("xsdk_audio_close: NtSetEvent failed: 0x%08X", (unsigned)status);
        if (NT_SUCCESS(close_status))
            close_status = status;
    }
    /* The callback may still be running after unregister returns. */
    while (__atomic_load_n(&audio.callback_active, __ATOMIC_ACQUIRE) != 0)
        (void)xsdk_thread_sleep(1);
    return close_status;
}"""


def patch_xsdk_audio(root):
    audio_path = root / "src" / "audio.c"
    if not audio_path.is_file():
        raise RuntimeError("xsdk source file is missing: " + str(audio_path))
    original = audio_path.read_text(encoding="utf-8")
    text = original
    if '#include "xsdk/thread.h"' not in text:
        raise RuntimeError("Pinned xsdk audio source lacks xsdk_thread.h sleep API")

    old_fields = "\tuint32_t driver;\n\tuint32_t frames_ahead;"
    new_fields = "\tuint32_t driver;\n\tuint32_t generation;\n\tuint32_t callback_active;\n\tuint32_t frames_ahead;"
    if new_fields not in text:
        if old_fields not in text:
            raise RuntimeError("Pinned xsdk Audio struct layout changed")
        text = text.replace(old_fields, new_fields, 1)

    text = replace_function(
        text, "static void callback(const uint32_t *context)",
        "static NTSTATUS create_once(void)", CALLBACK,
        "__atomic_add_fetch(&audio.callback_active",
    )

    old_client = "const XAUDIO_RENDER_DRIVER_CLIENT client = { .callback = callback, .context = 0 };"
    new_client = """uint32_t generation = __atomic_add_fetch(&audio.generation, 1, __ATOMIC_ACQ_REL);
    if (!generation)
        generation = __atomic_add_fetch(&audio.generation, 1, __ATOMIC_ACQ_REL);
    const XAUDIO_RENDER_DRIVER_CLIENT client = { .callback = callback, .context = generation };"""
    if new_client not in text:
        if old_client not in text:
            raise RuntimeError("Pinned xsdk audio client registration changed")
        text = text.replace(old_client, new_client, 1)

    text = replace_function(
        text, "NTSTATUS xsdk_audio_close(void)",
        "NTSTATUS xsdk_audio_speakers(", CLOSE,
        "while (__atomic_load_n(&audio.callback_active",
    )
    if text != original:
        audio_path.write_text(text, encoding="utf-8")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", required=True, type=Path)
    parser.add_argument("--allow-unpinned", action="store_true")
    args = parser.parse_args()
    root = args.root.resolve()
    if not args.allow_unpinned:
        result = subprocess.run(
            ["git", "-C", str(root), "rev-parse", "HEAD"],
            check=True, capture_output=True, text=True,
        )
        if result.stdout.strip() != PINNED_XSDK_COMMIT:
            raise SystemExit(
                "Expected pinned xsdk commit " + PINNED_XSDK_COMMIT +
                ", found " + result.stdout.strip()
            )
    patch_xsdk_audio(root)
    print("Applied xsdk audio callback generation barrier to " + str(root / "src" / "audio.c"))


if __name__ == "__main__":
    main()
