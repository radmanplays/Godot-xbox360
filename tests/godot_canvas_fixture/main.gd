extends Node

const FIXTURE_SIZE = Vector2(64, 64)

func _ready():
    var viewport = Viewport.new()
    viewport.name = "FixtureViewport"
    viewport.size = FIXTURE_SIZE
    viewport.usage = Viewport.USAGE_3D
    viewport.render_target_clear_mode = Viewport.CLEAR_MODE_ALWAYS
    viewport.render_target_update_mode = Viewport.UPDATE_ALWAYS
    add_child(viewport)

    _add_3d_background(viewport)
    _add_canvas_items(viewport)

    # Allow the 3D scene and CanvasItem commands to reach the render target.
    yield(get_tree(), "idle_frame")
    yield(get_tree(), "idle_frame")
    _verify_pixels(viewport)

func _add_3d_background(viewport):
    var world = Spatial.new()
    world.name = "World3D"
    viewport.add_child(world)

    var camera = Camera.new()
    camera.translation = Vector3(0, 0, 3)
    camera.current = true
    world.add_child(camera)
    camera.look_at(Vector3.ZERO, Vector3.UP)

    var mesh_instance = MeshInstance.new()
    var cube = CubeMesh.new()
    cube.size = Vector3(1.5, 1.5, 0.2)
    mesh_instance.mesh = cube
    var material = SpatialMaterial.new()
    material.flags_unshaded = true
    material.albedo_color = Color(1, 0, 0, 1)
    mesh_instance.material_override = material
    world.add_child(mesh_instance)

func _add_canvas_items(viewport):
    var canvas = Node2D.new()
    canvas.name = "CanvasItems"
    viewport.add_child(canvas)

    # Transform and modulation are inherited by the child CanvasItem.
    var transformed = Node2D.new()
    transformed.position = Vector2(8, 8)
    transformed.scale = Vector2(2, 2)
    transformed.modulate = Color(0.5, 1, 1, 1)
    canvas.add_child(transformed)
    var transformed_rect = ColorRect.new()
    transformed_rect.rect_size = Vector2(4, 4)
    transformed_rect.color = Color(1, 1, 1, 1)
    transformed.add_child(transformed_rect)

    # Control clipping must prevent the child from drawing outside its parent.
    var clip_parent = Control.new()
    clip_parent.rect_position = Vector2(20, 8)
    clip_parent.rect_size = Vector2(8, 8)
    clip_parent.rect_clip_content = true
    canvas.add_child(clip_parent)
    var clipped_rect = ColorRect.new()
    clipped_rect.rect_position = Vector2(-4, 0)
    clipped_rect.rect_size = Vector2(16, 8)
    clipped_rect.color = Color(1, 1, 0, 1)
    clip_parent.add_child(clipped_rect)

    # Explicit z ordering must win over the child insertion order.
    var lower = Node2D.new()
    lower.z_index = 1
    canvas.add_child(lower)
    var lower_rect = ColorRect.new()
    lower_rect.rect_position = Vector2(36, 8)
    lower_rect.rect_size = Vector2(12, 12)
    lower_rect.color = Color(1, 0, 0, 1)
    lower.add_child(lower_rect)
    var upper = Node2D.new()
    upper.z_index = 2
    canvas.add_child(upper)
    var upper_rect = ColorRect.new()
    upper_rect.rect_position = Vector2(40, 12)
    upper_rect.rect_size = Vector2(12, 12)
    upper_rect.color = Color(0, 0, 1, 1)
    upper.add_child(upper_rect)

    # Additive material blending is tested over a known opaque destination.
    var blend_base = ColorRect.new()
    blend_base.rect_position = Vector2(8, 32)
    blend_base.rect_size = Vector2(12, 12)
    blend_base.color = Color(0.2, 0.2, 0.2, 1)
    canvas.add_child(blend_base)
    var blend_overlay = ColorRect.new()
    blend_overlay.rect_position = Vector2(8, 32)
    blend_overlay.rect_size = Vector2(12, 12)
    blend_overlay.color = Color(0.2, 0.7, 0.1, 1)
    var additive = CanvasItemMaterial.new()
    additive.blend_mode = CanvasItemMaterial.BLEND_MODE_ADD
    blend_overlay.material = additive
    canvas.add_child(blend_overlay)

    # A 2D overlay over the 3D cube verifies mixed scene composition order.
    var overlay = ColorRect.new()
    overlay.rect_position = Vector2(28, 28)
    overlay.rect_size = Vector2(8, 8)
    overlay.color = Color(0, 1, 0, 1)
    canvas.add_child(overlay)

    var commands = load("res://draw_commands.gd").new()
    var image = Image.new()
    image.create(1, 1, false, Image.FORMAT_RGBA8)
    image.lock()
    image.set_pixel(0, 0, Color(1, 1, 1, 1))
    image.unlock()
    var texture = ImageTexture.new()
    texture.create_from_image(image, 0)
    commands.white_texture = texture
    canvas.add_child(commands)
    commands.update()

