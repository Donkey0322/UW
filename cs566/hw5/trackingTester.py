"""Track a fixed-size target using a fixed palette and color histogram."""

import csv
import os
from collections.abc import Sequence

import matplotlib.pyplot as plt
import numpy as np
from matplotlib.axes import Axes
from matplotlib.backends.backend_agg import FigureCanvasAgg
from matplotlib.figure import Figure
from numpy.typing import NDArray

from drawBox import draw_box
from typed_io import (
    DataParams,
    GrayImage,
    TrackingParams,
    fit_color_palette,
    nearest_color_indices,
    read_image,
    save_image,
)


def tracking_tester(data_params: DataParams, tracking_params: TrackingParams) -> None:
    """Save original-color annotated PNGs and a CSV of frame locations/scores."""
    if not data_params["frame_ids"]:
        raise ValueError("At least one frame is required.")
    radius, bins = tracking_params["search_radius"], tracking_params["bin_n"]
    if radius < 0 or bins < 1:
        raise ValueError("Require search_radius >= 0 and bin_n >= 1.")
    r = np.asarray(tracking_params["rect"], dtype=np.int64)
    if r.shape != (4,) or min(r[:2]) < 0 or min(r[2:]) < 1:
        raise ValueError("rect must be [x, y, positive width, positive height].")
    os.makedirs(data_params["out_dir"], exist_ok=True)
    palette: NDArray[np.float32] | None = None
    target: NDArray[np.float64] | None = None
    trace_path = os.path.join(data_params["out_dir"], "trajectory.csv")
    with open(trace_path, "w", newline="") as trace:
        writer = csv.writer(trace)
        writer.writerow(["frame", "x", "y", "width", "height", "distance"])
        for i, frame_id in enumerate(data_params["frame_ids"]):
            fname = data_params["genFname"](frame_id)
            img = read_image(os.path.join(data_params["data_dir"], fname))
            if img.ndim == 2:
                img = np.repeat(img[:, :, None], 3, axis=2)
            if img.ndim != 3 or img.shape[2] not in (3, 4):
                raise ValueError("Expected grayscale, RGB, or RGBA frames.")
            img = img[:, :, :3]
            x, y, w, h = (int(value) for value in r)
            if x + w > img.shape[1] or y + h > img.shape[0]:
                raise ValueError("The target rectangle must fit inside every frame.")
            distance = 0.0
            if i == 0:
                indexed, palette = rgb2ind(img[y : y + h, x : x + w], bins)
                counts, _ = np.histogram(indexed, bins=np.arange(bins + 1))
                target = counts.astype(np.float64) / indexed.size
            else:
                assert palette is not None and target is not None
                sx, sy, sw, sh = expand_rect(r, radius, img.shape)
                indexed, _ = rgb2ind(img[sy : sy + sh, sx : sx + sw], palette=palette)
                dx, dy, distance = match_histogram(
                    indexed, target, (w, h), (x - sx, y - sy)
                )
                r = np.array([sx + dx, sy + dy, w, h], dtype=np.int64)
            boxed = draw_box(img, r, (0, 255, 0), thickness=3)
            save_image(os.path.join(data_params["out_dir"], fname), boxed)
            writer.writerow([frame_id, *r.tolist(), f"{distance:.8f}"])
    print(
        f"Tracked {len(data_params['frame_ids'])} frames into {data_params['out_dir']}"
    )


