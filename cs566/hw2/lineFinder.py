import numpy as np
from numpy.typing import NDArray

from generateHoughAccumulator import (
    FloatArray,
    Image,
    hough_rho_max,
    hough_rhos,
    hough_thetas,
)
from typed_io import Endpoints, render_lines

RHO_NMS_PX = 22.0
THETA_NMS_DEG = 4.0
# Drop peaks that are really the image frame, not a line in the scene.
BORDER_MARGIN_PX = 12.0
MAX_PEAKS = 40
DEFAULT_RELATIVE_THRESHOLD = 0.35

type Peak = tuple[int, int]
type Point = tuple[float, float]


def _as_float(image: Image) -> FloatArray:
    return np.asarray(image, dtype=np.float64)


def _cutoff(hough_img: FloatArray, hough_threshold: float) -> float:
    """Map the requested threshold onto the accumulator's actual value range."""
    score_max = float(hough_img.max()) if hough_img.size else 0.0
    if score_max <= 0:
        return 1.0
    if hough_threshold <= 0:
        return DEFAULT_RELATIVE_THRESHOLD * score_max
    if hough_threshold <= 1.0 and score_max > 1.5:
        return hough_threshold * score_max
    return hough_threshold


def _same_line(
    theta: float,
    rho: float,
    prev_theta: float,
    prev_rho: float,
    theta_tol: float,
    rho_tol: float,
) -> bool:
    """True when two (theta, rho) pairs describe the same image line.

    Theta lives in [0, pi). A line just above 0 degrees is also a peak just
    below pi degrees, with the sign of rho flipped. Those two bins are the
    same line and must suppress each other.
    """
    diff = abs(theta - prev_theta)
    if diff > np.pi / 2.0:
        return bool((np.pi - diff) <= theta_tol and abs(rho + prev_rho) <= rho_tol)
    return bool(diff <= theta_tol and abs(rho - prev_rho) <= rho_tol)


def _is_image_border(theta: float, rho: float, height: float, width: float) -> bool:
    """True when (theta, rho) is the top, bottom, left, or right image edge."""
    cx = width / 2.0
    cy = height / 2.0
    borders = (
        (0.0, -cy),
        (0.0, (height - 1) - cy),
        (np.pi / 2.0, cx),
        (np.pi / 2.0, -((width - 1) - cx)),
    )
    angle_tol = float(np.deg2rad(3.0))
    return any(
        _same_line(theta, rho, border_theta, border_rho, angle_tol, BORDER_MARGIN_PX)
        for border_theta, border_rho in borders
    )


def find_hough_peaks(
    hough_img: Image, hough_threshold: float, height: float, width: float
) -> list[Peak]:
    """Greedy non-maximum suppression over bins above hough_threshold."""
    values = _as_float(hough_img)
    n_rho = int(values.shape[0])
    n_theta = int(values.shape[1])
    cutoff = _cutoff(values, hough_threshold)
    candidates = np.argwhere(values >= cutoff)
    if candidates.size == 0:
        return []

    scores = values[candidates[:, 0], candidates[:, 1]]
    order = np.argsort(scores)[::-1]
    thetas = hough_thetas(n_theta)
    rhos = hough_rhos(n_rho, hough_rho_max(height, width))
    theta_tol = float(np.deg2rad(THETA_NMS_DEG))
    rho_tol = RHO_NMS_PX

    peaks: list[Peak] = []
    chosen: list[Point] = []
    for index in order:
        rho_i = int(candidates[index, 0])
        theta_i = int(candidates[index, 1])
        theta = float(thetas[theta_i])
        rho = float(rhos[rho_i])
        if _is_image_border(theta, rho, height, width):
            continue
        if any(
            _same_line(theta, rho, prev_theta, prev_rho, theta_tol, rho_tol)
            for prev_theta, prev_rho in chosen
        ):
            continue
        peaks.append((rho_i, theta_i))
        chosen.append((theta, rho))
        if len(peaks) >= MAX_PEAKS:
            break
    return peaks


def line_points_in_image(
    theta: float, rho: float, height: float, width: float
) -> Endpoints | None:
    """Intersect x sin(theta) - y cos(theta) + rho = 0 with the image border.

    Coordinates are centered on the image, matching generate_hough_accumulator.
    Returns two (column, row) endpoints, or None when the line misses the image.
    """
    cx = width / 2.0
    cy = height / 2.0
    sin_t = float(np.sin(theta))
    cos_t = float(np.cos(theta))
    points: list[Point] = []

    if abs(cos_t) > 1e-8:
        for x_centered, col in ((-cx, 0.0), ((width - 1) - cx, width - 1.0)):
            y_centered = (x_centered * sin_t + rho) / cos_t
            row = y_centered + cy
            if -0.5 <= row <= height - 0.5:
                points.append((col, float(row)))

    if abs(sin_t) > 1e-8:
        for y_centered, row in ((-cy, 0.0), ((height - 1) - cy, height - 1.0)):
            x_centered = (y_centered * cos_t - rho) / sin_t
            col = x_centered + cx
            if -0.5 <= col <= width - 0.5:
                points.append((float(col), row))

    unique: list[Point] = []
    for point in points:
        if all(
            float(np.hypot(point[0] - other[0], point[1] - other[1])) > 1.0
            for other in unique
        ):
            unique.append(point)
    if len(unique) < 2:
        return None

    best: Endpoints | None = None
    best_dist = -1.0
    for i, first in enumerate(unique):
        for second in unique[i + 1 :]:
            dist = float(np.hypot(first[0] - second[0], first[1] - second[1]))
            if dist > best_dist:
                best = (first, second)
                best_dist = dist
    return best


def line_finder(
    orig_img: Image, hough_img: Image, hough_threshold: float
) -> NDArray[np.uint8]:
    """
    Detect lines from Hough accumulator and overlay them on the original image.

    Parameters
    ----------
    orig_img : ndarray (H, W) or (H, W, 3)
        Original grayscale or RGB image.
    hough_img : ndarray (rho_bins, theta_bins)
        Hough accumulator.
    hough_threshold : float
        Threshold above which Hough votes are considered strong.

    Returns
    -------
    line_detected_img : ndarray
        Annotated image with detected lines.
    """
    height = float(orig_img.shape[0])
    width = float(orig_img.shape[1])
    n_rho = int(hough_img.shape[0])
    n_theta = int(hough_img.shape[1])
    thetas: FloatArray = hough_thetas(n_theta)
    rhos: FloatArray = hough_rhos(n_rho, hough_rho_max(height, width))

    segments: list[Endpoints] = []
    for rho_i, theta_i in find_hough_peaks(hough_img, hough_threshold, height, width):
        endpoints = line_points_in_image(
            float(thetas[theta_i]), float(rhos[rho_i]), height, width
        )
        if endpoints is None:
            continue
        segments.append(endpoints)

    return render_lines(orig_img, segments, int(height), int(width))
