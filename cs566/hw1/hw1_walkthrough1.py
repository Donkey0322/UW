# -------------------------------------------------------------------------
# Part 1 - Create a Vincent van Gogh collage
# -------------------------------------------------------------------------

import matplotlib.pyplot as plt
import numpy as np
from numpy.typing import NDArray
from skimage import io

# RGB image: shape (H, W, 3), pixel values in [0, 255]
type RgbImage = NDArray[np.uint8]
# Single color channel: shape (H, W)
type Channel = NDArray[np.uint8]


def hw1_walkthrough1() -> None:
    # Load the image "Vincent_van_Gogh.png" into memory
    img: RgbImage = io.imread("Vincent_van_Gogh.png")

    # Note the image type, shape, and range of values
    # print(type(img))   # <class 'numpy.ndarray'>
    # print(img.shape)   # (1026, 827, 3)
    # print(img.dtype)   # uint8
    # print(img.max())   # 255  (pixel values live in [0, 255])

    # Display the image
    # plt.figure()
    # plt.imshow(img)
    # plt.title("Original Image")

    # Separate the image into three color channels and store each channel into
    # a new image
    red_channel: Channel = img[:, :, 0]
    red_image: RgbImage = np.zeros_like(img)
    red_image[:, :, 0] = red_channel
    # plt.figure()
    # plt.imshow(red_image)
    # plt.title("Red image")

    green_image: RgbImage = np.zeros_like(img)
    green_image[:, :, 1] = img[:, :, 1]

    blue_image: RgbImage = np.zeros_like(img)
    blue_image[:, :, 2] = img[:, :, 2]

    # Create a 1 x 4 image collage in the following arrangement
    #
    # original image | red channel | green channel  | blue channel
    collage_1x4: RgbImage = np.concatenate(  # noqa: F841
        (img, red_image, green_image, blue_image), axis=1
    )
    # plt.figure()
    # plt.imshow(collage_1x4)
    # plt.title("1 x 4 collage")

    # Create a 2 x 2 image collage in the following arrangement
    #
    # original image | red channel
    # green channel  | blue channel
    top_row: RgbImage = np.concatenate((img, red_image), axis=1)
    bottom_row: RgbImage = np.concatenate((green_image, blue_image), axis=1)
    collage_2x2: RgbImage = np.concatenate((top_row, bottom_row), axis=0)

    plt.figure()
    plt.imshow(collage_2x2)
    plt.title("2 x 2 collage")

    # Save the collage as collage.png
    io.imsave("collage.png", collage_2x2)

    # plt.show()
