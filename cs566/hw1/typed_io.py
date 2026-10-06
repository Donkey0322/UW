# pyright: reportUnknownMemberType=false, reportUnknownVariableType=false, reportUnknownArgumentType=false

"""Typed wrappers for scikit-image and Matplotlib.

Those libraries' stubs contain Unknown, which strict checking rejects.
Homework code calls these wrappers and only sees concrete NumPy types.
"""

from typing import cast

import matplotlib.pyplot as plt
import numpy as np
from numpy.typing import ArrayLike, NDArray
from skimage import color, io, transform

type RgbImage = NDArray[np.uint8]
type FloatImage = NDArray[np.float64]


def read_rgb(path: str) -> RgbImage:
    return cast(RgbImage, io.imread(path))


def save_image(path: str, image: ArrayLike) -> None:
    io.imsave(path, image)


def show_image(image: ArrayLike, title: str) -> None:
    plt.figure()
    plt.imshow(image)
    plt.title(title)


def rescale_image(image: ArrayLike, scale: float, *, anti_aliasing: bool) -> FloatImage:
    return cast(
        FloatImage,
        transform.rescale(
            image,
            scale,
            channel_axis=-1,
            anti_aliasing=anti_aliasing,
            preserve_range=True,
        ),
    )


def to_gray(image: ArrayLike) -> FloatImage:
    return cast(FloatImage, color.rgb2gray(image))
