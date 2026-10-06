import numpy as np
from numpy.typing import NDArray

from typed_io import (
    LiveFigure,
    harris_corners,
    jet_colors,
    labels_to_rgb,
    read_image,
    to_gray,
)


def demo_python_tricks_fun() -> None:
    # Load labeled image
    threeboxes = read_image("labeled_three_boxes.png")

    # Generate colors from the jet colormap
    n_labels = int(threeboxes.max()) + 1
    colors = jet_colors(n_labels)

    # 'color' the labeled image
    rgb_img = labels_to_rgb(threeboxes, colors)

    # Show the labeled image
    fig1 = LiveFigure()
    fig1.imshow(rgb_img)

    # Convert to grayscale for corner detection
    gray_img = to_gray(rgb_img)
    corners = harris_corners(gray_img)

    # Annotate corners
    fig1.plot(corners[:, 1], corners[:, 0], "ws", markerfacecolor="w")
    fig1.show()

    # Draw lines on the image
    loopxy = np.array([[31, 130], [31, 31], [390, 31], [390, 130], [31, 130]])
    for i in range(1, len(loopxy)):
        fig1.plot(
            loopxy[i - 1 : i + 1, 0],
            loopxy[i - 1 : i + 1, 1],
            linewidth=4,
            color="g",
        )

    # Save the annotated image using helper
    annotated_img = save_annotated_img(fig1)

    # Compare sizes
    print("Annotated:", annotated_img.shape)
    print("RGB img:", rgb_img.shape)

    # Display saved annotated image
    saved = LiveFigure()
    saved.imshow(annotated_img)
    saved.show()


def save_annotated_img(fig: LiveFigure) -> NDArray[np.uint8]:
    """
    Save a matplotlib figure with annotations as an image.
    """
    return fig.to_array()


if __name__ == "__main__":
    demo_python_tricks_fun()