func _verify_pixels(viewport):
    var image = viewport.get_texture().get_data()
    if image == null or image.get_width() <= 0 or image.get_height() <= 0:
        push_error("CanvasItem fixture could not read back its Viewport texture.")
        get_tree().quit(1)
        return
    image.flip_y()
    image.lock()
    var failures = []

    _expect_pixel(image, 10, 10, Color(0.5, 1, 1, 1), 0.12, "transformed/modulated item", failures)
    _expect_pixel(image, 22, 12, Color(1, 1, 0, 1), 0.12, "inside clipped child", failures)
    _expect_not_pixel(image, 29, 12, Color(1, 1, 0, 1), 0.12, "outside clipped child", failures)
    _expect_pixel(image, 42, 14, Color(0, 0, 1, 1), 0.12, "z-ordered upper item", failures)
    _expect_pixel(image, 14, 51, Color(0, 1, 0, 1), 0.15, "draw_circle command", failures)
    _expect_pixel(image, 23, 51, Color(1, 1, 0, 1), 0.2, "draw_line command", failures)
    _expect_pixel(image, 4, 50, Color(1, 0, 0, 1), 0.12, "draw_rect command", failures)
    _expect_pixel(image, 33, 50, Color(0, 0, 1, 1), 0.15, "draw_colored_polygon command", failures)
    _expect_pixel(image, 43, 51, Color(1, 0, 1, 1), 0.15, "draw_texture_rect command", failures)
    _expect_pixel(image, 32, 32, Color(0, 1, 0, 1), 0.12, "2D overlay over 3D", failures)
    _expect_pixel(image, 24, 24, Color(1, 0, 0, 1), 0.2, "3D content below 2D overlay", failures)

    var blended = image.get_pixel(10, 34)
    if blended.r < 0.3 or blended.g < 0.75 or blended.b < 0.2:
        failures.append("additive blend result was not present: " + str(blended))
    image.unlock()

    if failures.empty():
        print("CanvasItem VisualServer scene fixture passed: transforms, clipping, modulation, z-order, blend, draw commands and mixed 2D/3D composition.")
        get_tree().quit(0)
    else:
        for failure in failures:
            push_error(failure)
        get_tree().quit(1)

func _expect_not_pixel(image, x, y, forbidden, tolerance, label, failures):
    var actual = image.get_pixel(x, y)
    if (abs(actual.r - forbidden.r) <= tolerance and
            abs(actual.g - forbidden.g) <= tolerance and
            abs(actual.b - forbidden.b) <= tolerance and
            abs(actual.a - forbidden.a) <= tolerance):
        failures.append(label + " unexpectedly contains clipped child color at (" + str(x) + ", " + str(y) + "): " + str(actual))

func _expect_pixel(image, x, y, expected, tolerance, label, failures):
    var actual = image.get_pixel(x, y)
    if (abs(actual.r - expected.r) > tolerance or
            abs(actual.g - expected.g) > tolerance or
            abs(actual.b - expected.b) > tolerance or
            abs(actual.a - expected.a) > tolerance):
        failures.append(label + " pixel mismatch at (" + str(x) + ", " + str(y) + "): " + str(actual))
