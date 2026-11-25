from collections.abc import Sequence

import cv2
import matplotlib.pyplot as plt
import numpy as np
from matplotlib.backends.backend_agg import FigureCanvasAgg
from numpy.typing import NDArray

from typed_io import GrayImage, normalized_correlation


def compute_flow(
    img1: GrayImage,
    img2: GrayImage,
    search_radius: int,
    template_radius: int,
    grid_MN: Sequence[int],
) -> NDArray[np.uint8]:
    """Overlay template-matching flow on img1; radii are in image pixels.

    search_radius is the half size of the extracted search window, so a
    complete template can move at most search_radius - template_radius pixels.
    """
    if img1.ndim != 2 or img2.ndim != 2:
        raise ValueError("Optical flow requires two grayscale images.")
    if template_radius < 0 or search_radius < template_radius:
        raise ValueError("Require search_radius >= template_radius >= 0.")
    if len(grid_MN) != 2 or min(grid_MN) < 1:
        raise ValueError("grid_MN must contain two positive grid dimensions.")

    height, width = int(img1.shape[0]), int(img1.shape[1])
    t = template_radius
    if min(height, width) < 2 * t + 1:
        raise ValueError("The template must fit inside the image.")
    if img2.shape != img1.shape:
        img2 = np.asarray(
            cv2.resize(img2.astype(np.float64), (width, height)), dtype=np.float64
        )

    # Keep full search windows away from unreliable image borders when possible.
    # On small images, center the grid and allow clipped search windows.
    rows, cols = grid_MN
    margin_y = min(search_radius, (height - 1) // 2)
    margin_x = min(search_radius, (width - 1) // 2)
    grid_y = np.rint(np.linspace(margin_y, height - margin_y - 1, rows)).astype(int)
    grid_x = np.rint(np.linspace(margin_x, width - margin_x - 1, cols)).astype(int)
    u = np.zeros((rows, cols), dtype=np.float64)
    v = np.zeros((rows, cols), dtype=np.float64)

    for i in range(rows):
        for j in range(cols):
            row, col = int(grid_y[i]), int(grid_x[j])
            template = img1[row - t : row + t + 1, col - t : col + t + 1]
            # A constant patch provides no correlation evidence for motion.
            if np.ptp(template) == 0:
                continue
            sy, sx = max(0, row - search_radius), max(0, col - search_radius)
            ey = min(height, row + search_radius + 1)
            ex = min(width, col + search_radius + 1)
            search_area = img2[sy:ey, sx:ex]
            corr_map = normalized_correlation(search_area, template)
            peak_y, peak_x = np.unravel_index(np.argmax(corr_map), corr_map.shape)
            # Correlation indices locate the template's top-left corner.
            u[i, j] = sx + int(peak_x) + t - col
            v[i, j] = sy + int(peak_y) + t - row

    fig, ax = plt.subplots()
    ax.imshow(img1, cmap="gray")  # pyright: ignore[reportUnknownMemberType]
    # angles='xy' respects the image's downward-positive y axis.
    ax.quiver(  # pyright: ignore[reportUnknownMemberType]
        grid_x,
        grid_y,
        u,
        v,
        angles="xy",
        scale_units="xy",
        scale=1,
        color="y",
        linewidth=1.3,
    )
    canvas = FigureCanvasAgg(fig)
    canvas.draw()
    result = np.asarray(canvas.buffer_rgba(), dtype=np.uint8)[..., :3].copy()
    plt.close(fig)
    return result
