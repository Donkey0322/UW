import numpy as np
from scipy.signal import convolve2d
from skimage import img_as_float


def _moving_sum(volume, half_window):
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


def generate_index_map(gray_stack, w_size):
    H, W, N = gray_stack.shape

    # Compute the focus measure -- the sum-modified laplacian
    #
    # horizontal Laplacian kernel
    Kx = np.array([[0.25, 0, 0.25],
                   [1,   -3,  1],
                   [0.25, 0, 0.25]])
    Ky = Kx.T   # vertical version

    # horizontal and vertical Laplacian responses
    Lx = np.zeros((H, W, N))
    Ly = np.zeros((H, W, N))
    for n in range(N):
        I = img_as_float(gray_stack[:, :, n])
        Lx[:, :, n] = convolve2d(I, Kx, mode="same", boundary="symm")
        Ly[:, :, n] = convolve2d(I, Ky, mode="same", boundary="symm")

    # sum-modified Laplacian
    SML = (np.abs(Lx) ** 2) + (np.abs(Ly) ** 2)
    # can also use the absolute value itself
    # this is probably more well-known
    # SML = np.abs(Lx) + np.abs(Ly)

    # The per-pixel focus measure is noisy. Average it over a local window
    # before picking a layer. A sum has the same argmax as a mean.
    smoothed = _moving_sum(SML, int(w_size))
    # 0-based index of the sharpest layer. Do not rescale: challenge1b
    # uses these values to address the stack.
    index_map = np.argmax(smoothed, axis=2).astype(np.int32)
    return index_map
