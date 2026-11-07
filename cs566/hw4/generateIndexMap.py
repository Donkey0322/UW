import numpy as np
from numpy.typing import NDArray

from typed_io import FloatImage, GrayStack, IndexMap, as_float, convolve_same


def _moving_sum(volume: NDArray[np.float64], half_window: int) -> NDArray[np.float64]:
    """Sum each slice over a centered (2 * half_window + 1) square."""
    if half_window <= 0:
        return volume

    padded = np.pad(
        volume,
        ((half_window, half_window), (half_window, half_window), (0, 0)),
        mode="symmetric",
    )
    integral = np.cumsum(np.cumsum(padded, axis=0), axis=1)
    integral = np.pad(integral, ((1, 0), (1, 0), (0, 0)), mode="constant")
    k = 2 * half_window + 1
    return (
        integral[k:, k:, :]
        - integral[:-k, k:, :]
        - integral[k:, :-k, :]
        + integral[:-k, :-k, :]
    )


def generate_index_map(gray_stack: GrayStack, w_size: int) -> IndexMap:
    height = int(gray_stack.shape[0])
    width = int(gray_stack.shape[1])
    n_layers = int(gray_stack.shape[2])

    # Compute the focus measure -- the sum-modified laplacian
    #
    # horizontal Laplacian kernel
    kx: NDArray[np.float64] = np.array(
        [[0.25, 0.0, 0.25], [1.0, -3.0, 1.0], [0.25, 0.0, 0.25]],
        dtype=np.float64,
    )
    ky = kx.T  # vertical version

    # horizontal and vertical Laplacian responses
    lx: FloatImage = np.zeros((height, width, n_layers), dtype=np.float64)
    ly: FloatImage = np.zeros((height, width, n_layers), dtype=np.float64)
    for layer in range(n_layers):
        gray = as_float(gray_stack[:, :, layer])
        lx[:, :, layer] = convolve_same(gray, kx)
        ly[:, :, layer] = convolve_same(gray, ky)

    # sum-modified Laplacian
    sml = (np.abs(lx) ** 2) + (np.abs(ly) ** 2)
    # can also use the absolute value itself
    # this is probably more well-known
    # sml = np.abs(lx) + np.abs(ly)

    # The per-pixel focus measure is noisy. Average it over a local window
    # before picking a layer. A sum has the same argmax as a mean.
    smoothed = _moving_sum(sml, w_size)
    # 0-based index of the sharpest layer. Do not rescale: challenge1b
    # uses these values to address the stack.
    return np.argmax(smoothed, axis=2).astype(np.int32)
