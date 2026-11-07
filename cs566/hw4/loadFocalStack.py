import glob
import os

import numpy as np
from skimage import color, io


def _frame_number(path):
    stem = os.path.splitext(os.path.basename(path))[0]
    digits = "".join(ch for ch in stem if ch.isdigit())
    return int(digits)


def load_focal_stack(focal_stack_dir):
    # Lexical order is frame1, frame10, frame11, ... so sort by the number
    # in the filename. The index map later treats axis 2 as focus order.
    paths = sorted(
        glob.glob(os.path.join(focal_stack_dir, "*.jpg")),
        key=_frame_number,
    )
    rgb_images = [io.imread(path) for path in paths]

    # (H, W, 3N): image i occupies channels [3*i, 3*i+3).
    rgb_stack = np.concatenate(rgb_images, axis=2)
    # (H, W, N): one grayscale plane per focus setting.
    gray_stack = np.stack([color.rgb2gray(img) for img in rgb_images], axis=2)

    return rgb_stack, gray_stack
