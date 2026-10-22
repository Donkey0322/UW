import matplotlib.pyplot as plt
import numpy as np
from matplotlib.backends.backend_agg import FigureCanvasAgg


def show_correspondence(orig_img, warped_img, src_pts_nx2, dest_pts_nx2):

    n = src_pts_nx2.shape[0]

    Hs, Ws, _ = orig_img.shape
    Hd, Wd, _ = warped_img.shape

    middle_space = 10
    H = max(Hs, Hd)
    W = Ws + middle_space + Wd
    result_img = np.zeros((H, W, orig_img.shape[2]), dtype=np.uint8)

    offset_s = [0, (H - Hs) // 2]
    offset_d = [Ws + middle_space, (H - Hd) // 2]

    result_img[offset_s[1] : offset_s[1] + Hs, offset_s[0] : offset_s[0] + Ws, :] = (
        orig_img
    )
    result_img[offset_d[1] : offset_d[1] + Hd, offset_d[0] : offset_d[0] + Wd, :] = (
        warped_img
    )

    fig, ax = plt.subplots()
    ax.imshow(result_img)

    for i in range(n):
        xs = offset_s[0] + src_pts_nx2[i, 0]
        ys = offset_s[1] + src_pts_nx2[i, 1]
        xd = offset_d[0] + dest_pts_nx2[i, 0]
        yd = offset_d[1] + dest_pts_nx2[i, 1]
        ax.plot([xs, xd], [ys, yd], linewidth=3, color="r")

    plt.show()

    # Matplotlib 3.11 restores a plain FigureCanvasBase after the window
    # closes, and that canvas has no buffer_rgba. Render with Agg instead.
    canvas = FigureCanvasAgg(fig)
    canvas.draw()
    result_img = np.array(canvas.buffer_rgba())[..., 0:3]
    plt.close(fig)

    return result_img
