import numpy as np

from typed_io import (
    PanelGrid,
    detect_canny,
    gaussian_blur,
    read_image,
    sobel_magnitude,
    to_gray,
)


def hw2_walkthrough1() -> None:
    # -----------------------
    # Image processing: convolution, Gaussian smoothing
    # -----------------------

    # Read image
    img = read_image("flower.png")

    grid = PanelGrid(2, 2, (10.0, 10.0))
    grid.show(0, img, "Original")

    # Apply Gaussian blur with three different sigmas
    sigma_list = [6, 12, 24]
    for i, sigma in enumerate(sigma_list):
        # Kernel size rule of thumb: k ~ 2*pi*sigma
        k = int(np.ceil(2 * np.pi * sigma))

        # Apply Gaussian filter
        blur_img = gaussian_blur(
            img, sigma=float(sigma), truncate=(k / (2 * sigma)), channel_axis=2
        )
        grid.show(i + 1, blur_img, f"σ = {sigma}")

    grid.save("blur_flowers.png")

    # -----------------------
    # Edge detection
    # -----------------------

    # Read color image
    img = read_image("hello.png")

    grid = PanelGrid(2, 2, (10.0, 10.0))
    grid.show(0, img, "Color Image")

    # Convert to grayscale
    gray_img = to_gray(img)
    grid.show(1, gray_img, "Grayscale Image", cmap="gray")

    # Sobel edge detection
    thresh_sobel = 0.1
    edge_sobel = sobel_magnitude(gray_img) > thresh_sobel
    grid.show(2, edge_sobel, "Sobel Edge Detection", cmap="gray")

    # Canny edge detection
    edge_canny = detect_canny(gray_img, sigma=1.0)
    grid.show(3, edge_canny, "Canny Edge Detection", cmap="gray")

    grid.save("hello_edges.png")
