extends CanvasLayer

# On-screen scene switch for desktop/demo scenes. The hardware Basic3D scene
# uses SceneSwitchController.gd instead, because this Button is a CanvasItem
# and the current Xenos backend rejects frames containing visible CanvasItems.
const SCENES := ["res://scenes/Basic3D.tscn", "res://scenes/Showcase.tscn", "res://scenes/Main.tscn"]
const SHORTCUT_KEY := KEY_F1
const GAMEPAD_BUTTON := JOY_XBOX_Y

onready var button: Button = $Button

var index := 0

func _ready() -> void:
    set_process_input(true)
    button.connect("pressed", self, "_switch_scene")
    call_deferred("_sync_index")

func _sync_index() -> void:
    var current := get_tree().current_scene
    var path := current.filename if current != null else ""
    var found := SCENES.find(path)
    index = found if found >= 0 else 0
    _update_label()

func _update_label() -> void:
    var next_scene: String = SCENES[(index + 1) % SCENES.size()]
    button.text = "Switch scene: %s  (F1 / Y)" % next_scene.get_file().get_basename()

func _input(event: InputEvent) -> void:
    if event is InputEventJoypadButton:
        if event.device == 0 and event.button_index == GAMEPAD_BUTTON and event.pressed:
            _switch_scene()
    elif event is InputEventKey:
        if event.scancode == SHORTCUT_KEY and event.pressed and not event.echo:
            _switch_scene()

func _switch_scene() -> void:
    index = (index + 1) % SCENES.size()
    var error := get_tree().change_scene(SCENES[index])
    if error != OK:
        index = (index + SCENES.size() - 1) % SCENES.size()
        push_error("Could not switch to scene: " + SCENES[(index + 1) % SCENES.size()])
