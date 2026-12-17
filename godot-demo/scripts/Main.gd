extends Control

var accepted := 0
var backed_out := 0

func _ready() -> void:
    _refresh_status()

func _process(_delta: float) -> void:
    if Input.is_action_just_pressed("ui_accept"):
        accepted += 1
        _refresh_status()
    if Input.is_action_just_pressed("ui_cancel"):
        backed_out += 1
        _refresh_status()

func _refresh_status() -> void:
    $Status.text = "Desktop input reference — A/Space: %d   B/Escape: %d\nSee Basic3D.tscn for the CPU 3D renderer smoke scene." % [accepted, backed_out]
