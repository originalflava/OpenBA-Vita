"""tools/ext_icons/vitaround7.py -- the white pictograms of the PS Vita's Round 7 rows (programmer art, our own).

Same conventions as vitaspeed.py: twelve rows of twelve, '#' = white, 'k' = the dark accent, '.' = the tier colour.
"""

WHITE = (255, 255, 255, 255)
DARK = (42, 42, 42, 255)

ROWS = {
    # A house and its soft shade on the ground.
    "grounded_light": ("A", [
        "............",
        "....##......",
        "...####.....",
        "..######....",
        ".########...",
        "..######....",
        "..##kk##....",
        "..##kk##kk..",
        "..##kk##kkk.",
        "kkkkkkkkkkkk",
        ".kkkkkkkkkk.",
        "............",
    ]),
    # Two arrows forward.
    "fast_shaders": ("A", [
        "............",
        "#.....#.....",
        "##....##....",
        "###...###...",
        "####..####..",
        "#####.#####.",
        "#####.#####.",
        "####..####..",
        "###...###...",
        "##....##....",
        "#.....#.....",
        "............",
    ]),
    # A picture and an arrow straight out of it.
    "direct_textures": ("A", [
        "#######.....",
        "#kkkkk#.....",
        "#k##kk#..#..",
        "#k##kk#..##.",
        "#kkkkk######",
        "#kkkkk######",
        "#kk#kk#..##.",
        "#k###k#..#..",
        "#kkkkk#.....",
        "#######.....",
        "............",
        "............",
    ]),
    # Two pages alike, one behind the other.
    "draw_cache": ("A", [
        "########....",
        "#......#....",
        "#..#########",
        "#..#kkkkkkk#",
        "#..#k#####k#",
        "#..#kkkkkkk#",
        "#..#k#####k#",
        "####kkkkkkk#",
        "...#k#####k#",
        "...#kkkkkkk#",
        "...#########",
        "............",
    ]),
    # A memory chip.
    "spare_memory": ("A", [
        "............",
        ".#.#.#.#.#..",
        ".#.#.#.#.#..",
        "############",
        "#kkkkkkkkkk#",
        "#k##kkkk##k#",
        "#k##kkkk##k#",
        "#kkkkkkkkkk#",
        "############",
        ".#.#.#.#.#..",
        ".#.#.#.#.#..",
        "............",
    ]),
    # Four cores, one of them taken.
    "thread_cores": ("A", [
        "#####..#####",
        "#kkk#..#...#",
        "#kkk#..#...#",
        "#kkk#..#...#",
        "#####..#####",
        "............",
        "............",
        "#####..#####",
        "#...#..#...#",
        "#...#..#...#",
        "#...#..#...#",
        "#####..#####",
    ]),
    # Stairs, and the smooth line over them.
    "scene_msaa": ("A", [
        "..........##",
        ".........##.",
        "........##.k",
        ".......##.kk",
        "......##.kkk",
        ".....##.kkkk",
        "....##.kkkkk",
        "...##.kkkkkk",
        "..##.kkkkkkk",
        ".##.kkkkkkkk",
        "##.kkkkkkkkk",
        "#.kkkkkkkkkk",
    ]),
    # A house stepping to a road.
    "place_snap": ("A", [
        "....#.......",
        "...###......",
        "..#####.....",
        ".#######....",
        "..##k##..#..",
        "..##k##.###.",
        ".........#..",
        ".........#..",
        "############",
        "kk.kk.kk.kk.",
        "############",
        "............",
    ]),
    # A bell.
    "alert_cycle": ("A", [
        ".....##.....",
        "....####....",
        "...######...",
        "..########..",
        "..###kk###..",
        "..###kk###..",
        "..###kk###..",
        "..########..",
        ".####kk####.",
        "############",
        "............",
        ".....##.....",
    ]),
    # A sign under a pointer.
    "inspect_badge": ("A", [
        ".....##.....",
        ".....##.....",
        "...######...",
        "....####....",
        ".....##.....",
        "............",
        "############",
        "#kkkkkkkkkk#",
        "#k##.####kk#",
        "#kkkkkkkkkk#",
        "############",
        "............",
    ]),
    # A panel at the side of the screen.
    "panel_dock": ("A", [
        "############",
        "#......#kkk#",
        "#......#k#k#",
        "#..#...#kkk#",
        "#.###..#k#k#",
        "#.###..#kkk#",
        "#.###..#k#k#",
        "#......#kkk#",
        "############",
        "....####....",
        "..########..",
        "............",
    ]),
    # A hammer and a plus.
    "auto_builders": ("C", [
        ".######.....",
        ".#######....",
        ".######.....",
        "...##.......",
        "...##.......",
        "...##...#...",
        "...##...#...",
        "...##.#####.",
        "...##...#...",
        "...##...#...",
        "...##.......",
        "............",
    ]),
}


def _draw(rows):
    assert len(rows) == 12 and all(len(r) == 12 for r in rows), rows

    def draw(px):
        for j, row in enumerate(rows):
            for i, ch in enumerate(row):
                if ch == "#":
                    px[2 + i, 2 + j] = WHITE
                elif ch == "k":
                    px[2 + i, 2 + j] = DARK

    return draw


ICONS = {name: (tier, _draw(rows)) for name, (tier, rows) in ROWS.items()}
