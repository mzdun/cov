# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

"""Makefile rules creating the images, most of them with ImageMagick."""

import sys
from pathlib import Path
from typing import List

from proj_flow.api.env import Runtime
from proj_flow.api.makefile import Rule, Statement

from . import shapes

tool = "magick" if sys.platform == "win32" else "convert"

# changes in the drawing code make the drawings out of date
SHAPES = Path(shapes.__file__).as_posix()


class Draw(Rule):
    def command(self, statement: Statement):
        return []

    def run(self, statement: Statement, rt: Runtime):
        images = shapes.draw_all()
        for output in statement.outputs:
            path = Path(output)
            rt.print("draw", output)
            if not rt.dry_run:
                path.write_bytes(f"{images[path.name]}\n".encode("UTF-8"))


class Copy(Rule):
    def command(self, statement: Statement):
        return []

    def run(self, statement: Statement, rt: Runtime):
        rt.cp(statement.inputs[0], statement.outputs[0])


class Magick:
    class SvgToPng(Rule):
        def command(self, statement: Statement):
            return [
                tool,
                "-background",
                "none",
                *statement.inputs,
                "-alpha",
                "Off",
                "-compose",
                "CopyOpacity",
                "-composite",
                statement.outputs[0],
            ]

    class Overlay(Rule):
        def command(self, statement: Statement):
            return [
                tool,
                "-background",
                "none",
                *statement.inputs,
                "-composite",
                statement.outputs[0],
            ]

    class Resize(Rule):
        size: str

        def __init__(self, size: str):
            self.size = size

        def command(self, statement: Statement):
            return [
                tool,
                "-background",
                "none",
                statement.inputs[0],
                "-resize",
                f"{self.size}x{self.size}",
                "-depth",
                "32",
                statement.outputs[0],
            ]

    class Merge(Rule):
        def command(self, statement: Statement):
            return [tool, *statement.inputs, statement.outputs[0]]


def draw(dirname: str):
    return [
        Draw.statement([f"{dirname}/{name}"], [SHAPES]) for name in shapes.draw_all()
    ]


def copy(output: str, image: str):
    return Copy.statement([output], [image])


def svg_to_png(output: str, image: str, mask: str):
    return Magick.SvgToPng.statement([output], [image, mask])


def overlay(output: str, image: str, top: str):
    return Magick.Overlay.statement([output], [image, top])


def resize(output: str, stencil: str, size: str):
    return Statement(Magick.Resize(size), [output], [stencil])


def merge(output: str, layers: List[str]):
    return Magick.Merge.statement([output], layers)
