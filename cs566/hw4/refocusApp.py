import matplotlib.pyplot as plt
import numpy as np

# Extra axes margin, in pixels, so a click can land outside the photo
# while still hitting the axes. ginput ignores clicks that miss the axes.
_OUTSIDE_MARGIN = 40
_FRAME_PAUSE_SEC = 0.04


def _rgb_frame(rgb_stack, index):
    start = 3 * int(index)
    return rgb_stack[:, :, start : start + 3]


def _layer_at(depth_map, x, y):
    """Focus layer under data coordinate (x, y), or None if outside."""
    height, width = depth_map.shape[:2]
    col = int(np.rint(x))
    row = int(np.rint(y))
    if not (0 <= col < width and 0 <= row < height):
        return None
    layer = np.asarray(depth_map[row, col]).reshape(-1)[0]
    return int(layer)


def _show_frame(ax, frame):
    artist = ax.imshow(frame)
    height, width = frame.shape[:2]
    ax.set_xlim(-0.5 - _OUTSIDE_MARGIN, width - 0.5 + _OUTSIDE_MARGIN)
    ax.set_ylim(height - 0.5 + _OUTSIDE_MARGIN, -0.5 - _OUTSIDE_MARGIN)
    return artist


def refocus_app(rgb_stack, depth_map):
    depth_map = np.asarray(depth_map)
    n_layers = rgb_stack.shape[2] // 3
    current = n_layers // 2

    plt.ion()
    fig, ax = plt.subplots()
    ax.set_facecolor("0.85")
    ax.set_xticks([])
    ax.set_yticks([])
    ax.set_title("Click a point to refocus. Click outside the image to quit.")
    artist = _show_frame(ax, _rgb_frame(rgb_stack, current))
    fig.canvas.draw()

    while True:
        clicks = plt.ginput(1, timeout=-1, show_clicks=False)
        if not clicks:
            break
        layer = _layer_at(depth_map, clicks[0][0], clicks[0][1])
        if layer is None:
            break
        layer = min(max(layer, 0), n_layers - 1)

        step = 1 if layer >= current else -1
        for index in range(current + step, layer + step, step):
            artist.remove()
            artist = _show_frame(ax, _rgb_frame(rgb_stack, index))
            fig.canvas.draw_idle()
            plt.pause(_FRAME_PAUSE_SEC)
        current = layer

    plt.ioff()
    plt.close(fig)
