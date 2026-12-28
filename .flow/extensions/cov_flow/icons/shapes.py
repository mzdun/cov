# Copyright (c) 2024 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

"""Draws the shield, which all the icons are based on."""

from math import floor
from typing import List, Optional, Union

number = Union[int, float]


def drop(n: number) -> number:
    i = floor(n)
    i100000 = floor(n * 10000)
    if i * 10000 == i100000:
        return i
    return i100000 / 10000


class pt:
    def __init__(self, x: number, y: number):
        self.x = drop(x)
        self.y = drop(y)

    def __str__(self):
        return f"{self.x},{self.y}"

    def __add__(self, other):
        return pt(self.x + other.x, self.y + other.y)

    def __iadd__(self, other):
        self.x += other.x
        self.y += other.y
        return self

    def __sub__(self, other):
        return pt(self.x - other.x, self.y - other.y)

    def __isub__(self, other):
        self.x -= other.x
        self.y -= other.y
        return self


class style:
    def __init__(self, type: str, value: str, **kwargs):
        self.type = type
        self.value = value
        self.kwargs = kwargs

    def __str__(self):
        result = [
            f'{self.type}="{self.value}"',
            *(f'{self.type}-{kwarg}="{self.kwargs[kwarg]}"' for kwarg in self.kwargs),
        ]
        return " ".join(result)


def glyph_stroke(color: str):
    return style("stroke", color, width="2.5")


class path:
    def __init__(self):
        self.pos = pt(0, 0)
        self.code = []

    def __str__(self):
        return " ".join(self.code)

    def M(self, p: pt):
        self.code.append(f"M{p}")
        self.pos = p

    def m(self, p: pt):
        self.code.append(f"M{self.pos + p}")
        self.pos += p

    def l(self, p: pt):
        self.code.append(f"L{self.pos + p}")
        self.pos += p

    def a(
        self,
        p: pt,
        r: Union[pt, number],
        x_rot: number = 0,
        large_arc: bool = False,
        sweep: bool = False,
    ):
        radius = r if isinstance(r, pt) else pt(r, r)
        large_arc_s = "1" if large_arc else "0"
        sweep_s = "1" if sweep else "0"
        self.code.append(f"A{radius} {x_rot} {large_arc_s} {sweep_s} {self.pos + p}")
        self.pos += p

    def c(self, dst: pt, c1: pt, c2: pt):
        self.code.append(f"C{self.pos + c1} {dst - c2} {dst}")
        self.pos = dst

    def v(self, l):
        self.pos.y += l
        self.code.append(f"V{self.pos.y}")

    def h(self, l):
        self.pos.x += l
        self.code.append(f"H{self.pos.x}")

    def z(self):
        self.code.append("z")


class svg_path:
    def __init__(self, d: path, *args: List[style]):
        self.d = d
        self.args = args

    def __str__(self):
        args = "".join(f" {arg}" for arg in self.args)
        return f'<path{args} d="{self.d}"/>'


class svg_group:
    def __init__(self, translate: pt, mask: Optional["svg_mask"] = None):
        self.translate = translate
        self.mask = mask
        self.paths: List[svg_path] = []

    def __str__(self):
        paths = "".join(f"{p}\n" for p in self.paths)
        mask = f' mask="url(#{self.mask.id})"' if self.mask else ""
        definition = f"{self.mask}\n" if self.mask else ""
        return f'<g transform="translate({self.translate})"{mask}>\n{definition}{paths}</g>'


class svg_mask:
    def __init__(self, id, *args: Union[svg_path, svg_group, str]):
        self.children = args
        self.id = id

    def __str__(self):
        # <rect width="{self.size}" height="{self.size}" stroke="blue" />
        children = "".join(f"{node}\n" for node in self.children)
        return f"""<mask id="{self.id}">
{children}</mask>"""


class svg_root:
    def __init__(
        self, size, *args: Union[svg_path, svg_group, svg_mask, str], **kwargs
    ):
        self.children = args
        self.size = size
        self.px_size = kwargs.get("px_size", 256)

    def __str__(self):
        # <rect width="{self.size}" height="{self.size}" stroke="blue" />
        children = "".join(f"{node}\n" for node in self.children)
        return f"""<svg xmlns='http://www.w3.org/2000/svg'
    width='{self.px_size}px' height='{self.px_size}px' viewBox='0 0 {self.size} {self.size}' version='1.1'
    fill="none">
{children}</svg>"""


ICON_WIDTH = 18
ICON_HEIGHT = 24

TOP = 3
BOTTOM = 14

CONTROL_H = 5
CONTROL_V = BOTTOM * 8 / 14


