# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

"""The ``"Icons"`` step."""

from typing import List, Optional

from proj_flow.api import env, step
from proj_flow.api.makefile import Makefile

from . import favicon, magick, shapes

ICONS = "data/icons"
ICONS_PNG = f"{ICONS}/png"
ASSETS = "data/assets"
FAVICONS = "data/html/img"

SIZES = ["16", "24", "32", "48", "256"]


def app_icon(name: str, image: shapes.svg_root):
    """Creates ``data/assets/<name>.ico`` and its source, ``<name>.svg``."""

    source = f"{ICONS}/{name}.svg"
    stencil = f"{ICONS_PNG}/{name}.png"
    layers = {size: f"{ICONS_PNG}/{name}-{size}.png" for size in SIZES}
    return [
        magick.draw(source, image),
        magick.svg_to_png(stencil, source),
        *(magick.resize(layer, stencil, size) for size, layer in layers.items()),
        magick.merge(f"{ASSETS}/{name}.ico", [*layers.values()]),
    ]


def web_icon(mark: Optional[str] = None):
    """
    Creates the SVG favicon and the PNG one, for browsers not supporting the
    former. PNG cannot follow the color scheme, so it uses the light mode.
    """

    name = f"favicon-{mark}" if mark else "favicon"
    source = f"{ICONS_PNG}/{name}.svg"
    return [
        magick.draw(f"{FAVICONS}/{name}.svg", favicon.draw(mark)),
        magick.draw(source, favicon.draw(mark, fixed_colors=True)),
        magick.svg_to_png(f"{FAVICONS}/{name}.png", source),
    ]


makefile = Makefile(
    [
        *app_icon("appicon", shapes.appicon()),
        *app_icon("plugin", shapes.plugin()),
        magick.copy(f"{ASSETS}/appicon-256.png", f"{ICONS_PNG}/appicon-256.png"),
        *web_icon(),
        *(rule for mark in favicon.MARKS for rule in web_icon(mark)),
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
