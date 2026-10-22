import numpy as np
from numpy.typing import NDArray

from typed_io import to_gray


def bbox_crop[DType: np.generic](img: NDArray[DType]) -> NDArray[DType]:
    """
    Remove border rows and columns which are all zeros.
    """
    if img.ndim == 2 or img.shape[2] == 1:
        plane = img if img.ndim == 2 else img[:, :, 0]
        gray_img = np.asarray(plane, dtype=np.float64)
    else:
        gray_img = to_gray(img)

    rows_nz, cols_nz = np.nonzero(gray_img != 0)

    cropped = img[
        min(rows_nz) : max(rows_nz) + 1,
        min(cols_nz) : max(cols_nz) + 1,
        ...,
    ]
    return cropped
