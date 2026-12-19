# Engine services and rendering research

The Xbox OS layer also overrides `OS::debug_break()` to log a diagnostic instead of inheriting a Unix `SIGTRAP`/signal path; xsdk signal delivery and debugger break semantics are not used by this port.

Research baseline: Godot 3.5.3 commit `6c814135b69d4e703956bacc2073b4b179ff5a00` and xsdk commit `9e6de98f6b5d737bce0fecd2864edae94bdd2637`. This document records the source/API findings that should drive the next implementation stages. The associated roadmap is limited to code changes, host-side validation, reproducible builds and GitHub Actions.

## 1. Platform architecture

Godot 3.5 uses `OS` as the platform service boundary. The Xbox implementation currently derives from `OS_Unix`, which supplies common thread, file-access and clock infrastructure, while the platform layer owns display, input, audio, time-zone and title-lifecycle integration.

Rendering is not a single draw callback. `VisualServerRaster` owns scene/viewport processing, visibility and render-list construction. It delegates resource storage to `RasterizerStorage`, 2D command execution to `RasterizerCanvas`, and 3D geometry execution to `RasterizerScene`. The current Xbox renderer replaces the canvas and scene rasterizers but still relies on dummy storage for some resource plumbing. A correct feature expansion must preserve the Godot server contracts rather than bypassing them with direct screen drawing.

