"""tools/ext_icons/vitaspeed.py -- the white pictograms of ext.water_cull, ext.upload_swap, ext.clean_list, ext.touch_pan, ext.scene_scale and ext.gamepad (programmer art, our own).

Same conventions as water.py: draw(px) paints the 12 x 12 interior (x, y in [2, 13]) of a 16 x 16 tile.
'#' = white, 'k' = the dark accent, '.' = leave the tier colour showing.
"""

WHITE = (255, 255, 255, 255)
DARK = (42, 42, 42, 255)


def _paint(px, rows):
    assert len(rows) == 12 and all(len(r) == 12 for r in rows), rows
    for j, row in enumerate(rows):
        for i, ch in enumerate(row):
            if ch == "#":
                px[2 + i, 2 + j] = WHITE
            elif ch == "k":
                px[2 + i, 2 + j] = DARK


def draw_water_cull(px):
    """Waves with a stroke through them."""
    _paint(px, [
        "..........##",
        ".........##.",
        ".##...###k..",
        "#..#.##k..#.",
        "....##k#....",
        ".##.#k...##.",
        "#..##..##..#",
        "..##k##.....",
        ".##k...##...",
        "##k.#.#..#.#",
        "#....#....#.",
        "............",
    ])


def draw_touch_pan(px):
    """A fingertip between two arrows."""
    _paint(px, [
        "............",
        ".....##.....",
        "..#..##..#..",
        ".##..##..##.",
        "###..##..###",
        ".##..####.#.",
        "..#..#####..",
        "..##.#####..",
        "...#######..",
        "....######..",
        "....#####...",
        "............",
    ])


def draw_scene_scale(px):
    """A small picture stretched to a large one."""
    _paint(px, [
        "############",
        "#..........#",
        "#..........#",
        "#......##..#",
        "#.......#..#",
        "#.....#.#..#",
        "#....#.....#",
        "######.....#",
        "#kkkk#.....#",
        "#kkkk#.....#",
        "#kkkk#.....#",
        "############",
    ])


def draw_gamepad(px):
    """A pad: a cross on the left, buttons on the right."""
    _paint(px, [
        "............",
        "............",
        ".##......##.",
        "############",
        "##k#####k###",
        "#kkk###k#k##",
        "##k#####k###",
        "############",
        "####....####",
        "###......###",
        ".#........#.",
        "............",
    ])


def draw_upload_swap(px):
    """Two pictures changing places."""
    _paint(px, [
        "......#.....",
        "......##....",
        "...######...",
        "...#..##....",
        "......#.....",
        "#####..#####",
        "#kkk#..#...#",
        "#kkk#..#...#",
        "#####..#####",
        "...#........",
        "..#######...",
        "...#........",
    ])


def draw_clean_list(px):
    """A list with one line ticked."""
    _paint(px, [
        "............",
        "##.########.",
        "............",
        "##.########.",
        "............",
        "##.#####...#",
        "..........##",
        "##.###...##.",
        ".....#..##..",
        "##.#.####...",
        "......##....",
        "............",
    ])


def draw_once_a_frame(px):
    """Several steps, one window."""
    _paint(px, [
        "............",
        "##..##..##..",
        "##..##..##..",
        "............",
        ".....#......",
        ".....#......",
        "...#####....",
        "....###.....",
        ".....#......",
        "############",
        "#kkkkkkkkkk#",
        "############",
    ])


def draw_place_marks(px):
    """Corner brackets around a tile with a door arrow."""
    _paint(px, [
        "###......###",
        "#..........#",
        "#..######..#",
        "...#kkkk#...",
        "...#kkkk#...",
        "...#kkkk#...",
        "...##..##...",
        ".....##.....",
        "#...####...#",
        "#....##....#",
        "###......###",
        "............",
    ])


def draw_light_terrain(px):
    """Flat ground beside a cliff."""
    _paint(px, [
        "............",
        "............",
        "........####",
        "........#k##",
        ".......##k##",
        ".......#kk##",
        "......##k###",
        "########k###",
        "############",
        "............",
        "##.##.##.##.",
        "............",
    ])


def draw_half_shaders(px):
    """A half: one over two."""
    _paint(px, [
        "..#.......#.",
        ".##......#..",
        "..#.....#...",
        "..#....#....",
        "..#...#.....",
        ".###.#......",
        "....#.###...",
        "...#.#...#..",
        "..#......#..",
        ".#......#...",
        "#......#....",
        "......#####.",
    ])


def draw_simple_water(px):
    """One wave over a shore."""
    _paint(px, [
        "............",
        "............",
        "..##....##..",
        ".#..#..#..#.",
        "#....##....#",
        "............",
        "............",
        "k..........k",
        "kk........kk",
        "kkkk....kkkk",
        "kkkkkkkkkkkk",
        "............",
    ])


def draw_color_boost(px):
    """A sun, half dark."""
    _paint(px, [
        ".....##.....",
        ".#...##...#.",
        "..#......#..",
        "....####....",
        "...###kk#...",
        "##.###kk#.##",
        "##.###kk#.##",
        "...###kk#...",
        "....####....",
        "..#......#..",
        ".#...##...#.",
        ".....##.....",
    ])


def draw_terrain_lod(px):
    """A fine grid beside a coarse one."""
    _paint(px, [
        "############",
        "#.#.#.#....#",
        "#######....#",
        "#.#.#.#....#",
        "#######....#",
        "#.#.#.#....#",
        "############",
        "#.....#....#",
        "#.....#....#",
        "#.....#....#",
        "#.....#....#",
        "############",
    ])


ICONS = {
    "once_a_frame": ("A", draw_once_a_frame),
    "place_marks": ("A", draw_place_marks),
    "light_terrain": ("A", draw_light_terrain),
    "half_shaders": ("A", draw_half_shaders),
    "simple_water": ("A", draw_simple_water),
    "color_boost": ("A", draw_color_boost),
    "terrain_lod": ("A", draw_terrain_lod),
    "upload_swap": ("A", draw_upload_swap),
    "clean_list": ("A", draw_clean_list),
    "scene_scale": ("A", draw_scene_scale),
    "gamepad": ("A", draw_gamepad),
    "water_cull": ("A", draw_water_cull),
    "touch_pan": ("A", draw_touch_pan),
}


def pad_tab_glyph():
    """The Options dialog's "Vita buttons" tab: a pad, 16 x 16 white like the game's own tab icons."""
    from PIL import Image
    rows = [
        "..###......###..",
        ".##############.",
        "################",
        "###.#######.####",
        "##...#####...###",
        "###.#######.####",
        "################",
        "################",
        "#####......#####",
        "####........####",
        "###..........###",
        ".#............#.",
    ]
    img = Image.new("RGBA", (16, 16), (255, 255, 255, 0))
    px = img.load()
    for j, row in enumerate(rows):
        for i, ch in enumerate(row):
            if ch == "#":
                px[i, 2 + j] = WHITE
    return img


GLYPHS = {
    "pad_tab": pad_tab_glyph,
}
