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


ICONS = {
    "upload_swap": ("A", draw_upload_swap),
    "clean_list": ("A", draw_clean_list),
    "scene_scale": ("A", draw_scene_scale),
    "gamepad": ("A", draw_gamepad),
    "water_cull": ("A", draw_water_cull),
    "touch_pan": ("A", draw_touch_pan),
}
