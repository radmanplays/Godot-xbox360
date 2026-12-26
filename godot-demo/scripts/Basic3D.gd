extends Spatial

onready var cube: MeshInstance = $Cube
onready var sphere: MeshInstance = $Sphere
onready var fps_label: Label = $Hud/Fps

var hud_timer := 0.0
var worst_frame_ms := 0.0

func _process(delta: float) -> void:
	cube.rotate_y(delta * 0.55)
	cube.rotate_x(delta * 0.18)
	sphere.rotate_y(-delta * 0.25)

	# Frame time is printed in the top-left corner so a console run can show
	# the real frame cost without a debugger attached.
	worst_frame_ms = max(worst_frame_ms, delta * 1000.0)
	hud_timer += delta
	if hud_timer >= 0.5:
		hud_timer = 0.0
		fps_label.text = "FPS: %d  frame: %d ms  worst: %d ms" % [
			Engine.get_frames_per_second(), int(round(delta * 1000.0)), int(round(worst_frame_ms))
		]
		worst_frame_ms = 0.0
