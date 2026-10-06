import numpy as np
from numpy.typing import NDArray

type FloatArray = NDArray[np.float64]
type Image = NDArray[np.generic]


def hough_rho_max(height: float, width: float) -> float:
    return float(np.hypot(height / 2.0, width / 2.0) + 1.0)


def hough_thetas(theta_num_bins: int) -> FloatArray:
    bins = np.arange(theta_num_bins, dtype=np.float64)
    return (bins + 0.5) * (np.pi / theta_num_bins)


def hough_rhos(rho_num_bins: int, rho_max: float) -> FloatArray:
    bins = np.arange(rho_num_bins, dtype=np.float64)
    return -rho_max + (bins + 0.5) * (2.0 * rho_max / rho_num_bins)


def generate_hough_accumulator(
    img: Image, theta_num_bins: int, rho_num_bins: int
) -> FloatArray:
    """
    Generate a Hough accumulator array for an edge image.

    Parameters
    ----------
    img : ndarray (H, W)
        Edge image (nonzero pixels are treated as edges).
    theta_num_bins : int
        Number of bins for theta.
    rho_num_bins : int
        Number of bins for rho.

    Returns
    -------
    hough_img : ndarray (rho_num_bins, theta_num_bins)
        Hough accumulator normalized to 0-255.
    """
    height = float(img.shape[0])
    width = float(img.shape[1])
    rho_max = hough_rho_max(height, width)
    thetas = hough_thetas(theta_num_bins)
    accumulator = np.zeros((rho_num_bins, theta_num_bins), dtype=np.float64)

    rows, cols = np.nonzero(img)
    if rows.size == 0:
        return accumulator

    # Origin at the image center. x is the column, y is the row.
    # Line equation: x sin(theta) - y cos(theta) + rho = 0.
    x = cols.astype(np.float64) - width / 2.0
    y = rows.astype(np.float64) - height / 2.0
    sin_t = np.sin(thetas)
    cos_t = np.cos(thetas)
    rho = y[:, None] * cos_t[None, :] - x[:, None] * sin_t[None, :]

    rho_idx = np.floor((rho + rho_max) / (2.0 * rho_max) * rho_num_bins).astype(
        np.int32
    )
    theta_idx = np.broadcast_to(
        np.arange(theta_num_bins, dtype=np.int32), rho_idx.shape
    )

    # Vote for a 3-bin patch along rho. Discrete pixels on one straight line
    # fall into neighboring rho bins; a triangular weight keeps that peak
    # from splitting without blurring distinct orientations.
    for offset, weight in ((-1, 1.0), (0, 2.0), (1, 1.0)):
        idx = rho_idx + offset
        valid = (idx >= 0) & (idx < rho_num_bins)
        np.add.at(accumulator, (idx[valid], theta_idx[valid]), weight)

    peak = float(accumulator.max())
    if peak > 0:
        accumulator *= 255.0 / peak
    return accumulator
