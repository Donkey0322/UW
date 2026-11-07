# pyright: reportUnknownMemberType=false, reportUnknownVariableType=false, reportUnknownArgumentType=false

"""Typed wrappers for scikit-image and SciPy.

Those libraries' stubs contain Unknown, which strict checking rejects.
Homework code calls these wrappers and only sees concrete NumPy types.
"""

from typing import cast

import numpy as np
from numpy.typing import ArrayLike, NDArray
from scipy.signal import convolve2d
from skimage import color, io
from skimage import img_as_float as _img_as_float

type RgbImage = NDArray[np.uint8]
type FloatImage = NDArray[np.float64]
type RgbStack = NDArray[np.uint8]
type GrayStack = NDArray[np.float64]
type IndexMap = NDArray[np.int32]


def read_rgb(path: str) -> RgbImage:
    return cast(RgbImage, io.imread(path))


def read_index_map(path: str) -> NDArray[np.uint8]:
    return cast(NDArray[np.uint8], io.imread(path))


def save_image(path: str, image: ArrayLike) -> None:
    io.imsave(path, image)


def to_gray(image: ArrayLike) -> FloatImage:
    return cast(FloatImage, color.rgb2gray(image))


def as_float(image: ArrayLike) -> FloatImage:
    return cast(FloatImage, _img_as_float(image))


def convolve_same(image: FloatImage, kernel: NDArray[np.float64]) -> FloatImage:
    return cast(
        FloatImage,
        convolve2d(image, kernel, mode="same", boundary="symm"),
    )
