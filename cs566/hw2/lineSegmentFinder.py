import matplotlib.pyplot as plt
import numpy as np
from matplotlib.backends.backend_agg import FigureCanvasAgg
from skimage.color import gray2rgb, rgb2gray
from skimage.feature import canny

from generateHoughAccumulator import hough_rho_max, hough_rhos, hough_thetas
from lineFinder import find_hough_peaks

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


def canny_edges(image):
    """Binary edges for the line pipeline. Color images are converted first."""
    gray = image if image.ndim == 2 else rgb2gray(image)
    return canny(gray, sigma=CANNY_SIGMA)


def _segments_along_line(x, y, theta, rho):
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

    segments = []
    for start, end in zip(starts, ends):
        span = float(t[end - 1] - t[start])
        count = int(end - start)
        if span < MIN_SEGMENT_LENGTH_PX or count < MIN_SEGMENT_POINTS:
            continue
        if count < MIN_POINT_DENSITY * span:
            continue
        segments.append((float(t[start]), float(t[end - 1])))
    return segments


def _point_at(theta, rho, t, cx, cy):
    # Point = rho * normal + t * direction, then shift back to image coordinates.
    x = -rho * np.sin(theta) + t * np.cos(theta)
    y = rho * np.cos(theta) + t * np.sin(theta)
    return x + cx, y + cy


def line_segment_finder(orig_img, hough_img, hough_threshold):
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
    # Ensure image is RGB
    if orig_img.ndim == 2:
        img_rgb = gray2rgb(orig_img)
    else:
        img_rgb = orig_img.copy()

    fig, ax = plt.subplots()
    ax.imshow(img_rgb)
    ax.set_axis_off()

    height, width = orig_img.shape[:2]
    n_rho, n_theta = hough_img.shape
    thetas = hough_thetas(n_theta)
    rhos = hough_rhos(n_rho, hough_rho_max(height, width))

    edge = canny_edges(orig_img)
    rows, cols = np.nonzero(edge)
    x = cols.astype(np.float64) - width / 2.0
    y = rows.astype(np.float64) - height / 2.0
    cx = width / 2.0
    cy = height / 2.0

    for rho_i, theta_i in find_hough_peaks(hough_img, hough_threshold, height, width):
        theta = thetas[theta_i]
        rho = rhos[rho_i]
        for t0, t1 in _segments_along_line(x, y, theta, rho):
            col0, row0 = _point_at(theta, rho, t0, cx, cy)
            col1, row1 = _point_at(theta, rho, t1, cx, cy)
            ax.plot([col0, col1], [row0, row1], color="red", linewidth=2)

    ax.set_xlim(-0.5, width - 0.5)
    ax.set_ylim(height - 0.5, -0.5)

    # Figure.canvas is typed as FigureCanvasBase, which has no buffer_rgba.
    # The Agg canvas (and the macOS canvas, which subclasses it) does.
    canvas = fig.canvas
    if not isinstance(canvas, FigureCanvasAgg):
        raise TypeError("figure canvas has no RGBA buffer")
    canvas.draw()
    line_detected_img = np.array(canvas.buffer_rgba())[..., 0:3]
    plt.close(fig)

    return line_detected_img
