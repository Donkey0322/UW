# pyright: reportUnknownMemberType=false, reportUnknownVariableType=false, reportUnknownArgumentType=false

"""Typed wrappers for scikit-image and Matplotlib.

Those libraries' stubs contain Unknown, which strict checking rejects.
Homework code calls these wrappers and only sees concrete NumPy types.
"""

from typing import cast

import matplotlib.pyplot as plt
import numpy as np
from matplotlib.backends.backend_agg import FigureCanvasAgg
from numpy.typing import ArrayLike, NDArray
from skimage import color, feature, io
from skimage.feature import canny
from skimage.filters import gaussian, sobel
from skimage.util import img_as_ubyte

type RgbImage = NDArray[np.uint8]
type FloatImage = NDArray[np.float64]
type BoolImage = NDArray[np.bool_]
type Endpoints = tuple[tuple[float, float], tuple[float, float]]


def read_image(path: str) -> RgbImage:
    return cast(RgbImage, io.imread(path))


def read_gray(path: str) -> RgbImage:
    return cast(RgbImage, io.imread(path, as_gray=True))


def save_image(path: str, image: ArrayLike) -> None:
    io.imsave(path, img_as_ubyte(image))


def to_gray(image: ArrayLike) -> FloatImage:
    return cast(FloatImage, color.rgb2gray(image))


def detect_canny(image: ArrayLike, sigma: float) -> BoolImage:
    return cast(BoolImage, canny(image, sigma=sigma))


def gaussian_blur(
    image: ArrayLike, sigma: float, truncate: float, channel_axis: int
) -> FloatImage:
    return cast(
        FloatImage,
        gaussian(image, sigma=sigma, truncate=truncate, channel_axis=channel_axis),
    )


def sobel_magnitude(image: ArrayLike) -> FloatImage:
    return cast(FloatImage, sobel(image))


def render_lines(
    image: ArrayLike,
    segments: list[Endpoints],
    height: int,
    width: int,
) -> RgbImage:
    """Draw red segments with the same Matplotlib setup as the line finders."""
    array = np.asarray(image)
    if array.ndim == 2:
        img_rgb = cast(RgbImage, color.gray2rgb(array))
    else:
        img_rgb = cast(RgbImage, array.copy())

    fig, ax = plt.subplots()
    ax.imshow(img_rgb)
    ax.set_axis_off()
    for (col0, row0), (col1, row1) in segments:
        ax.plot([col0, col1], [row0, row1], color="red", linewidth=2)
    ax.set_xlim(-0.5, width - 0.5)
    ax.set_ylim(height - 0.5, -0.5)

    # Figure.canvas is typed as FigureCanvasBase, which has no buffer_rgba.
    # The Agg canvas (and the macOS canvas, which subclasses it) does.
    canvas = fig.canvas
    if not isinstance(canvas, FigureCanvasAgg):
        raise TypeError("figure canvas has no RGBA buffer")
    canvas.draw()
    rendered = cast(RgbImage, np.array(canvas.buffer_rgba())[..., 0:3])
    plt.close(fig)
    return rendered


class PanelGrid:
    """A rows-by-cols figure used by the edge-detection walkthrough."""

    def __init__(self, rows: int, cols: int, figsize: tuple[float, float]) -> None:
        fig, axes = plt.subplots(rows, cols, figsize=figsize)
        self._fig = fig
        self._axes = list(np.asarray(axes, dtype=object).ravel())

    def show(
        self,
        index: int,
        image: ArrayLike,
        title: str,
        cmap: str | None = None,
    ) -> None:
        axis = self._axes[index]
        if cmap is None:
            axis.imshow(image)
        else:
            axis.imshow(image, cmap=cmap)
        axis.set_title(title)
        axis.axis("off")

    def save(self, path: str) -> None:
        plt.tight_layout()
        plt.savefig(path)
        plt.close(self._fig)


class LiveFigure:
    """One axes, matching the course demo's annotate-then-export flow."""

    def __init__(self) -> None:
        fig, ax = plt.subplots()
        self._fig = fig
        self._ax = ax

    def imshow(self, image: ArrayLike) -> None:
        self._ax.imshow(image)

    def plot(
        self,
        x: ArrayLike,
        y: ArrayLike,
        fmt: str | None = None,
        *,
        linewidth: float | None = None,
        color: str | None = None,
        markerfacecolor: str | None = None,
    ) -> None:
        if fmt is not None and markerfacecolor is not None:
            self._ax.plot(x, y, fmt, markerfacecolor=markerfacecolor)
            return
        if linewidth is not None and color is not None:
            self._ax.plot(x, y, linewidth=linewidth, color=color)
            return
        self._ax.plot(x, y)

    def show(self) -> None:
        plt.show()

    def to_array(self) -> RgbImage:
        canvas = self._fig.canvas
        if not isinstance(canvas, FigureCanvasAgg):
            raise TypeError("figure canvas has no RGBA buffer")
        canvas.draw()
        return cast(RgbImage, np.array(canvas.buffer_rgba())[..., 0:3])


def jet_colors(n_labels: int) -> FloatImage:
    from matplotlib import cm

    return cast(FloatImage, cm.jet(np.linspace(0, 1, n_labels)))


def labels_to_rgb(labels: ArrayLike, colors: ArrayLike) -> FloatImage:
    return cast(
        FloatImage,
        color.label2rgb(labels, colors=colors, bg_label=0, bg_color=(0, 0, 0)),
    )


def harris_corners(gray: ArrayLike) -> NDArray[np.intp]:
    response = feature.corner_harris(gray)
    return cast(
        NDArray[np.intp],
        feature.corner_peaks(response, min_distance=5, threshold_rel=1e-6),
    )
