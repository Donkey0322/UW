import cv2
import numpy as np
from numpy.typing import NDArray

from typed_io import ColorImage

type SiftPoints = NDArray[np.float32]


def _to_gray(image: ColorImage) -> NDArray[np.uint8]:
    gray = np.asarray(cv2.cvtColor(image, cv2.COLOR_RGB2GRAY))
    if np.issubdtype(image.dtype, np.floating):
        gray = gray * 255
    return gray.astype(np.uint8)


def gen_sift_matches(
    imgs: ColorImage, imgd: ColorImage
) -> tuple[SiftPoints, SiftPoints]:
    gray_s = _to_gray(imgs)
    gray_d = _to_gray(imgd)

    # Compute SIFT keypoints and descriptors
    sift = cv2.SIFT.create()
    # Each keypoint has attributes: pt (x,y), size (scale), angle (orientation)
    frames_s, descriptors_s = sift.detectAndCompute(gray_s, None)
    frames_d, descriptors_d = sift.detectAndCompute(gray_d, None)
    if len(frames_s) == 0 or len(frames_d) == 0:
        empty = np.zeros((0, 2), dtype=np.float32)
        return empty, empty

    # Match descriptors using a brute-force matcher
    matcher = cv2.BFMatcher(cv2.NORM_L2, crossCheck=True)
    matches = matcher.match(descriptors_s, descriptors_d)
    matches = sorted(matches, key=lambda match: match.distance)

    # Extract matched points. xs and xd are nx2 matrices.
    xs = np.array([frames_s[match.queryIdx].pt for match in matches], dtype=np.float32)
    xd = np.array([frames_d[match.trainIdx].pt for match in matches], dtype=np.float32)
    return xs, xd
