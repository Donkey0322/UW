# pyright: reportUnknownMemberType=false

import matplotlib.pyplot as plt
import numpy as np

from typed_io import BgrImage, Points, render_figure


def show_correspondence(
    orig_img: BgrImage,
    warped_img: BgrImage,
    src_pts_nx2: Points,
    dest_pts_nx2: Points,
) -> BgrImage:
    n = src_pts_nx2.shape[0]

    height_s = int(orig_img.shape[0])
    width_s = int(orig_img.shape[1])
    height_d = int(warped_img.shape[0])
    width_d = int(warped_img.shape[1])

    middle_space = 10
    canvas_height = max(height_s, height_d)
    canvas_width = width_s + middle_space + width_d
    result_img = np.zeros((canvas_height, canvas_width, 3), dtype=np.uint8)

    offset_s = [0, (canvas_height - height_s) // 2]
    offset_d = [width_s + middle_space, (canvas_height - height_d) // 2]

    result_img[
        offset_s[1] : offset_s[1] + height_s, offset_s[0] : offset_s[0] + width_s, :
    ] = orig_img
    result_img[
        offset_d[1] : offset_d[1] + height_d, offset_d[0] : offset_d[0] + width_d, :
    ] = warped_img

    fig, ax = plt.subplots()
    _ = ax.imshow(result_img)

    for i in range(n):
        xs = offset_s[0] + src_pts_nx2[i, 0]
        ys = offset_s[1] + src_pts_nx2[i, 1]
        xd = offset_d[0] + dest_pts_nx2[i, 0]
        yd = offset_d[1] + dest_pts_nx2[i, 1]
        _ = ax.plot([xs, xd], [ys, yd], linewidth=3, color="r")

    plt.show()
    rendered = render_figure(fig)
    plt.close(fig)
    return rendered
