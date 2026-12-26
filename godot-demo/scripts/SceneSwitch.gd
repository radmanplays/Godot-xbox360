extends CanvasLayer

# On-screen scene switch for the demo project. The console has no file manager,
# so every demo scene must be reachable from inside the running title. Press the
# button in the bottom-right corner, or press F1 on a keyboard, or the Y button
# on a gamepad, to load the next scene in the list.

const SCENES := ["res://scenes/Basic3D.tscn", "res://scenes/Showcase.tscn", "res://scenes/Main.tscn"]
const SHORTCUT_KEY := KEY_F1
const GAMEPAD_BUTTON := JOY_BUTTON_3

onready var button: Button = $Button

var index := 0
var shortcut_was_down := false

func _ready() -> void:
	button.connect("pressed", self, "_switch_scene")
	# The current scene is not known while children enter the tree.
	call_deferred("_sync_index")

func _sync_index() -> void:
	var path := ""
	var current := get_tree().current_scene
	if current != null:
		path = current.filename
	var found := SCENES.find(path)
	index = found if found >= 0 else 0
	_update_label()

func _update_label() -> void:
	var next_scene: String = SCENES[(index + 1) % SCENES.size()]
	button.text = "Switch scene: %s  (F1 / Y)" % next_scene.get_file().get_basename()

func _switch_scene() -> void:
	index = (index + 1) % SCENES.size()
	get_tree().change_scene(SCENES[index])

func _process(_delta: float) -> void:
	var down: bool = Input.is_key_pressed(SHORTCUT_KEY) or Input.is_joy_button_pressed(0, GAMEPAD_BUTTON)
	if down and not shortcut_was_down:
		_switch_scene()
	shortcut_was_down = down
