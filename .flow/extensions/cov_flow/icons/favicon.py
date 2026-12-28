# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

"""
Draws the favicons: a globe, with a shield showing the mark of the report. The
gap between them is a hole in the globe, so any background can be seen there.

In browser tabs, the globe with the shield is too small to be readable, so only
the shield is drawn there. The media query inside the SVG sees the size of the
icon as the size of the window.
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


#: Largest size, in pixels, at which the shield replaces the entire picture.
SMALL_SIZE = 32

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


def _shield(mark: Mark, indent: str) -> List[str]:
    return [
        f'{indent}<path d="{trace_shield()}" class="shield" />',
        f'{indent}<path d="{mark.symbol}" class="mark" />',
        f'{indent}<path fill="rgba(0,0,0,.2)" d="{trace_shadow()}" />',
    ]


def draw(mark_name: Optional[str] = None) -> str:
    """
    Draws a favicon.

    :param mark_name: one of the :data:`MARKS`, or ``None`` for a globe alone
    """

    mark = MARKS[mark_name] if mark_name else None
    light = {**GLOBE_LIGHT, **(mark.light._asdict() if mark else {})}
    dark = {**GLOBE_DARK, **(mark.dark._asdict() if mark else {})}

    css = [
        *_variables(light, "        "),
        "",
        "        @media (prefers-color-scheme: dark) {",
        *_variables(dark, "            "),
        "        }",
        *_rule(
            "globe",
            fill="var(--globe-fill)",
            stroke="var(--globe-stroke)",
            stroke_width="3",
        ),
        *_rule("globe-lines", stroke="var(--globe-stroke)", stroke_width="1.5"),
    ]

    hole: List[str] = []
    shield: List[str] = []
    small: List[str] = []
    large = ""
    if mark:
        css += _rule("shield", fill="var(--shield)")
        css += _rule("mark", stroke="var(--mark)", stroke_width="2.5")
        css += _rule("small", display="none")
        css += [
            "",
            f"        @media (max-width: {SMALL_SIZE}px) {{",
            "            .large {",
            "                display: none;",
            "            }",
            "",
            "            /* the pale colors of the dark mode are hard to tell apart */",
            "            .small {",
            "                display: inline;",
            *(
                f"                --{name}: {color};"
                for name, color in mark.light._asdict().items()
            ),
            "            }",
            "        }",
        ]
        hole = [
            '        <path transform="translate(27,12)" fill="#000" stroke="#000" stroke-width="6"',
            f'            d="{trace_shield()}" />',
        ]
        shield = [
            '    <g transform="translate(27,12)" class="large">',
            *_shield(mark, "        "),
            "    </g>",
        ]
        small = [
            '    <g transform="translate(18,0) scale(1.5)" class="small">',
            *_shield(mark, "        "),
            "    </g>",
        ]
        large = ' class="large"'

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
            f'    <g mask="url(#mask)"{large}>',
            '        <circle cx="18" cy="18" r="18" class="globe" />',
            '        <ellipse cx="18" cy="18" ry="17.5" rx="9" class="globe-lines" />',
            '        <path d="M18,0 v36 z M0,9 h36 z M0,18 h36 z M0,27 h36 z" class="globe-lines" />',
            "    </g>",
            *shield,
            *small,
            "</svg>",
        ]
    )
