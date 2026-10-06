import numpy as np
from numpy.typing import NDArray

from generateHoughAccumulator import (
    FloatArray,
    Image,
    hough_rho_max,
    hough_rhos,
    hough_thetas,
)
from lineFinder import find_hough_peaks, line_points_in_image
from typed_io import Endpoints, render_lines

# A sample supports a line when the original image has an edge this close to it.
INLIER_TOL_PX = 3.0
# Break a line where consecutive supporting samples are farther apart than this.
SEGMENT_GAP_PX = 22.0
MIN_SEGMENT_LENGTH_PX = 40.0
MIN_SEGMENT_POINTS = 25
# Reject a span that is mostly empty even if its endpoints are supported.
MIN_POINT_DENSITY = 0.3
# Original-image gradient, in gray levels per pixel, required to keep a sample.
GRADIENT_MIN = 12.0
# Gradient must point along the line normal. 1 is a perfect match.
NORMAL_ALIGNMENT = 0.7

type Span = tuple[float, float]


def _gray(image: Image) -> FloatArray:
    """Luminance of the original image. Color is averaged; nothing is filtered."""
    values = np.asarray(image, dtype=np.float64)
    if values.ndim == 2:
        return values
    return values[..., :3].mean(axis=2)


def _sample(
    field: FloatArray, cols: FloatArray, rows: FloatArray
) -> tuple[FloatArray, NDArray[np.bool_]]:
    """Bilinear sample. Samples outside the image are marked not inside."""
    height, width = field.shape
    c0 = np.floor(cols).astype(np.int32)
    r0 = np.floor(rows).astype(np.int32)
    inside = (c0 >= 0) & (r0 >= 0) & (c0 + 1 < width) & (r0 + 1 < height)
    sampled = np.zeros(cols.shape, dtype=np.float64)
    if not bool(inside.any()):
        return sampled, inside
    wc = cols[inside] - c0[inside]
    wr = rows[inside] - r0[inside]
    r0i = r0[inside]
    c0i = c0[inside]
    v00 = field[r0i, c0i]
    v01 = field[r0i, c0i + 1]
    v10 = field[r0i + 1, c0i]
    v11 = field[r0i + 1, c0i + 1]
    sampled[inside] = (
        v00 * (1.0 - wr) * (1.0 - wc)
        + v01 * (1.0 - wr) * wc
        + v10 * wr * (1.0 - wc)
        + v11 * wr * wc
    )
    return sampled, inside


def _spans_from_support(t_support: FloatArray) -> list[Span]:
    """Return (t_start, t_end) spans of contiguous support along one line."""
    if int(t_support.size) < MIN_SEGMENT_POINTS:
        return []

    t = np.sort(t_support)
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


def _support_along_line(
    gx: FloatArray,
    gy: FloatArray,
    theta: float,
    rho: float,
    height: float,
    width: float,
) -> FloatArray:
    """Parameters t where the original image has an edge along this line."""
    endpoints = line_points_in_image(theta, rho, height, width)
    if endpoints is None:
        return np.zeros(0, dtype=np.float64)

    cx = width / 2.0
    cy = height / 2.0
    (col0, row0), (col1, row1) = endpoints
    t0 = (col0 - cx) * np.cos(theta) + (row0 - cy) * np.sin(theta)
    t1 = (col1 - cx) * np.cos(theta) + (row1 - cy) * np.sin(theta)
    if t1 < t0:
        t0, t1 = t1, t0
    count = int(np.floor(t1 - t0)) + 1
    t_values = t0 + np.arange(count, dtype=np.float64)

    sin_t = float(np.sin(theta))
    cos_t = float(np.cos(theta))
    # normal = (-sin, cos), direction = (cos, sin), matching the accumulator.
    x = -rho * sin_t + t_values * cos_t
    y = rho * cos_t + t_values * sin_t
    supported = np.zeros(count, dtype=bool)
    for offset in np.arange(-INLIER_TOL_PX, INLIER_TOL_PX + 1.0, 1.0):
        cols = x + (-sin_t) * offset + cx
        rows = y + cos_t * offset + cy
        gx_s, inside_x = _sample(gx, cols, rows)
        gy_s, inside_y = _sample(gy, cols, rows)
        inside = inside_x & inside_y
        magnitude = np.hypot(gx_s, gy_s)
        alignment = np.abs(-gx_s * sin_t + gy_s * cos_t) / np.maximum(magnitude, 1e-6)
        supported |= (
            inside & (magnitude >= GRADIENT_MIN) & (alignment >= NORMAL_ALIGNMENT)
        )
    return t_values[supported]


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

    gray = _gray(orig_img)
    grad_y, grad_x = np.gradient(gray)
    gy = np.asarray(grad_y, dtype=np.float64)
    gx = np.asarray(grad_x, dtype=np.float64)
    cx = width / 2.0
    cy = height / 2.0

    segments: list[Endpoints] = []
    for rho_i, theta_i in find_hough_peaks(hough_img, hough_threshold, height, width):
        theta = float(thetas[theta_i])
        rho = float(rhos[rho_i])
        for t0, t1 in _spans_from_support(
            _support_along_line(gx, gy, theta, rho, height, width)
        ):
            segments.append(
                (
                    _point_at(theta, rho, t0, cx, cy),
                    _point_at(theta, rho, t1, cx, cy),
                )
            )

    return render_lines(orig_img, segments, int(height), int(width))
