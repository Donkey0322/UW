# pyright: reportUnknownMemberType=false, reportUnknownVariableType=false, reportUnknownArgumentType=false

"""Typed wrappers for OpenCV, scikit-image, and Matplotlib.

Those libraries' stubs contain Unknown, which strict checking rejects.
Homework code calls these wrappers and only sees concrete NumPy types.
"""

from typing import cast

import cv2
import numpy as np
from matplotlib.backends.backend_agg import FigureCanvasAgg
from matplotlib.figure import Figure
from numpy.typing import ArrayLike, NDArray
from skimage import color

type BgrImage = NDArray[np.uint8]
type FloatImage = NDArray[np.float64]
type ColorImage = NDArray[np.uint8] | NDArray[np.float32] | NDArray[np.float64]
type Homography = NDArray[np.float64]
type Points = NDArray[np.float64]
type BoolMask = NDArray[np.bool_]
type Mask = BoolMask | NDArray[np.uint8]


def read_bgr(path: str) -> BgrImage:
    image = cv2.imread(path)
    if image is None:
        raise FileNotFoundError(path)
    return cast(BgrImage, image)


def to_gray(image: ArrayLike) -> FloatImage:
    return cast(FloatImage, color.rgb2gray(image))


def render_figure(fig: Figure) -> BgrImage:
    # Matplotlib 3.11 restores a plain FigureCanvasBase after the window
    # closes, and that canvas has no buffer_rgba. Render with Agg instead.
    canvas = FigureCanvasAgg(fig)
    canvas.draw()
    rendered = np.asarray(canvas.buffer_rgba())[..., 0:3]
    return cast(BgrImage, rendered)
