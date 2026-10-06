import numpy as np
from numpy.typing import NDArray

from generateHoughAccumulator import (
    FloatArray,
    Image,
    hough_rho_max,
    hough_rhos,
    hough_thetas,
)
from lineFinder import find_hough_peaks
from typed_io import Endpoints, detect_canny, render_lines, to_gray

# Same Canny settings used to build the accumulator in challenge1a.
CANNY_SIGMA = 1.5

# A pixel supports a line when its rho is within this many pixels of the peak.
INLIER_TOL_PX = 3.0
# Break a line where consecutive inliers are farther apart than this.
SEGMENT_GAP_PX = 22.0
MIN_SEGMENT_LENGTH_PX = 40.0
MIN_SEGMENT_POINTS = 25
# Reject a span that is mostly empty even if its endpoints are inliers.
MIN_POINT_DENSITY = 0.3

type BoolImage = NDArray[np.bool_]
type Span = tuple[float, float]


def canny_edges(image: Image) -> BoolImage:
    """Binary edges for the line pipeline. Color images are converted first."""
    if image.ndim == 2:
        return detect_canny(image, CANNY_SIGMA)
    return detect_canny(to_gray(image), CANNY_SIGMA)


def _segments_along_line(
    x: FloatArray, y: FloatArray, theta: float, rho: float
) -> list[Span]:
    """Return (t_start, t_end) spans of contiguous inliers along one line.

    t is the coordinate along the line direction (cos theta, sin theta),
    in the same centered frame as the accumulator.
    """
    rho_hat = y * np.cos(theta) - x * np.sin(theta)
    inliers = np.abs(rho_hat - rho) <= INLIER_TOL_PX
    if int(inliers.sum()) < MIN_SEGMENT_POINTS:
        return []

    t = x[inliers] * np.cos(theta) + y[inliers] * np.sin(theta)
    t.sort()
    cuts = np.flatnonzero(np.diff(t) > SEGMENT_GAP_PX)
    starts = np.concatenate(([0], cuts + 1))
    ends = np.concatenate((cuts + 1, [t.size]))

    segments: list[Span] = []
    for start, end in zip(starts, ends, strict=True):
        span = float(t[end - 1] - t[start])
        count = int(end - start)
        if span < MIN_SEGMENT_LENGTH_PX or count < MIN_SEGMENT_POINTS:
            continue
        if count < MIN_POINT_DENSITY * span:
            continue
        segments.append((float(t[start]), float(t[end - 1])))
    return segments


def _point_at(
    theta: float, rho: float, t: float, cx: float, cy: float
) -> tuple[float, float]:
    # Point = rho * normal + t * direction, then shift back to image coordinates.
    x = -rho * np.sin(theta) + t * np.cos(theta)
    y = rho * np.cos(theta) + t * np.sin(theta)
    return float(x + cx), float(y + cy)


def line_segment_finder(
    orig_img: Image, hough_img: Image, hough_threshold: float
) -> NDArray[np.uint8]:
    """
    Detect line segments from Hough accumulator and draw them on the original image.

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
    cropped_line_img : ndarray
        Annotated image with detected line segments.
    """
    height = float(orig_img.shape[0])
    width = float(orig_img.shape[1])
    n_rho = int(hough_img.shape[0])
    n_theta = int(hough_img.shape[1])
    thetas = hough_thetas(n_theta)
    rhos = hough_rhos(n_rho, hough_rho_max(height, width))

    edge = canny_edges(orig_img)
    rows, cols = np.nonzero(edge)
    x = cols.astype(np.float64) - width / 2.0
    y = rows.astype(np.float64) - height / 2.0
    cx = width / 2.0
    cy = height / 2.0

    segments: list[Endpoints] = []
    for rho_i, theta_i in find_hough_peaks(hough_img, hough_threshold, height, width):
        theta = float(thetas[theta_i])
        rho = float(rhos[rho_i])
        for t0, t1 in _segments_along_line(x, y, theta, rho):
            segments.append(
                (
                    _point_at(theta, rho, t0, cx, cy),
                    _point_at(theta, rho, t1, cx, cy),
                )
            )

    return render_lines(orig_img, segments, int(height), int(width))