Primary pinned source areas:
- Godot OS contract: [core/os/os.h](https://github.com/godotengine/godot/blob/6c814135b69d4e703956bacc2073b4b179ff5a00/core/os/os.h), [drivers/unix/os_unix.cpp](https://github.com/godotengine/godot/blob/6c814135b69d4e703956bacc2073b4b179ff5a00/drivers/unix/os_unix.cpp), [drivers/unix/file_access_unix.cpp](https://github.com/godotengine/godot/blob/6c814135b69d4e703956bacc2073b4b179ff5a00/drivers/unix/file_access_unix.cpp), [drivers/unix/dir_access_unix.cpp](https://github.com/godotengine/godot/blob/6c814135b69d4e703956bacc2073b4b179ff5a00/drivers/unix/dir_access_unix.cpp).
- Godot renderer contracts: [servers/visual/rasterizer.h](https://github.com/godotengine/godot/blob/6c814135b69d4e703956bacc2073b4b179ff5a00/servers/visual/rasterizer.h), [visual_server_viewport.cpp](https://github.com/godotengine/godot/blob/6c814135b69d4e703956bacc2073b4b179ff5a00/servers/visual/visual_server_viewport.cpp), [visual_server_canvas.cpp](https://github.com/godotengine/godot/blob/6c814135b69d4e703956bacc2073b4b179ff5a00/servers/visual/visual_server_canvas.cpp), [visual_server_scene.cpp](https://github.com/godotengine/godot/blob/6c814135b69d4e703956bacc2073b4b179ff5a00/servers/visual/visual_server_scene.cpp).
- xsdk API contract: [docs/GUIDE.md](https://github.com/xenosworks/xsdk/blob/9e6de98f6b5d737bce0fecd2864edae94bdd2637/docs/GUIDE.md), [docs/PARITY.md](https://github.com/xenosworks/xsdk/blob/9e6de98f6b5d737bce0fecd2864edae94bdd2637/docs/PARITY.md), [docs/PITFALLS.md](https://github.com/xenosworks/xsdk/blob/9e6de98f6b5d737bce0fecd2864edae94bdd2637/docs/PITFALLS.md).

## 2. Engine service audit

### 2.1 Persistent user storage and filesystem

**Godot contract.** `ProjectSettings::globalize_path()` converts `user://` by replacing its `user:/` prefix with `OS::get_user_data_dir()`. The platform therefore must return an absolute/drive-qualified writable directory before project code starts using `user://`. The Unix file and directory access implementations then use normal POSIX operations against that path.

**xsdk capability.** The pinned xsdk exposes POSIX `open/read/write/pread/pwrite/lseek/stat/fstat/fsync/fdatasync/truncate/ftruncate/access/mkdir/rmdir/unlink/rename/opendir/readdir` and `std::filesystem` on mounted drives. XAM content saves are mounted as a drive through `xsdk_save_mount()`, completed through `xsdk_save_wait()`, and flushed/closed through `xsdk_save_unmount()`. A save is scoped by the XEX title ID; a no-profile save uses `XSDK_XAM_USER_NONE`. The `XsdkSave` object and overlapped state must remain alive until asynchronous work completes. The platform waits in 30-second intervals and logs each still-pending interval; a host-tested wait-action classifier starts only for `ERROR_IO_PENDING`, retries only `ERROR_IO_INCOMPLETE` from an active wait, and treats every other completion status as terminal. It does not abandon an outstanding XAM operation and risk reusing its overlapped storage.

**Implementation direction.**
- Use a per-title XAM content package as the writable `user://` root, not `game:` (the title content directory) and not the host process working directory.
- Mount before the project loads, retain the save object for the full OS lifetime, and flush/unmount after the engine has stopped using files.
- Keep the fallback explicit if mounting fails; log the XAM status and do not claim persistence when the save drive is unavailable.
- Add host tests for drive-root/path joining and source-level lifecycle checks; compile the integration against the pinned xsdk headers and library in CI.
- Audit Godot's Unix file/directory implementation against FATX semantics. xsdk documents no symlinks, limited mode bits/read-only behavior, and restrictions on removing or renaming open files. The platform patch's `lstat -> stat` compatibility mapping is only a narrow fallback, not proof of full POSIX semantics.

**Current directory enumeration change.** The installer now replaces the Unix `_get_drives()` behavior on Xbox. It probes `game:/`, `cache:/`, `save:/`, `hdd:/`, `usb:/`, `dvd:/` and `mu:/` with `stat()` and includes only roots that resolve to directories; `game:/` is always included as the title-content fallback. This reflects xsdk's drive aliases and avoids presenting Unix `/` and `$HOME` as console volumes. USB/DVD/memory-unit entries are conditional on mounted media, and `save:/` appears only while the XAM package is mounted.

Host installer tests exercise the generated Xbox branch and its root filtering. The build-patched XSDK resolver and Godot FileAccess reject components over 42 bytes and non-ASCII bytes before they reach the kernel. This does not constitute a complete FATX filesystem implementation: case-folding, no symlinks, open-file rename/delete behavior, permission loss and 2-second timestamp granularity still constrain the inherited Unix access layer.

**Current branch change.** `OS_Xbox360` mounts a per-title `godot_user_data` package as `save:`, maps `user://` to `save:/` after a successful mount, and flushes/unmounts it during core finalization. Godot 3.5.3's base `OS::get_user_data_dir()` returns `.`; therefore a failed XAM mount must not inherit that implicit working-directory behavior. The platform now explicitly maps the fallback to `game:/`, the title-content drive. This fallback is not claimed to be persistent. Godot's global data, config and cache roots also resolve to this title-scoped user-data root rather than inheriting the base OS `.` directory; the console has one XAM title-save namespace rather than separate desktop XDG roots. A host helper test covers both root selections, and the current branch's PowerPC build validates compilation/linking of the XAM integration; actual save read-back remains outside host CI.

**FATX/POSIX constraints confirmed in the pinned source.** xsdk's `src/path.c` resolves POSIX `/` and `\\` separators, drive-qualified paths, and `.`/`..` components. Its internal `XSDK_PATH_BYTES` bound is 549 bytes, while FATX independently limits each filename component to 42 characters. The Xbox build patches this resolver to reject components over 42 bytes with `ENAMETOOLONG` and non-ASCII bytes with `EILSEQ` before creating the kernel `ANSI_STRING`; Godot's file-open path also returns `ERR_FILE_BAD_PATH` for those cases. The ASCII restriction prevents UTF-8 filenames from being silently mis-decoded by the ANSI path interface. Other FATX-invalid punctuation remains subject to the kernel's own name validation. The Godot Unix `FileAccess::_open()` patch updates `last_error` to `ERR_FILE_BAD_PATH` when the shared path guard rejects an overlong/non-ASCII path, keeping `get_error()` consistent with the immediate return. The patched `DirAccessUnix` `make_dir`, `change_dir`, `rename` and `remove` methods translate xsdk's `ENAMETOOLONG`/`EILSEQ` path-validation errors to `ERR_FILE_BAD_PATH`; unrelated filesystem failures retain their upstream mappings. Godot's optional backup-save implementation appends `.tmp`; for valid final names of 39–42 bytes this suffix would exceed the FATX component limit. The Xbox patch now keeps the temp-file/rename transaction when the suffixed name fits and writes directly to the final name otherwise. That fallback preserves the ability to save but loses the backup-save atomicity guarantee for those longer names.

FATX does not provide POSIX symbolic links. The port maps `lstat` to `stat` for link checks and now explicitly returns `ERR_UNAVAILABLE` from Godot's `DirAccessUnix::create_link()`. FATX also rejects removing or renaming files that remain open; the pinned xsdk maps the sharing violation to `EBUSY`. Permission bits are not general POSIX permissions: xsdk represents the owner's write bit through the read-only attribute, and FATX does not retain that attribute, so permission changes are not a supported capability. File timestamps have two-second granularity and are rounded up, not nanosecond-accurate. These are platform limits, not missing code that can be solved by claiming POSIX parity.

**Save isolation caveat.** XAM content is scoped by the title ID embedded in the XEX, not by the PCK name or project name. The current SCons template defaults to title ID `0x474F4432`; `XBOX360_TITLE_ID` can override it at template-build time. Multiple projects built with the same default ID can therefore share the `godot_user_data` package for the same XAM user. The current editor exporter copies a prebuilt XEX template and does not yet assign a per-project title ID. Unique per-project save isolation remains an export-integration task; this branch must not describe the default as unique per project.

Primary references for this audit: pinned Godot `drivers/unix/file_access_unix.cpp` and `drivers/unix/dir_access_unix.cpp`; pinned xsdk `src/path.c`, `src/file.c`, `src/dir.c`, `src/save.c`, `include/xsdk/xam.h`, `docs/GUIDE.md` (“Files and paths” / “Saves, the user and XAM's dialogs”) and `docs/HARDWARE.md` (“FATX keeps no read-only attribute”).

### 2.2 Networking

**xsdk capability.** The pinned xsdk POSIX layer documents TCP/UDP sockets, `poll`, `select`, non-blocking mode, socket timeouts, DNS through `getaddrinfo`, interface enumeration and TLS 1.2 through its mbedTLS port.

Its weak `xsdk_network_limits` defaults to zero, which delegates to XAM's defaults: 32 stream sockets, 8 datagram sockets, and 16 KiB receive/send buffers. The XAM layer supports higher per-title maxima, but the port does not override the defaults.

xsdk's `getaddrinfo()` accepts `AF_INET` and `AF_UNSPEC` (the latter still returns IPv4 addresses); this is compatible with Godot's TLS socket wrapper. `getifaddrs()` exposes one `eth0` interface; until XAM assigns an IPv4 address, it lists the interface with `ifa_addr == NULL`. Godot 3.5.3's Unix adapter checks that pointer before reading `sa_family`. xsdk provides no netmask. It documents no IPv6, no System Link secure transport, and XAM refuses a useful `SO_ERROR` cause: xsdk returns zero until its select path marks a socket in the error set, then reports only `EIO`. The Godot poll adapter now queries `SO_ERROR` on `POLLERR` and copies that value to `errno` before the existing error mapper runs, avoiding stale errno while retaining the intentionally generic failure. Pinned Mbed TLS `mbedtls_net_poll()` and `mbedtls_net_recv_timeout()` use `select()` and reject socket fds at or above `FD_SETSIZE`; the Xbox installer replaces both waits with a single-descriptor xsdk `poll()` call, preserving the API's infinite-timeout conventions and avoiding an out-of-range `FD_SET` for later socket slots. `POLLHUP` is also surfaced as read readiness, matching `select()`'s behavior for a peer that has closed its send side. Finite Mbed TLS waits calculate a monotonic deadline and recompute the remaining poll interval after `EINTR` or an `INT_MAX`-millisecond poll chunk, so retries do not restart or shorten the caller's timeout. The helper takes an API-specific infinite sentinel: `UINT32_MAX` for `mbedtls_net_poll()` and zero for `mbedtls_net_recv_timeout()`, so a long but finite receive timeout remains finite. xsdk reserves 232 socket descriptor slots, but each XAM `WSA_FD_SET` holds only 64 handles. The `poll()` implementation adds every watched socket to the exception set, so a single poll call is limited to 64 valid descriptors and returns `EINVAL` if that set overflows; descriptors above the `FD_SETSIZE` boundary are usable through `poll()` but not `select()`. `select()` can address only the first 29 socket descriptors because their fd values begin at 35 and `FD_SETSIZE` is 64. `poll()`/`select()` with no descriptors and an infinite timeout return `EINVAL` in this xsdk implementation rather than blocking indefinitely; use the OS delay API for sleeping.

**Current implementation.** The installer patch includes Godot 3.5.3's `net_socket_posix.cpp` and `ip_unix.cpp` behind Xbox-specific compatibility edits. The socket adapter creates IPv4-only sockets, uses xsdk's BSD TCP/UDP calls, retains the POSIX nonblocking/poll path, restricts DNS resolution to AF_INET and rejects all Godot address-type values except TYPE_IPV4 and TYPE_ANY, and filters interface enumeration to IPv4. Multicast join/leave is rejected with `ERR_UNAVAILABLE`; datagram destination addresses are checked as IPv4 before `sendto()` so unsupported address families cannot become zero-length sockaddr syscalls; the `FIONREAD`/ioctl-based available-byte query returns -1 because xsdk does not expose that ioctl. `SO_REUSEPORT` is explicitly unavailable: the Xbox patcher compiles the POSIX implementation out and emits a thread-safe one-time verbose warning (an atomic exchange) instead of incorrectly aliasing it to `SO_REUSEADDR`. The patcher tests assert source registration, unsupported-family behavior, the verbose `SO_REUSEPORT` no-op, `POLLERR`/`SO_ERROR` translation and idempotence.


**Godot TLS integration under development.** The Xbox detector now enables Godot 3.5.3's built-in mbedTLS module. Its generic Unix entropy poll reads `/dev/urandom`, which xsdk does not provide; the installer patches that function to call xsdk's `getentropy()` instead.

xsdk follows the POSIX 256-byte maximum per `getentropy()` call, so a host-tested helper splits larger Mbed TLS entropy requests into bounded chunks and fails immediately if any chunk fails. The installer also adds `XBOX360_ENABLED` to the upstream platform guards in `entropy_poll.c` and `net_sockets.c` so this POSIX-compatible PowerPC target does not depend on GCC Unix macro aliases. The module is enabled in source, but the current host run has exposed defects in its installer patch and helper test; a successful PowerPC build is still required before describing the enabled TLS module as target-compiled. No TLS handshake/runtime behavior is claimed validated.

Primary networking references: pinned xsdk `include/xsdk/net.h`, `src/netdb.c`, `src/socket.c`, `src/entropy.c`, `docs/GUIDE.md` (“Sockets” / “Porting: the C and POSIX calls”), and pinned Godot `drivers/unix/net_socket_posix.cpp`, `drivers/unix/ip_unix.cpp`, `thirdparty/mbedtls/library/entropy_poll.c`, `thirdparty/mbedtls/library/net_sockets.c` and `modules/mbedtls/SCsub`.
**Remaining constraints and validation.**
- IPv6, IPv6-only sockets, multicast groups and Xbox Live/System Link-specific services remain unsupported.
- The interface-index fallback is a single xsdk interface index; do not assume desktop interface enumeration semantics.
- Confirm nonblocking, timeout and error-code mapping in the PowerPC build, and add host fixtures for address conversion and error translation. Runtime socket behavior is not claimed validated by a cross-build alone.

### 2.3 Controller input

**Current implementation.** The OS polls all four controller indices, tracks button/axis history per device, announces connect/disconnect transitions, releases stale state on disconnect, and maps Godot weak/strong vibration requests to the two XAM motor speeds. Vibration duration is expired using Godot's timestamp/duration values; repeated motor commands are suppressed unless the request changes. Host tests cover normalized motor conversion, including clamping and invalid values.

**xsdk capability.** The pinned kernel interface exposes `XamInputGetState` and `XamInputSetState`; the latter accepts 16-bit left/right motor speeds. xsdk documents controller indices 0–3. Godot 3.5's `InputDefault` stores vibration magnitudes, duration and a monotonic timestamp; the platform polls those values from its main loop.

**Remaining direction.**
- Stick axes mirror pinned Godot 3.5.3 Windows XInput `axis_correct()`: values with absolute magnitude below 10 map to zero, negative values divide by 32768, positive values by 32767, and Y axes are inverted. Trigger values below 10 map to -1; the rest of the 0–255 range maps linearly to -1..1. Per-axis change detection emits every changed normalized value; InputMap still owns action-level deadzones. Host fixtures cover the center threshold, endpoints, inversion, trigger mapping, vibration motor conversion and duration expiry. Disconnect cleanup now emits zero for released stick axes and -1 for both resting trigger axes, preserving Godot's trigger neutral contract instead of resetting trigger inputs to the mid-point.
- Host-testable poll-result and connection-transition helpers cover reconnect/disconnect classification. Button and axis releases are emitted only on an explicit disconnected result.
- Remaining: target hotplug, analog calibration, trigger response and vibration behavior remain unvalidated.

**Pinned XAM error handling.** `XamInputGetState` reports `ERROR_DEVICE_NOT_CONNECTED` (`0x48F`) for an absent controller; other errors are not evidence of physical disconnection. The poller releases button/axis/vibration state only for the explicit disconnected result. Other read errors are logged once per distinct code while preserving the last known state. The connected pad's vibration duration is still updated during transient read failures, so a rumble deadline is not paused merely because input sampling temporarily failed. Failed `XamInputSetState` vibration writes are likewise logged once per distinct code and retried on subsequent frames. Host helper tests cover poll-result classification and connection transitions; XAM input and vibration still require runtime validation.

### 2.4 Audio

**Current implementation.** `AudioDriverXsdk` owns an asynchronous worker, obtains frames from `xsdk_audio_next_frame`, runs Godot's mixer, converts interleaved Q31 samples to xsdk's planar float layout and queues the frame. It selects stereo or 5.1 from the xsdk speaker query.

**Pinned Godot mix-layout audit (`servers/audio_server.h`, `servers/audio_server.cpp`).** Godot's `AudioServer::get_channel_count()` returns three stereo-pair buffers for `SPEAKER_SURROUND_51`; `_driver_process()` interleaves each pair at `k * 2 + 0/1`, yielding six samples per frame. The Xbox driver selects six source channels only when xsdk reports surround, requests `XSDK_AUDIO_FRAME_SAMPLES` per queue slot, and converts the interleaved samples into xsdk's planar layout. The host converter fixture checks channel-index preservation and silence in unused channels for stereo. This verifies buffer sizing and conversion structure; it does not validate physical speaker routing on hardware.

**Pinned-source audit (xsdk `src/audio.c`, `include/xsdk/audio.h`).** `xsdk_audio_next_frame()` returns a pointer into xsdk's persistent physical-memory ring; that pointer remains the current feeder slot until `xsdk_audio_queue_frame()` advances the queue. The kernel callback consumes the oldest queued slot or a dedicated silence slot, then signals the feeder event. `xsdk_audio_close()` clears the client registration and wakes a blocked feeder; the ring and event are intentionally retained by xsdk because a callback may still be in flight after unregistering. The port's pinned-xsdk patch adds a per-registration generation token so late callbacks from a previous open are rejected, plus an in-flight callback count that close drains after unregistering. The patcher is idempotent and only rewrites `src/audio.c` when its content changes, avoiding needless xsdk rebuilds in repeated debug/release builds. A host pthread fixture compiles and executes the patched callback, proving callbacks from closed/previous generations are ignored and close waits for a deliberately blocked callback to drain. The API accepts one audio client per title. These details explain why the Godot driver must not free or reuse the returned frame and why worker/device shutdown ordering matters. The six-channel order is front-left, front-right, center, LFE, back-left, back-right; each frame is 256 samples per channel at 48 kHz. XMA decoding and capture are not part of this PCM path.

**Implemented in the current branch.** Reinitialization first calls finish() so an existing feeder thread is joined and its device closed before new buffers are allocated. A host-tested wait-state classifier separates a ready frame, a full-queue timeout, an unexpected error and a closed device. A timeout does not run the mixer and retries after a short yield; unexpected errors are counted and retried; `STATUS_INVALID_HANDLE` stops the feeder instead of spinning on a permanently closed queue. A shutdown request takes precedence over timeout/error accounting. Shutdown snapshots xsdk's played/silent/fewest-queued/longest-wait statistics and logs them together with feeder timeout/error counters after the worker has joined. Every open/close failure path now records the NTSTATUS and the cleanup context (allocation failure, worker creation failure or normal finish) rather than silently discarding cleanup errors.

The pinned xsdk contract is explicit: `xsdk_audio_next_frame()` waits for a free slot, returns `STATUS_IO_TIMEOUT` when none frees before the requested wait, returns `STATUS_INVALID_HANDLE` after close, and hands the same frame buffer back until `xsdk_audio_queue_frame()` is called. `xsdk_audio_close()` wakes that wait, but the platform worker is told to exit, the xsdk client is closed to wake any blocked queue wait, and the worker is then joined before its sample buffer is released. If the worker already owns a frame while mixing, it observes the exit flag before conversion/queue submission and returns; the xsdk ring itself remains allocated across close. The callback generation barrier prevents an old callback from consuming frames after a later reopen. The driver queues only when the wait result is success and the frame pointer is non-null. The 250 ms bounded queue wait is interrupted by the close event; the 1 ms delay applies only while the driver is paused.

**Remaining direction.**
- Keep the physical stereo/5.1 speaker route unvalidated; the pinned source audit and host fixtures cover channel count and conversion layout, not the console's audible output.
- Add deterministic host fixtures for full AudioServer stream lifecycle, restart, underrun and close while idle; current host tests cover queue wait-state classification and the pinned-xsdk patcher's generation/drain transformation and idempotence, but do not execute the PowerPC callback.
- Keep XMA decoding out of the PCM engine audio milestone: Godot's mixer already produces PCM and does not require the console's XMA voice path.

### 2.5 Time, threads and OS lifecycle

**Pinned clock audit (`xsdk` `src/time.c`).** `CLOCK_MONOTONIC` and `CLOCK_MONOTONIC_RAW` read the CPU time base at 49.875 MHz; `CLOCK_REALTIME` reads `KeQuerySystemTime` and has a documented 1 ms step. Godot's elapsed-tick API must therefore use the monotonic clock, not the wall clock. `OS_Xbox360::get_ticks_usec()` now anchors its fallback epoch to `clock_gettime(CLOCK_MONOTONIC)` and bridges the reset-at-open GPU clock to that epoch. Wall-clock date conversion uses 64-bit Gregorian arithmetic rather than toolchain-width-dependent `time_t`; `delay_usec()` uses xsdk's `nanosleep()` loop to avoid the kernel wait's documented early-by-one-tick return. It clamps every returned value against the last tick, including after GPU teardown or clock reset. Host helper coverage exercises timespec conversion, elapsed subtraction and monotonic clamping.

**xsdk capability.** The pinned xsdk documents monotonic and wall clocks, sleeps, pthreads, mutexes, condition variables, read/write locks, semaphores, and thread placement. It does not provide general process creation, `fork/exec`, shared libraries/`dlopen`, or POSIX signal delivery. The current platform already disables or stubs desktop-only process and dynamic-library paths. Its `src/exit.c` defines the only title process ID as `TITLE_PID = 1`, and `getpid()` returns that value; Godot deliberately inherits `OS_Unix::get_process_id()` for this supported query. `kill(pid, signal)` terminates the title itself when given PID 1, so Godot's child-process `kill()` must remain unavailable rather than calling that API. The Xbox OS layer also returns `ERR_UNAVAILABLE` for `execute()` and `false` for `is_process_running()` because it never creates child processes.

**Implementation direction.**
- Keep the supported thread and clock paths on xsdk/newlib; add source-level assertions and CI link probes for required symbols.
- Audit every `OS` virtual override and every inherited `OS_Unix` method. Mark process launching, dynamic libraries and signal-dependent debugging unavailable where the console has no corresponding service.
- Keep the Guide/XAM dialog state in the main frame loop; do not block the rendering thread waiting for UI completion.
- Add host tests for OS service results that can be isolated from kernel state; the console locale mapping and frame-pumped XAM dialog wiring/UTF-16 conversion have host coverage. A pure dialog lifecycle classifier tests pending, completion, cancellation/error and quit deferral without invoking XAM; actual XAM UI behavior is not validated by host CI.


**Current source audit.** xsdk's sysconf(_SC_NPROCESSORS_CONF) and sysconf(_SC_NPROCESSORS_ONLN) both return six, matching the console's three dual-threaded cores; inherited OS_Unix::get_processor_count() is therefore correct. xsdk exposes the console's language through xsdk_system_language(); OS_Xbox360::get_locale() now maps all twelve pinned XSDK_LANGUAGE_* values to Godot locale tags and falls back to English for unknown values. A host C++ helper test covers every enum value.

Godot's inherited `OS::dialog_show()` and `dialog_input_text()` synchronously read stdin; the Xbox port could not inherit that behavior because its stdin service returns an empty string. The platform now implements both using xsdk's asynchronous XAM keyboard/message-box APIs. The OS object owns the overlapped structure, UTF-16 input/output buffers, title/description/button storage and callback `ObjectID` until the overlapped operation completes. Both message-box and keyboard start results pass through the same pending/success/error classifier before buffers are retained or callbacks are dispatched. The frame loop polls `xsdk_xam_wait()` with timeout zero and resolves the callback object through `ObjectDB` before queueing it with `call_deferred()`, so deleted callback targets are safely ignored. XAM UI notification state is initialized during OS core setup and polled once per frame with `xsdk_system_ui_open()` before input polling and rendering. Both application quit requests and the controller exit chord are deferred until the outstanding XAM operation completes, keeping the overlapped structure and buffers alive while presentation continues. Host tests cover UTF-16 conversion (including surrogate pairs and truncation) and source-level frame-pump/callback/teardown wiring. They do not prove the actual XAM keyboard/message-box interaction, cancellation or Guide behavior on console.
## 3. Rendering feature audit

### 3.1 Godot's rendering pipeline

Godot's VisualServer performs scene/viewport orchestration and builds render lists. The Xbox rasterizer consumes those lists. The renderer has a 1280×720 display framebuffer plus independent CPU color/depth allocations for software render targets; CanvasItem and 3D scene rendering are configured against the selected target. The screen and each Viewport target remain CPU-rendered and are published through xsdk texture upload/presentation, not through Xenos draws.

The remaining structural work is resource parity and target-flag semantics rather than basic target creation:
1. Extend texture, mesh and material resource behavior beyond the current dummy-storage-backed CPU subset.
2. Complete depth texture export, external XR surfaces and all render-target flags.
3. Cover update/clear modes and resize/lifetime edge cases with deterministic host images.
4. Implement common 2D/3D semantics against those resources, then evaluate the Xenos backend for performance and feature coverage.

### 3.2 Viewports and render targets

The scene environment stores `canvas_max_layer` (default 0) and implements `environment_get_canvas_max_layer()`. This is required by pinned Godot `VisualServerViewport::_draw_viewport()`, which reads the value when `ENV_BG_CANVAS` is selected to decide which canvas layers render behind 3D. Sky custom FOV/orientation setters are also overridden and report non-default requests instead of silently inheriting dummy no-ops. The dummy base's `shadow_atlas_create()` returns an invalid RID, so shadow diagnostics inspect the culled light instances and `RasterizerStorage::light_has_shadow()` as well as the atlas RID; otherwise a shadow-enabled light could be silently treated as a normal unshadowed light.


Godot 3.5 Viewports can own separate 2D/3D worlds, act as render targets, expose a ViewportTexture, control clear/update behavior and be composited by a ViewportContainer. The Xbox rasterizer has independent software color/depth buffers per target and explicit target switching. It flushes the old target's color into its backing texture before switching, publishes a 3D scene pass before subsequent CanvasItem sampling, and composites target textures to the display framebuffer.

**Implemented target contract.**
- Each software render target owns a color buffer and depth buffer, supports allocation/resize (bounded to 4096 per side and a 16 MiB combined color/depth limit), and publishes RGBA8 backing texture data. Invalid dimensions, budget overflow and allocation failures are reported once per category; unchanged dimensions do not reallocate or clear the existing target.
- `RENDER_TARGET_NO_SAMPLING` returns an invalid texture RID; merely selecting/rendering a target does not mark it as sampled.
- `texture_get_revision()` marks the target used when the texture cache consumes the backing texture, allowing on-demand update tracking to follow sampling rather than viewport selection.
- Target switching flushes the previous target; restore publishes a 3D pass before later canvas draws.
- Transparent and vertical-flip target flags, clear behavior, on-demand-use tracking and screen compositing are implemented in source.

**Remaining target gaps.**
- Depth texture export is currently unavailable (returns 0); external XR surfaces are recorded but not rendered.
- MSAA, FXAA, debanding and sharpen settings are no-ops.
- MSAA, FXAA, debanding, sharpening, external texture surfaces and depth-texture export remain unsupported and are now reported when requested. Full render-target format/flag behavior and lifetime edge cases still need image-fixture coverage.

### 3.3 CanvasItem / 2D

**Pinned command enum audit (`servers/visual/rasterizer.h`, `Item::Command`).** Godot 3.5.3 defines 12 CanvasItem command types: line, polyline, rect, nine-patch, primitive, polygon, mesh, multimesh, particles, circle, transform and clip-ignore. The Xbox dispatcher has explicit cases for all 12; 11 are implemented in the CPU renderer and `TYPE_PARTICLES` is explicitly unsupported. The default branch also reports unknown future/out-of-range command values. Unsupported known command types and unknown values are logged once per renderer instance rather than silently discarded. This is command-dispatch coverage, not feature parity: antialias flags, normal maps, polygon bones/weights, particle rendering and shader/material execution remain unsupported.

**Already present.** The CPU canvas supports a subset of transformed primitives, polygons/triangle arrays, textured primitives, clipping and source-over alpha.

A source audit found that the second triangle of `draw_textured_quad()` omitted the `filter` argument even though the first triangle received it. Both calls now pass the `TEXTURE_FLAG_FILTER`-derived value, and the host structural regression asserts that the two triangle calls remain symmetric. A subsequent shader comparison also corrected `CANVAS_RECT_CLIP_UV`: the CPU sampler now clamps each interpolated fragment UV, rather than clamping the quad's four UV vertices. A pixel-level host fixture distinguishes the two behaviors. This is a focused rasterizer regression test, not a full scene golden-image test.

**Remaining common semantics.**
- Nine-patches are implemented with separate horizontal/vertical stretch, tile and tile-fit modes, border geometry and optional center omission. The renderer reads Godot 3.5's `rendering/2d/options/ninepatch_mode` (default 1): scaling mode uses the upstream shared `s_ratio = max(1, source_width/draw_width, source_height/draw_height)` for both axes; fixed mode uses ratio 1. Host fixtures cover scaled border geometry and center mapping. `CANVAS_RECT_CLIP_UV` clamps the interpolated UV per sample to the source-region bounds after tile/flip/transpose mapping, matching the GLES3 fragment shader. Remaining work includes full edge-case compatibility for every source-rectangle/flip/transpose combination. Nearest/bilinear filter selection and GL mirrored-repeat addressing are implemented for the current 2D and 3D CPU sampling paths; mipmap selection, anisotropic filtering and sRGB-to-linear conversion remain unsupported and are reported once per flag.
- CanvasItem modulation, self-modulation, per-vertex color and blend modes.
- `TEXTURE_FLAG_FILTER` now selects nearest or bilinear CPU sampling in 2D CanvasItem and 3D material paths. Repeat/clamp/mirrored-repeat selection is supported. Mip selection, anisotropic filtering and sRGB-to-linear conversion remain future work and are reported.
- Mesh and multimesh canvas commands, particles, polygon skeleton/bone data and custom draw commands.
- CanvasItem material/shader behavior, screen-reading effects and light/shadow interactions.
- Font atlas/glyph drawing, clipping and transform edge cases required by Control/UI scenes.

**Implementation direction.** Work from Godot 3.5's `RasterizerCanvas::canvas_render_items` command switch and storage accessors. Add one command family at a time with a host-rendered fixture and pixel comparison. Avoid implementing an approximate command while reporting it as fully supported.


**Unsupported-command diagnostics.** The Xbox CanvasItem dispatcher now logs each unimplemented `Command::TYPE_*` value once (with an aggregate bucket for out-of-range values) instead of silently ignoring it. This is a diagnostics improvement only; it does not add command rendering coverage. The remaining particle, shader/material, blend-mode and advanced texture paths remain explicitly incomplete.
### 3.4 3D geometry, materials and scene effects

**Already present.** The current CPU scene path handles basic indexed/unindexed triangles, strips/fans, camera transforms, clipping, depth, normals, vertex colors, UV0, basic albedo textures and diffuse directional/omni/spot lighting.

**Remaining geometry semantics.** Backface culling follows Godot's pinned GLES3 `glFrontFace(GL_CW)` convention, with positive signed area in the CPU renderer's top-left screen coordinates treated as front-facing. Material shader `render_mode` tokens `cull_back`, `cull_front` and `cull_disabled` select the matching software cull behavior; token matching is bounded to the render-mode statement and absent mode defaults to back-face culling. This requires retaining the source text submitted through Godot's shader-storage API; the port stores that source and uses it only for supported metadata such as cull mode. It does not compile or execute arbitrary spatial shader code; the scene renderer emits a one-time diagnostic when a non-empty spatial shader is encountered. Host tests cover both winding decisions and shader token parsing. The scene path still logs when shadow atlases, reflection probes or sky backgrounds are requested but unsupported.


- Skeleton/bone deformation and blend shapes.
- CPU MultiMesh storage supports 2D/3D instance transforms, optional float/8-bit colors and custom data, bulk array replacement, visible-instance limits and transformed AABB calculation. The 2D CanvasItem renderer draws visible instances through the 2D mesh path. The 3D scene renderer expands visible MultiMesh instances into CPU mesh submissions, including 2D/3D transforms and instance color modulation. Physics interpolation, custom-data shader semantics, particles, immediate geometry and LOD remain unsupported.
- Additional surface formats/attributes, UV2/lightmaps and proper instance/surface material precedence for all material types.

**Remaining material semantics.**
- Mipmapped sampling, normal maps, specular, metallic/roughness, emission, alpha-scissor/depth-prepass behavior, material overlays/next passes and ShaderMaterial. Nearest/bilinear CPU filtering and mirrored-repeat addressing are implemented for 2D and 3D RGBA8 textures; mipmaps, anisotropic filtering and sRGB-to-linear conversion remain unsupported and are reported.
- Godot's Spatial shader language is not directly the same as the subset of GLSL accepted by xost. Shader support needs an explicit compiler path and a documented accepted subset; accepting arbitrary ShaderMaterial while silently ignoring its shader is incorrect.

**Remaining scene effects.**
- Shadow maps and shadow receiving, reflection/GI probes, sky rendering, fog, SSAO, SSR, DOF, glow, non-default tonemapping and color adjustment remain unsupported. The scene adapter now overrides the corresponding environment setters and emits one-time diagnostics for enabled effect categories; ambient/background color and direct linear lighting remain implemented.
- Correct object-level transparency ordering and alpha modes; average-depth per-triangle sorting is not correct for intersecting geometry.

**Implementation direction.** Build a feature matrix from the Godot 3.5 rasterizer interface and material flags. Implement geometry features that reuse existing CPU buffers first, then material sampling and transparency. Keep expensive screen-space effects and a full PBR path behind the Xenos GPU backend milestone unless a host reference implementation is both correct and affordable.

### 3.5 Xenos GPU backend feasibility

The pinned xsdk GPU API is substantially more capable than the current port uses: it documents vertex/pixel shaders, multiple vertex streams, indexed and non-indexed triangle topologies, depth/stencil, blending, scissor/viewport, texture formats and samplers, render targets, resolves, multisampling and multiple render targets. It also documents an offline shader toolchain that translates a supported GLSL/SPIR-V subset and Shader Model 3 HLSL into Xenos microcode.

This makes a hardware renderer a realistic architectural direction, but not a drop-in replacement:
- Godot's 3.5 rasterizer interface is higher-level than a D3D9 draw API.
- Godot's built-in ShaderLanguage output and generated core shaders must be checked against xost's accepted subset.
- GPU allocations require 64 KiB page awareness, 4-byte vertex/index alignment, 4 KiB texture alignment, explicit cache invalidation and careful fences/lifetimes.
- Xenos render targets live in eDRAM and must be resolved to memory/textures; state must be re-established after resolves.
- Big-endian CPU data and Xenos texture/front-buffer byte order need explicit conversion tests.

**Implementation direction.** Prototype the backend behind the existing Rasterizer interfaces, first drawing an untextured CanvasItem triangle and a basic textured 3D mesh. Add a shader compilation/link probe and resource lifetime tests before expanding feature coverage. Keep the CPU renderer as a correctness oracle and fallback until feature parity is demonstrated by host-side golden images and CI build artifacts.

## 4. Ordered implementation gates

The next work must stay on engine services and rendering until their code/CI gates are complete. Exporter packaging, distribution bundles and release automation remain later work.

1. **Storage/filesystem:** XAM save mount, `user://` mapping, flush/unmount, path semantics, file/directory fixtures.
2. **Networking:** enable the supported POSIX sources, resolve link dependencies, explicitly scope unsupported networking features.
3. **Input:** four-device state, reconnect cleanup, vibration and normalized axes.
4. **Audio/lifecycle:** channel correctness, timeout/underrun accounting, restart and shutdown safety.
5. **Viewport/storage renderer foundation:** independent render targets, texture exposure, resize and clear modes.
6. **2D completion:** common CanvasItem commands, blend/filter modes, fonts and host image fixtures.
7. **3D completion:** geometry deformation/instancing, material semantics, transparency, then environment/shadow features.
8. **Xenos backend:** GPU resource layer, shader subset, CanvasItem path, then 3D path; keep CPU tests as regression coverage.
9. **Compatibility/diagnostics:** feature matrix, import/render fixtures, memory/performance benchmarks and predictable unsupported-feature reporting.

A gate is complete only when its implementation compiles in the pinned PowerPC build and its host-side tests or CI fixtures pass. No console/emulator validation is part of this roadmap.
