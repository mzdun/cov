# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

"""
Draws the favicons: a globe, with a shield showing the mark of the report. The
gap between them is a hole in the globe, so any background can be seen there.
"""

from typing import Dict, List, NamedTuple, Optional

from .shapes import path, trace_fail, trace_mark, trace_shadow, trace_shield


class Colors(NamedTuple):
    shield: str
    mark: str


class Mark(NamedTuple):
    symbol: path
    light: Colors
    dark: Colors


GLOBE_LIGHT = {"globe-fill": "#b9e7fc", "globe-stroke": "#1f88e5"}
GLOBE_DARK = {"globe-fill": "#81bdf1", "globe-stroke": "#e3f1fc"}

MARKS = {
    "passing": Mark(
        trace_mark(), Colors("#1a7f37", "#e3efe6"), Colors("#e3efe6", "#1a7f37")
    ),
    "incomplete": Mark(
        trace_mark(), Colors("#ffc108", "#000"), Colors("#fff0c2", "#c09106")
    ),
    "failing": Mark(
        trace_fail(), Colors("#cf222e", "#F9E4E5"), Colors("#F9E4E5", "#cf222e")
    ),
}


def _variables(colors: Dict[str, str], indent: str) -> List[str]:
    return [
        f"{indent}:root {{",
        *(f"{indent}    --{name}: {color};" for name, color in colors.items()),
        f"{indent}}}",
    ]


def _rule(name: str, **properties: str) -> List[str]:
    return [
        "",
        f"        .{name} {{",
        *(
            f"            {key.replace('_', '-')}: {value};"
            for key, value in properties.items()
        ),
        "        }",
    ]


def draw(mark_name: Optional[str] = None, fixed_colors: bool = False) -> str:
    """
    Draws a favicon.

    :param mark_name: one of the :data:`MARKS`, or ``None`` for a globe alone
    :param fixed_colors: use only the light colors, without the CSS variables,
        which are not supported outside of the browsers
    """

    mark = MARKS[mark_name] if mark_name else None
    light = {**GLOBE_LIGHT, **(mark.light._asdict() if mark else {})}
    dark = {**GLOBE_DARK, **(mark.dark._asdict() if mark else {})}

    def color(name: str) -> str:
        return light[name] if fixed_colors else f"var(--{name})"

    css: List[str] = []
    if not fixed_colors:
        css = [
            *_variables(light, "        "),
            "",
            "        @media (prefers-color-scheme: dark) {",
            *_variables(dark, "            "),
            "        }",
        ]
    css += _rule(
        "globe", fill=color("globe-fill"), stroke=color("globe-stroke"), stroke_width="3"
    )
    css += _rule("globe-lines", stroke=color("globe-stroke"), stroke_width="1.5")

    hole: List[str] = []
    shield: List[str] = []
    if mark:
        css += _rule("shield", fill=color("shield"))
        css += _rule("mark", stroke=color("mark"), stroke_width="2.5")
        hole = [
            '        <path transform="translate(27,12)" fill="#000" stroke="#000" stroke-width="6"',
            f'            d="{trace_shield()}" />',
        ]
        shield = [
            '    <g transform="translate(27,12)">',
            f'        <path d="{trace_shield()}" class="shield" />',
            f'        <path d="{mark.symbol}" class="mark" />',
            f'        <path fill="rgba(0,0,0,.2)" d="{trace_shadow()}" />',
            "    </g>",
        ]

    if fixed_colors:
        css = css[1:]

    return "\n".join(
        [
            "<svg xmlns='http://www.w3.org/2000/svg' width='256px' height='256px' viewBox='0 0 36 36' version='1.1' fill=\"none\">",
            '    <mask id="mask" stroke="none">',
            '        <rect width="36" height="36" fill="#000" />',
            '        <circle cx="18" cy="18" r="18" fill="#fff" />',
            *hole,
            "    </mask>",
            "    <style>",
            *css,
            "    </style>",
            '    <g mask="url(#mask)">',
            '        <circle cx="18" cy="18" r="18" class="globe" />',
            '        <ellipse cx="18" cy="18" ry="17.5" rx="9" class="globe-lines" />',
            '        <path d="M18,0 v36 z M0,9 h36 z M0,18 h36 z M0,27 h36 z" class="globe-lines" />',
            "    </g>",
            *shield,
            "</svg>",
        ]
    )
