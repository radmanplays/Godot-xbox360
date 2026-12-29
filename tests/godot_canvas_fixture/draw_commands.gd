extends Node2D

var white_texture = null

func _draw():
    draw_rect(Rect2(2, 48, 6, 6), Color(1, 0, 0, 1), true)
    draw_circle(Vector2(14, 51), 3, Color(0, 1, 0, 1))
    draw_line(Vector2(20, 48), Vector2(26, 54), Color(1, 1, 0, 1), 2.0)
    var triangle = PoolVector2Array([
        Vector2(30, 48), Vector2(36, 48), Vector2(33, 54)
    ])
    draw_colored_polygon(triangle, Color(0, 0, 1, 1))
    if white_texture != null:
        draw_texture_rect(white_texture, Rect2(40, 48, 6, 6), false, Color(1, 0, 1, 1))
