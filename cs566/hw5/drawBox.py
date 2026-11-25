"""Draw a clipped rectangular border while preserving the source image."""

from collections.abc import Sequence

import numpy as np
from numpy.typing import NDArray


def draw_box[D: (np.uint8, np.float32, np.float64)](
    img: NDArray[D],
    rect: Sequence[int] | NDArray[np.int64],
    rgb: Sequence[int],
    thickness: int,
) -> NDArray[D]:
    """Draw on an RGB copy; floating-point images use colors in [0, 1]."""
    if thickness < 1 or thickness % 2 == 0:
        raise ValueError("thickness must be a positive odd number.")
    if img.ndim != 3 or img.shape[2] != 3:
        raise ValueError("draw_box requires an RGB image.")
    x, y, w, h = (int(value) for value in rect)
    if min(w, h) < 1:
        raise ValueError("Rectangle dimensions must be positive.")
    height, width = int(img.shape[0]), int(img.shape[1])
    out = img.copy()
    color = np.asarray(rgb, dtype=np.float64)
    if np.issubdtype(img.dtype, np.floating):
        color /= 255
    # Clip each edge separately, so out-of-frame edges do not wrap around.
    for x0, y0, x1, y1 in [
        (x, y, x + w, min(y + thickness, y + h)),
        (x, max(y, y + h - thickness), x + w, y + h),
        (x, y, min(x + thickness, x + w), y + h),
        (max(x, x + w - thickness), y, x + w, y + h),
    ]:
        x0, y0, x1, y1 = max(0, x0), max(0, y0), min(width, x1), min(height, y1)
        if x0 < x1 and y0 < y1:
            out[y0:y1, x0:x1] = color
    return out
