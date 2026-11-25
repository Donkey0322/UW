# pyright: reportUnknownMemberType=false, reportUnknownVariableType=false, reportUnknownArgumentType=false

"""Typed wrappers for scikit-image, SciPy, and scikit-learn.

Those libraries' stubs contain Unknown, which strict checking rejects.
Homework code calls these wrappers and only sees concrete NumPy types.
"""

from collections.abc import Callable
from typing import TypedDict, cast

import numpy as np
from numpy.typing import NDArray
from skimage import io
from skimage.feature import match_template

type GrayImage = NDArray[np.uint8 | np.float32 | np.float64]


class DataParams(TypedDict):
    data_dir: str
    out_dir: str
    video_out_dir: str
    video_out_fname: str
    frame_ids: list[int]
    genFname: Callable[[int], str]


class TrackingParams(TypedDict):
    rect: list[int]
    search_radius: int
    bin_n: int


def read_gray(path: str) -> GrayImage:
    image = cast(GrayImage, io.imread(path))
    if image.ndim != 2:
        raise ValueError(f"Expected a grayscale image: {path}")
    return image


def read_image(path: str) -> NDArray[np.uint8]:
    return cast(NDArray[np.uint8], io.imread(path))


def save_image(path: str, image: NDArray[np.uint8]) -> None:
    io.imsave(path, image)


def normalized_correlation(
    image: GrayImage, template: GrayImage
) -> NDArray[np.float64]:
    return cast(NDArray[np.float64], match_template(image, template))


def fit_color_palette(
    pixels: NDArray[np.float32], n_colors: int, random_state: int
) -> tuple[NDArray[np.int32], NDArray[np.float32]]:
    from sklearn.cluster import KMeans  # pyright: ignore[reportMissingTypeStubs]

    # sklearn's inferred annotation incorrectly narrows n_init to its str default.
    model = KMeans(
        n_clusters=n_colors,
        random_state=random_state,
        n_init=5,  # pyright: ignore[reportArgumentType]
    )
    labels = np.asarray(model.fit_predict(pixels), dtype=np.int32)
    palette = np.asarray(np.clip(model.cluster_centers_, 0, 1), dtype=np.float32)
    return labels, palette


def nearest_color_indices(
    pixels: NDArray[np.float32], palette: NDArray[np.float32]
) -> NDArray[np.int32]:
    from scipy.spatial import cKDTree

    _, labels = cKDTree(palette).query(pixels)
    return np.asarray(labels, dtype=np.int32)
