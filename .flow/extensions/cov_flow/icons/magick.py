# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

"""Makefile rules creating the images, most of them with ImageMagick."""

import sys
from pathlib import Path
from typing import List

from proj_flow.api.env import Runtime
from proj_flow.api.makefile import Rule, Statement

from . import favicon, shapes

tool = "magick" if sys.platform == "win32" else "convert"

# changes in the drawing code make the drawings out of date
DRAWING_CODE = [Path(module.__file__).as_posix() for module in (favicon, shapes)]


class Draw(Rule):
    image: str

    def __init__(self, image: str):
        self.image = image

    def command(self, statement: Statement):
        return []

    def run(self, statement: Statement, rt: Runtime):
        output = statement.outputs[0]
        rt.print("draw", output)
        if not rt.dry_run:
            Path(output).write_bytes(f"{self.image}\n".encode("UTF-8"))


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
                statement.inputs[0],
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


def draw(output: str, image: object):
    return Statement(Draw(str(image)), [output], DRAWING_CODE)


def copy(output: str, image: str):
    return Copy.statement([output], [image])


def svg_to_png(output: str, image: str):
    return Magick.SvgToPng.statement([output], [image])


def resize(output: str, stencil: str, size: str):
    return Statement(Magick.Resize(size), [output], [stencil])


def merge(output: str, layers: List[str]):
    return Magick.Merge.statement([output], layers)
