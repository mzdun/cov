# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

"""The ``"Icons"`` step."""

from typing import List

from proj_flow.api import env, step
from proj_flow.api.makefile import Makefile

from . import magick

ICONS = "data/icons"
ICONS_PNG = f"{ICONS}/png"
ASSETS = "data/assets"
FAVICONS = "data/html/img"

SIZES = ["16", "24", "32", "48", "256"]
MARKS = ["passing", "incomplete", "failing"]


def win32_icon(name: str):
    """Creates ``data/assets/<name>.ico`` from the ``<name>-win32.svg``."""

    stencil = f"{ICONS_PNG}/{name}.png"
    layers = {size: f"{ICONS_PNG}/{name}-{size}.png" for size in SIZES}
    return [
        magick.svg_to_png(
            stencil,
            image=f"{ICONS}/{name}-win32.svg",
            mask=f"{ICONS}/appicon-win32-mask.svg",
        ),
        *(magick.resize(layer, stencil, size) for size, layer in layers.items()),
        magick.merge(f"{ASSETS}/{name}.ico", [*layers.values()]),
    ]


def favicons():
    """
    Creates the PNG favicons, for browsers not supporting the SVG ones. PNG
    cannot follow the color scheme, so only the light mode is used.
    """

    globe = f"{ICONS}/light/favicon.svg"
    with_outline = f"{ICONS_PNG}/favicon-with-outline.png"
    return [
        magick.svg_to_png(
            f"{FAVICONS}/favicon.png", globe, mask=f"{ICONS}/favicon-mask.svg"
        ),
        magick.svg_to_png(
            with_outline, globe, mask=f"{ICONS}/favicon-mask-with-outline.svg"
        ),
        *(
            magick.overlay(
                f"{FAVICONS}/favicon-{mark}.png",
                with_outline,
                f"{ICONS}/light/favicon-{mark}.svg",
            )
            for mark in MARKS
        ),
    ]


makefile = Makefile(
    [
        *magick.draw(ICONS),
        *win32_icon("appicon"),
        *win32_icon("plugin"),
        magick.copy(f"{ASSETS}/appicon-256.png", f"{ICONS_PNG}/appicon-256.png"),
        *favicons(),
    ]
)


@step.register
class IconsStep(step.Step):
    """Recreates the icons in ``data/assets`` and ``data/html/img``."""

    @property
    def name(self) -> str:
        return "Icons"

    @property
    def runs_before(self) -> List[str]:
        return ["Build"]

    @property
    def independent_of(self) -> List[str]:
        return ["compiler", "build_type", "sanitizer", "os"]

    def platform_dependencies(self) -> List[str]:
        return [f"{magick.tool}>=6"]

    def run(self, config: env.Config, rt: env.Runtime) -> None:
        rt.mkdirs(ICONS_PNG, silent=True)
        makefile.run(rt)
