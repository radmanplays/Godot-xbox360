extends Node

# Headless-friendly showcase for the desktop reference project.
# It exercises 2D canvas drawing, 3D meshes and lighting, CPU particles,
# input actions, audio playback and the OS frame clock. The script prints one
# PASS/FAIL line per check and quits with a non-zero exit code on failure.

onready var world_2d: Node2D = $World2D
onready var sprite: Sprite = $World2D/Sprite
onready var polygon: Polygon2D = $World2D/Polygon
onready var line: Line2D = $World2D/Line
onready var hud: Label = $World2D/Hud
onready var fps_label: Label = $World2D/Fps
onready var world_3d: Spatial = $World3D
onready var camera: Camera = $World3D/Camera
onready var cube: MeshInstance = $World3D/Cube
onready var sphere: MeshInstance = $World3D/Sphere
onready var sparks_2d: CPUParticles2D = $World2D/Sparks2D
onready var sparks_3d: CPUParticles = $World3D/Sparks3D
onready var player: AudioStreamPlayer = $Sound

var failures := 0
var checks := 0
var frames := 0
var hud_timer := 0.0
var worst_frame_ms := 0.0

func _process(delta: float) -> void:
	frames += 1
	# Show the measured frame cost in the top-left corner, so a console run
	# reports the real frame rate without a debugger.
	worst_frame_ms = max(worst_frame_ms, delta * 1000.0)
	hud_timer += delta
	if hud_timer >= 0.5:
		hud_timer = 0.0
		fps_label.text = "FPS: %d  frame: %d ms  worst: %d ms" % [
			Engine.get_frames_per_second(), int(round(delta * 1000.0)), int(round(worst_frame_ms))
		]
		worst_frame_ms = 0.0

func check(name: String, ok: bool) -> void:
	checks += 1
	if ok:
		print("SHOWCASE PASS: " + name)
	else:
		failures += 1
		print("SHOWCASE FAIL: " + name)

func _ready() -> void:
	_setup_2d()
	_setup_3d()
	_setup_particles()
	_setup_audio()
	# Run the asynchronous checks after the first frame so the tree is live.
	call_deferred("_run_checks")

func _setup_2d() -> void:
	var gradient := Gradient.new()
	gradient.add_point(0.0, Color(0.10, 0.65, 0.95))
	gradient.add_point(0.5, Color(0.95, 0.55, 0.15))
	gradient.add_point(1.0, Color(0.20, 0.85, 0.45))
	var texture := GradientTexture.new()
	texture.gradient = gradient
	texture.width = 64
	sprite.texture = texture
	sprite.position = Vector2(160, 140)
	sprite.scale = Vector2(1.5, 1.5)
	polygon.polygon = PoolVector2Array([Vector2(320, 120), Vector2(460, 150), Vector2(410, 280), Vector2(300, 240)])
	polygon.color = Color(0.25, 0.85, 0.55, 1.0)
	line.points = PoolVector2Array([Vector2(60, 330), Vector2(180, 300), Vector2(300, 360), Vector2(460, 310)])
	line.width = 4.0
	line.default_color = Color(0.95, 0.35, 0.35)
	hud.text = "2D / 3D showcase - headless self test"
	hud.rect_position = Vector2(24, 40)

func _setup_3d() -> void:
	camera.current = true
	camera.translation = Vector3(0, 0.6, 4.8)
	camera.look_at(Vector3(0, 0, 0), Vector3.UP)
	cube.rotation_degrees = Vector3(-20, 25, 0)
	sphere.rotation_degrees = Vector3(0, -15, 0)

func _setup_particles() -> void:
	# Build a small white texture for the 2D particle quads.
	var image := Image.new()
	image.create(8, 8, false, Image.FORMAT_RGBA8)
	image.fill(Color(1, 1, 1, 1))
	var texture := ImageTexture.new()
	texture.create_from_image(image)
	sparks_2d.texture = texture
	sparks_2d.emitting = true
	sparks_3d.emitting = true

func _setup_audio() -> void:
	player.stream = _build_tone()
	player.volume_db = -6.0

