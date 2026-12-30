extends Spatial

onready var cube: MeshInstance = $Cube
onready var sphere: MeshInstance = $Sphere

var sample_elapsed := 0.0
var sample_frames := 0
var worst_frame_ms := 0.0

func _process(delta: float) -> void:
    cube.rotate_y(delta * 0.55)
    cube.rotate_x(delta * 0.18)
    sphere.rotate_y(-delta * 0.25)

    # Keep performance reporting off-screen. A visible Label is a CanvasItem
    # and rejects the current whole-frame Xenos path, forcing CPU presentation.
    sample_elapsed += delta
    sample_frames += 1
    worst_frame_ms = max(worst_frame_ms, delta * 1000.0)
    if sample_elapsed >= 1.0:
        var average_fps := float(sample_frames) / sample_elapsed
        var average_frame_ms := sample_elapsed * 1000.0 / float(sample_frames)
        print("XBOX360 PERF: fps=%.2f avg_frame_ms=%.2f worst_frame_ms=%.2f" % [
            average_fps, average_frame_ms, worst_frame_ms
        ])
        sample_elapsed = 0.0
        sample_frames = 0
        worst_frame_ms = 0.0
