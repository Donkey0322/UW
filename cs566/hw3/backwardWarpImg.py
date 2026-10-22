import numpy as np
from scipy.ndimage import map_coordinates

from applyHomography import apply_homography
from typed_io import BoolMask, ColorImage, FloatImage, Homography


def backward_warp_img(
    src_img: ColorImage,
    resultToSrc_H: Homography,
    dest_canvas_width_height: tuple[int, int],
) -> tuple[BoolMask, FloatImage]:
    src_height = int(src_img.shape[0])
    src_width = int(src_img.shape[1])
    src_channels = int(src_img.shape[2])
    dest_width = dest_canvas_width_height[0]
    dest_height = dest_canvas_width_height[1]

    result_img = np.zeros((dest_height, dest_width, src_channels))
    mask = np.zeros((dest_height, dest_width), dtype=bool)

    # this is the overall region covered by result_img
    dest_X, dest_Y = np.meshgrid(
        np.arange(1, dest_width + 1), np.arange(1, dest_height + 1)
    )

    # map result_img region to src_img coordinate system using the given homography
    src_pts = apply_homography(
        resultToSrc_H,
        np.column_stack([dest_X.ravel(), dest_Y.ravel()]).astype(np.float64),
    )
    src_X = src_pts[:, 0].reshape(dest_height, dest_width)
    src_Y = src_pts[:, 1].reshape(dest_height, dest_width)

    # ---------------------------
    # START ADDING YOUR CODE HERE
    # ---------------------------

    # dest_X/dest_Y are 1-based, so source coordinates are 1-based as well.
    mask = (src_X >= 1) & (src_X <= src_width) & (src_Y >= 1) & (src_Y <= src_height)

    # map_coordinates is 0-based and takes (row, col) = (y, x).
    sample_coords = np.stack([src_Y - 1, src_X - 1], axis=0)
    for channel in range(src_channels):
        result_img[:, :, channel] = map_coordinates(
            src_img[:, :, channel],
            sample_coords,
            order=1,
            mode="constant",
            cval=0.0,
        )
    result_img[~mask] = 0

    # ---------------------------
    # END YOUR CODE HERE
    # ---------------------------

    return mask, result_img
