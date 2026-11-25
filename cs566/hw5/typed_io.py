# pyright: reportUnknownMemberType=false, reportUnknownVariableType=false, reportUnknownArgumentType=false

"""Typed boundaries for untyped scikit-image APIs and the tracking scaffold."""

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


class TrackingParams(TypedDict, total=False):
    rect: list[int]
    search_radius: int | None
    bin_n: int | None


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


def run_tracking(data_params: DataParams, tracking_params: TrackingParams) -> None:
    # Part 1 does not require sklearn or the unfinished tracking implementation.
    from trackingTester import tracking_tester

    tracking_tester(data_params, tracking_params)
