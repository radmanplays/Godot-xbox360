extends Node

# Controller-only scene navigation for the hardware performance scene.
# This node intentionally has no CanvasItem children: the early Xenos backend
# rejects a complete GPU frame as soon as it sees a visible CanvasItem.
const SCENES := ["res://scenes/Basic3D.tscn", "res://scenes/Showcase.tscn", "res://scenes/Main.tscn"]
const SHORTCUT_KEY := KEY_F1
const GAMEPAD_BUTTON := JOY_XBOX_Y

var index := 0

func _ready() -> void:
    set_process_input(true)
    call_deferred("_sync_index")

func _sync_index() -> void:
    var current := get_tree().current_scene
    var path := current.filename if current != null else ""
    var found := SCENES.find(path)
    index = found if found >= 0 else 0

func _input(event: InputEvent) -> void:
    if event is InputEventJoypadButton:
        if event.device == 0 and event.button_index == GAMEPAD_BUTTON and event.pressed:
            _switch_scene()
    elif event is InputEventKey:
        if event.scancode == SHORTCUT_KEY and event.pressed and not event.echo:
            _switch_scene()

func _switch_scene() -> void:
    var next_index := (index + 1) % SCENES.size()
    var next_scene: String = SCENES[next_index]
    var error := get_tree().change_scene(next_scene)
    if error == OK:
        index = next_index
    else:
        push_error("Could not switch to scene: " + next_scene)
