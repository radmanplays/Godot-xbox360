extends Spatial

onready var cube: MeshInstance = $Cube
onready var sphere: MeshInstance = $Sphere

func _process(delta: float) -> void:
    cube.rotate_y(delta * 0.55)
    cube.rotate_x(delta * 0.18)
    sphere.rotate_y(-delta * 0.25)
