# pyright: reportUnknownMemberType=false

import matplotlib.pyplot as plt
import numpy as np
from matplotlib.axes import Axes
from matplotlib.image import AxesImage
from numpy.typing import NDArray

from typed_io import RgbImage, RgbStack

# Extra axes margin, in pixels, so a click can land outside the photo
# while still hitting the axes. ginput ignores clicks that miss the axes.
_OUTSIDE_MARGIN = 40
_FRAME_PAUSE_SEC = 0.04


def _rgb_frame(rgb_stack: RgbStack, index: int) -> RgbImage:
    start = 3 * index
    return rgb_stack[:, :, start : start + 3]


def _layer_at(depth_map: NDArray[np.uint8], x: float, y: float) -> int | None:
    """Focus layer under data coordinate (x, y), or None if outside."""
    height = int(depth_map.shape[0])
    width = int(depth_map.shape[1])
    col = int(np.rint(x))
    row = int(np.rint(y))
    if not (0 <= col < width and 0 <= row < height):
        return None
    layer = np.asarray(depth_map[row, col]).reshape(-1)[0]
    return int(layer)


def _show_frame(ax: Axes, frame: RgbImage) -> AxesImage:
    artist = ax.imshow(frame)
    height = int(frame.shape[0])
    width = int(frame.shape[1])
    ax.set_xlim(-0.5 - _OUTSIDE_MARGIN, width - 0.5 + _OUTSIDE_MARGIN)
    ax.set_ylim(height - 0.5 + _OUTSIDE_MARGIN, -0.5 - _OUTSIDE_MARGIN)
    return artist


def refocus_app(rgb_stack: RgbStack, depth_map: NDArray[np.uint8]) -> None:
    n_layers = rgb_stack.shape[2] // 3
    current = n_layers // 2

    plt.ion()
    _fig, ax = plt.subplots()
    ax.set_facecolor("0.85")
    ax.set_xticks([])
    ax.set_yticks([])
    ax.set_title("Click a point to refocus. Click outside the image to quit.")
    artist = _show_frame(ax, _rgb_frame(rgb_stack, current))
    _fig.canvas.draw()

    while True:
        clicks = plt.ginput(1, timeout=-1, show_clicks=False)
        if len(clicks) == 0:
            break
        x = float(clicks[0][0])
        y = float(clicks[0][1])
        layer = _layer_at(depth_map, x, y)
        if layer is None:
            break
        layer = min(max(layer, 0), n_layers - 1)

        step = 1 if layer >= current else -1
        for index in range(current + step, layer + step, step):
            artist.remove()
            artist = _show_frame(ax, _rgb_frame(rgb_stack, index))
            _fig.canvas.draw_idle()
            plt.pause(_FRAME_PAUSE_SEC)
        current = layer

    plt.ioff()
    plt.close(_fig)