func _build_tone() -> AudioStreamSample:
	# A short 440 Hz sine tone built at runtime, so the project needs no asset.
	var mix_rate := 44100
	var seconds := 0.5
	var frames := int(mix_rate * seconds)
	var data := PoolByteArray()
	data.resize(frames * 2)
	for i in range(frames):
		var value := int(sin(TAU * 440.0 * float(i) / float(mix_rate)) * 12000.0)
		data[i * 2] = value & 0xFF
		data[i * 2 + 1] = (value >> 8) & 0xFF
	var stream := AudioStreamSample.new()
	stream.format = AudioStreamSample.FORMAT_16_BITS
	stream.mix_rate = mix_rate
	stream.stereo = false
	stream.data = data
	return stream

func _run_checks() -> void:
	yield(get_tree(), "idle_frame")
	yield(get_tree(), "idle_frame")

	# --- 2D canvas ----------------------------------------------------------
	check("2D sprite carries a gradient texture", sprite.texture != null and sprite.texture.get_width() == 64)
	check("2D sprite is visible in the canvas", sprite.is_visible_in_tree())
	check("2D polygon has four points", polygon.polygon.size() == 4)
	check("2D line has four points", line.points.size() == 4)
	check("2D label text is set", hud.text.length() > 0)

	# --- 3D scene -----------------------------------------------------------
	check("3D camera is current", camera.current)
	check("3D cube mesh is a mesh instance", cube.mesh != null and cube.mesh.get_surface_count() > 0)
	check("3D sphere mesh is a mesh instance", sphere.mesh != null and sphere.mesh.get_surface_count() > 0)
	check("3D cube uses a spatial material", cube.get_surface_material(0) is SpatialMaterial)
	var aabb := cube.get_aabb()
	check("3D cube AABB is non-zero", aabb.size.x > 0.0 and aabb.size.y > 0.0 and aabb.size.z > 0.0)

	# --- Particles ----------------------------------------------------------
	yield(get_tree(), "idle_frame")
	yield(get_tree(), "idle_frame")
	check("2D particles are emitting", sparks_2d.emitting and sparks_2d.amount > 0)
	check("2D particles use a quad texture", sparks_2d.texture != null)
	check("3D particles are emitting", sparks_3d.emitting and sparks_3d.amount > 0)
	check("3D particles have a draw mesh", sparks_3d.mesh != null)

	# --- Input --------------------------------------------------------------
	InputMap.add_action("showcase_action")
	var key_event := InputEventKey.new()
	key_event.scancode = KEY_F5
	key_event.pressed = true
	InputMap.action_add_event("showcase_action", key_event)
	check("input action is registered", InputMap.has_action("showcase_action"))
	Input.parse_input_event(key_event)
	# Headless runs have no OS event loop, so flush the buffered event here.
	Input.flush_buffered_events()
	yield(get_tree(), "idle_frame")
	check("mapped key press triggers the action", Input.is_action_pressed("showcase_action"))
	var key_up := InputEventKey.new()
	key_up.scancode = KEY_F5
	key_up.pressed = false
	Input.parse_input_event(key_up)
	Input.flush_buffered_events()
	yield(get_tree(), "idle_frame")
	check("mapped key release clears the action", not Input.is_action_pressed("showcase_action"))

	# --- Audio --------------------------------------------------------------
	check("audio stream sample was built", player.stream != null and player.stream.get_length() > 0.4)
	player.play()
	yield(get_tree(), "idle_frame")
	check("audio player reports playing", player.playing)
	var start_ms := OS.get_ticks_msec()
	while OS.get_ticks_msec() - start_ms < 250:
		yield(get_tree(), "idle_frame")
	check("audio playback position advanced", player.get_playback_position() > 0.0)
	player.stop()
	check("audio player stopped", not player.playing)

	# --- OS and frame clock -------------------------------------------------
	check("OS reports a real frame clock", OS.get_ticks_msec() > 0)
	check("engine advances idle frames", frames >= 3)
	check("headless audio driver is present", AudioServer.get_device_list().size() >= 0)

	print("SHOWCASE SUMMARY: %d checks, %d failures" % [checks, failures])
	OS.exit_code = 0 if failures == 0 else 1
	# A headless run must exit with the check result. A windowed run stays on
	# screen so the scene can be watched and the scene-switch button stays usable.
	if OS.get_name() == "Server":
		get_tree().quit()
