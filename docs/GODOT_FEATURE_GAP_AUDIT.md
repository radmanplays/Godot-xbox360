# Godot 3.5.3 feature areas missing from the roadmap

Date: 27 December 2026. Baseline: Godot 3.5.3 `6c814135b69d4e703956bacc2073b4b179ff5a00`.

This audit lists engine areas that the roadmap and feature matrix do not cover.
The evidence is source and build-option text. It does not claim that any area
works or fails on the console.

## 1. Build-option gaps

`godot-port/platform/xbox360/detect.py` disables these modules, and no roadmap
row records the decision:

- `module_enet_enabled = False`: high-level ENet multiplayer is absent.
- `module_upnp_enabled = False`: UPnP port mapping is absent.
- `module_gdnative_enabled = False`: GDNative/NativeScript cannot load native
  libraries. This agrees with the blocked dynamic-library row, but that row does
  not name GDNative.
- `module_webm_enabled = False`: `VideoStreamWebM` and `VideoPlayer` have no
  decoder. `builtin_libtheora`, `builtin_libvpx` and `builtin_libvorbis` stay
  enabled, but no roadmap row covers video playback.
- `module_mobile_vr_enabled = False`: mobile VR is absent. The blocked external
  XR row covers the general case.

These options are enabled with no roadmap validation:

- `builtin_libpng`, `builtin_libwebp`: runtime `Image` loaders.
- `builtin_libogg`, `builtin_libvorbis`, `builtin_opus`: audio stream decoders.
- `builtin_bullet`: 2D/3D physics server.
- `builtin_pcre2`, `module_regex_enabled`: regular expressions.
- `module_mbedtls_enabled`: TLS and crypto primitives.

## 2. Engine services with no roadmap row

- Audio buses and effects: `AudioServer` bus layout, `AudioEffect*`,
  `AudioEffectCapture` and `AudioStreamMicrophone`. Only the output driver is
  ported. Capture needs an xsdk audio input path.
- High-level networking: `HTTPClient`, `HTTPRequest`, `WebSocketClient/Server`,
  `StreamPeerTCP/UDP` and `PacketPeerUDP`. The roadmap covers the POSIX socket
  layer only. It does not test these classes or TLS through `HTTPClient`.
- `Crypto`, `Hashing` and `StreamPeerTLS` on top of the enabled Mbed TLS module.
- Runtime resource loading (`Image.load`, `ResourceLoader.load` from the PCK)
  and PCK encryption. The export roadmap creates an unencrypted PCK only.
- Thread primitives beyond pool sizing: `Thread`, `Mutex`, `Semaphore` and
  `ThreadPool` waiting on the six xsdk hardware threads.
- Localisation (`TranslationServer`), input-map storage and settings
  persistence. These are engine core, but no row shows them on the console.

## 3. Areas that need no platform work

Physics 2D/3D, animation and `AnimationTree`, navigation, the scene tree, GUI
containers, GDScript/VisualScript and the performance monitors are engine core.
They depend on the OS, file, thread and rendering services that the roadmap
already tracks. The roadmap should state that they are out of scope because
they need no platform code, not leave them unmentioned.

## 4. Gaps that are already tracked

Shadow maps, GI/reflection probes, sky radiance maps, full PBR, per-fragment
shading, custom shaders, lightmaps, intersecting transparency, automatic LOD,
advanced viewport flags, external XR and GPU profiling already have roadmap
items or feature rows.

## Recommendation

Add roadmap rows for the disabled modules (ENet, UPnP, GDNative, WebM, mobile
VR), audio buses/effects/capture, high-level networking and TLS classes, runtime
image and audio-stream loading, PCK encryption and thread primitives. Mark
physics, animation, navigation and GUI as out of scope for platform work with
one sentence each. Keep every new row at NOT STARTED or BLOCKED with a named
reason until source and host tests exist.
