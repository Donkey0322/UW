# pyright: reportUnknownMemberType=false

import matplotlib.pyplot as plt
import numpy as np

from typed_io import ColorImage, Points


def get_points_from_user(
    img: ColorImage, npts: int, message: str | None = None
) -> Points:
    _fig, ax = plt.subplots()
    _ = ax.imshow(img)
    if message is not None:
        manager = _fig.canvas.manager
        if manager is not None:
            manager.set_window_title(message)

    # ginput allows user to click 'npts' points on the image
    pts = plt.ginput(npts, timeout=-1)
    plt.close(_fig)

    return np.asarray(pts, dtype=np.float64)