def match_histogram(
    indexed: NDArray[np.int32],
    target: NDArray[np.float64],
    size: tuple[int, int],
    previous: tuple[int, int],
) -> tuple[int, int, float]:
    """Compare every candidate using squared Hellinger histogram distance.

    Summed-area tables compute the exact bin counts of every sliding window
    without allocating a huge (windows x height x width) intermediate array.
    """
    w, h = size
    height, width = int(indexed.shape[0]), int(indexed.shape[1])
    if min(w, h) < 1 or h > height or w > width:
        raise ValueError("The candidate window must fit inside the search image.")
    if target.ndim != 1 or target.size == 0 or not np.isclose(target.sum(), 1):
        raise ValueError("The target histogram must be normalized and nonempty.")
    if np.any(target < 0) or np.any(indexed < 0) or np.any(indexed >= target.size):
        raise ValueError("Invalid histogram probabilities or palette indices.")
    similarity = np.zeros((height - h + 1, width - w + 1), dtype=np.float64)
    for color_index, probability in enumerate(target):
        if probability == 0:
            continue
        integral = np.pad(indexed == color_index, ((1, 0), (1, 0)))
        integral = integral.cumsum(axis=0, dtype=np.int64).cumsum(axis=1)
        counts = (
            integral[h:, w:]
            - integral[:-h, w:]
            - integral[h:, :-w]
            + integral[:-h, :-w]
        )
        similarity += np.sqrt(probability * counts / (w * h))
    best = float(similarity.max())
    # Equal histograms contain no location evidence: prefer the nearest box.
    ys, xs = np.nonzero(np.isclose(similarity, best, rtol=0, atol=1e-12))
    nearest = int(np.argmin((xs - previous[0]) ** 2 + (ys - previous[1]) ** 2))
    return int(xs[nearest]), int(ys[nearest]), max(0.0, 1.0 - best)


def expand_rect(
    rin: Sequence[int] | NDArray[np.int64], amount: int, limits: Sequence[int]
) -> tuple[int, int, int, int]:
    """Expand [x, y, w, h] and clip to image limits (height, width, ...)."""
    x, y, w, h = (int(value) for value in rin)
    height, width = int(limits[0]), int(limits[1])
    xmin, ymin = max(x - amount, 0), max(y - amount, 0)
    xmax, ymax = min(x + w + amount, width), min(y + h + amount, height)
    return xmin, ymin, xmax - xmin, ymax - ymin


def save_annotated_img(fig: Figure) -> NDArray[np.uint8]:
    """Render an existing Matplotlib figure as RGB (provided helper API)."""
    canvas = FigureCanvasAgg(fig)
    canvas.draw()
    return np.asarray(canvas.buffer_rgba(), dtype=np.uint8)[..., :3].copy()


def rgb2ind(
    img: GrayImage,
    n_colors: int = 16,
    palette: NDArray[np.float32] | None = None,
    random_state: int = 0,
) -> tuple[NDArray[np.int32], NDArray[np.float32]]:
    """Provided KMeans quantization, reusing the first ROI palette thereafter.

    Copies inputs before normalization, preserving RGB frames and palettes.
    """
    image = np.array(img, dtype=np.float32, copy=True)
    if image.ndim != 3 or image.shape[2] != 3 or image.size == 0:
        raise ValueError("rgb2ind requires a nonempty RGB image.")
    if image.max() > 1:
        image /= 255
    height, width = int(image.shape[0]), int(image.shape[1])
    pixels = image.reshape(-1, 3)
    if palette is None:
        if not 1 <= n_colors <= len(pixels):
            raise ValueError("n_colors must be between 1 and the ROI pixel count.")
        labels, palette = fit_color_palette(pixels, n_colors, random_state)
    else:
        palette = np.array(palette, dtype=np.float32, copy=True)
        if palette.ndim != 2 or palette.shape[1] != 3 or len(palette) == 0:
            raise ValueError("palette must have shape (K, 3), with K >= 1.")
        if palette.max() > 1:
            palette /= 255
        labels = nearest_color_indices(pixels, palette)
    return labels.reshape(height, width), palette


def show_quantized_image(
    indexed_img: NDArray[np.int32],
    palette: NDArray[np.float32],
    ax: Axes | None = None,
    title: str = "Quantized Image",
) -> None:
    """Optional development visualization; never used in saved tracking frames."""
    colors = np.array(palette, dtype=np.float32, copy=True)
    if colors.max() > 1:
        colors /= 255
    if ax is None:
        _, ax = plt.subplots()
    ax.imshow(colors[indexed_img])  # pyright: ignore[reportUnknownMemberType]
    ax.set_title(title)  # pyright: ignore[reportUnknownMemberType]
    ax.axis("off")  # pyright: ignore[reportUnknownMemberType]
    plt.show()  # pyright: ignore[reportUnknownMemberType]