def shield_calc():
    width = ICON_WIDTH
    height = ICON_HEIGHT
    mid = 24 - (TOP + BOTTOM)
    return (width, height, ICON_HEIGHT * TOP / 24, ICON_HEIGHT * mid / 24)


def trace_right_side(p: path):
    width, height, top, mid = shield_calc()

    p.c(pt(width / 2, top), pt(0, 0), pt(CONTROL_H, 0))
    p.v(mid)
    p.c(pt(0, height), pt(0, CONTROL_V), pt(0, 0))


def trace_shadow() -> path:
    p = path()
    p.M(pt(0, 0))
    trace_right_side(p)
    p.z()
    return p


def trace_shield() -> path:
    width, _, top, mid = shield_calc()

    p = path()
    p.M(pt(-width / 2, top))
    p.c(pt(0, 0), pt(CONTROL_H, 0), pt(0, 0))
    trace_right_side(p)
    p.c(pt(-width / 2, top + mid), pt(0, 0), pt(0, -CONTROL_V))
    p.z()
    return p


def trace_fail() -> path:
    height = shield_calc()[1]
    p = path()
    p.pos = pt(0, height * 21 / 48)

    length = 8

    p.m(pt(-length / 2, -length / 2))
    p.l(pt(length, length))
    p.m(pt(0, -length))
    p.l(pt(-length, length))
    return p


def trace_mark() -> path:
    height = shield_calc()[1]
    p = path()
    p.pos = pt(0, height * 21 / 48)

    left = 3
    right = 6

    height = max(left, right)

    p.m(pt((left + right) / -2, height / 2 - left))
    p.l(pt(left, left))
    p.l(pt(right, -right))
    return p


class puzzle_side:
    def __init__(self, width: number):
        self.width = width

        init_stub = 1
        init_edge = 4
        init_radius = 3

        scale = width / (2 * (init_edge + init_radius))

        self.stub = init_stub * scale
        self.edge = init_edge * scale
        self.radius = init_radius * scale

    def draw(self, p: path, horiz: bool, innie: bool, returning: bool, last=False):
        sign = -1 if returning else 1
        stub_sign = -sign if (innie ^ horiz) else sign
        main = p.h if horiz else p.v
        across = p.v if horiz else p.h

        reach = sign * 2 * self.radius
        endpoint = pt(reach, 0) if horiz else pt(0, reach)

        main(sign * self.edge)
        across(stub_sign * self.stub)
        # main(reach)
        p.a(endpoint, self.radius, sweep=not innie)
        across(-stub_sign * self.stub)
        if not last:
            main(sign * self.edge)


def trace_puzzle() -> path:
    width, _, top, mid = shield_calc()
    puzzle_width = width / 2

    side = puzzle_side(puzzle_width)

    p = path()
    p.M(pt(-puzzle_width / 2, top + mid - puzzle_width / 3))

    side.draw(p, horiz=True, innie=False, returning=False)
    side.draw(p, horiz=False, innie=True, returning=False)
    side.draw(p, horiz=True, innie=False, returning=True)
    side.draw(p, horiz=False, innie=True, returning=True, last=True)

    p.z()
    return p


SHIELD_COLOR = "#b9e7fc"
SYMBOL_COLOR = "#1f88e5"


def _shield_icon(symbol: svg_path) -> svg_root:
    """
    Draws the shield with a symbol on it. The mask hides the outer half of the
    outline. It is set on the entire group, as librsvg used by ImageMagick on
    Windows draws the outline half-transparent, when it is the only one masked.
    """

    shield = trace_shield()
    mask = svg_mask(
        "mask",
        f'<rect width="{ICON_HEIGHT}" height="{ICON_HEIGHT}" x="{drop(-ICON_HEIGHT / 2)}" fill="#000"/>',
        svg_path(shield, style("fill", "#fff")),
    )
    result = svg_group(pt(ICON_HEIGHT / 2, 0), mask)
    result.paths = [
        svg_path(shield, style("fill", SHIELD_COLOR)),
        symbol,
        svg_path(trace_shadow(), style("fill", "#000"), style("opacity", ".2")),
        svg_path(shield, style("stroke", SYMBOL_COLOR, width="2")),
    ]
    return svg_root(ICON_HEIGHT, result, px_size=1024)


def appicon() -> svg_root:
    return _shield_icon(svg_path(trace_mark(), glyph_stroke(SYMBOL_COLOR)))


def plugin() -> svg_root:
    return _shield_icon(
        svg_path(
            trace_puzzle(),
            style("stroke", SYMBOL_COLOR),
            style("fill", SYMBOL_COLOR, opacity=".6"),
        )
    )
