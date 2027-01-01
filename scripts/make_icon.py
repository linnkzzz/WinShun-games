#!/usr/bin/env python3
"""Build the WinShun plugin icons from the supplied gamepad artwork."""

from __future__ import annotations

from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "assets" / "gamepad-source.png"
SIZE = 512
SCALE = 3
RISE = 26


def extract_controller() -> Image.Image:
    image = Image.open(SOURCE).convert("RGBA")
    # Remove only the connected white backdrop. White parts enclosed by the
    # controller (the button panel) remain opaque.
    ImageDraw.floodfill(image, (0, 0), (0, 0, 0, 0), thresh=38)
    pixels = np.array(image)
    near_wire = (
        (np.abs(pixels[:, :, 0].astype(int) - 84) < 20)
        & (np.abs(pixels[:, :, 1].astype(int) - 111) < 20)
        & (np.abs(pixels[:, :, 2].astype(int) - 122) < 20)
    )
    # The reference cable is dark slate. Lighten the complete cable so it stays
    # readable on the dark badge without changing the buttons or D-pad.
    pixels[(pixels[:, :, 3] > 0) & near_wire, :3] = [189, 207, 218]
    cleaned = Image.fromarray(pixels, "RGBA")
    alpha = pixels[:, :, 3]
    ys, xs = np.where(alpha > 24)
    return cleaned.crop((int(xs.min()), int(ys.min()), int(xs.max() + 1), int(ys.max() + 1)))


def render_icon(controller: Image.Image, background: tuple[int, int, int, int], ring: bool) -> Image.Image:
    n = SIZE * SCALE
    canvas = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    draw = ImageDraw.Draw(canvas)
    margin = 4 * SCALE
    draw.ellipse((margin, margin, n - margin, n - margin), fill=background)
    if ring:
        draw.ellipse(
            (margin + 2 * SCALE, margin + 2 * SCALE, n - margin - 2 * SCALE, n - margin - 2 * SCALE),
            outline=(210, 222, 231, 255),
            width=8 * SCALE,
        )

    box = 372 * SCALE
    factor = min(box / controller.width, box / controller.height)
    artwork = controller.resize(
        (round(controller.width * factor), round(controller.height * factor)),
        Image.Resampling.LANCZOS,
    )
    layer = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    x = (n - artwork.width) // 2
    y = max(0, (n - artwork.height) // 2 - RISE * SCALE)
    layer.alpha_composite(artwork, (x, y))
    # Keep the larger artwork inside the circular edge with a small inset.
    mask = Image.new("L", (n, n), 0)
    ImageDraw.Draw(mask).ellipse(
        (margin + 5 * SCALE, margin + 5 * SCALE, n - margin - 5 * SCALE, n - margin - 5 * SCALE),
        fill=255,
    )
    layer.putalpha(Image.composite(layer.getchannel("A"), Image.new("L", (n, n), 0), mask))
    canvas.alpha_composite(layer)
    return canvas.resize((SIZE, SIZE), Image.Resampling.LANCZOS)


def main() -> None:
    controller = extract_controller()
    background = (70, 86, 102, 255)
    render_icon(controller, background, ring=False).save(ROOT / "icon.png", optimize=True)
    render_icon(controller, background, ring=True).save(ROOT / "icon.dark.png", optimize=True)


if __name__ == "__main__":
    main()
