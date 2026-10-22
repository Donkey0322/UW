import sys
from collections.abc import Callable
from pathlib import Path

import cv2
import numpy as np
from numpy.typing import NDArray

from applyHomography import apply_homography
from backwardWarpImg import backward_warp_img
from blendImagePair import blend_image_pair
from computeHomography import compute_homography
from genSIFTMatches import gen_sift_matches
from getPointsFromUser import get_points_from_user
from runRANSAC import run_ransac
from showCorrespondence import show_correspondence
from signAcademicPolicy import sign_academic_honesty_policy
from stitchImg import stitch_img
from typed_io import read_bgr

# --------------------------------------------------------------------------
# Main entry point
# --------------------------------------------------------------------------


def run_hw3(*args: str) -> None:
    """
    run_hw3 is the 'main' interface that lists and runs the registered functions.

    Usage:
    run_hw3()                   : list all registered functions
    run_hw3('function_name')    : execute a specific test
    run_hw3('all')              : execute all registered functions

    Note that this file also serves as the specifications for the functions
    you are asked to implement. In some cases, your submissions will be autograded.
    Thus, it is critical that you adhere to all the specified function signatures.

    Before your submssion, make sure you can run runHw3('all')
    without any error.
    """

    fun_handles: dict[str, Callable[[], None]] = {
        "honesty": honesty,
        "debug1": debug1,
        "challenge1a": challenge1a,
        "challenge1b": challenge1b,
        "challenge1c": challenge1c,
        "challenge1d": challenge1d,
        "challenge1e": challenge1e,
    }

    if not args:
        print("Registered functions:")
        for k in fun_handles:
            print(" -", k)
        return

    if args[0] == "all":
        for name, f in fun_handles.items():
            print(f"Running {name}...")
            f()
        return

    if args[0] in fun_handles:
        print(f"Running {args[0]}...")
        fun_handles[args[0]]()
    else:
        print("Unknown function name:", args[0])


# --------------------------------------------------------------------------
# Academic Honesty Policy
# --------------------------------------------------------------------------
def honesty() -> None:
    # Replace with your name and uni
    sign_academic_honesty_policy("YUN-CHEN LEE", "ylee965")


# --------------------------------------------------------------------------
# Debugging and Challenge Functions
# --------------------------------------------------------------------------
def debug1() -> None:
    # Load images
    orig_img = read_bgr("portrait.png")
    warped_img = read_bgr("portrait_transformed.png")

    src_pts = get_points_from_user(orig_img, 4, "Click any 4 points")
    dst_pts = get_points_from_user(warped_img, 4, "Click corresponding 4 points")

    # Compute homography
    H_3x3 = compute_homography(src_pts, dst_pts)
    # src_pts_nx2 and dest_pts_nx2 are the coordinates of corresponding points
    # of the two images, respectively. src_pts_nx2 and dest_pts_nx2
    # are nx2 matrices, where the first column contains
    # the x coodinates and the second column contains the y coordinates.
    #
    # H, a 3x3 matrix, is the estimated homography that
    # transforms src_pts_nx2 to dest_pts_nx2.

    # Choose another set of points on orig_img for testing.
    # test_pts_nx2 should be an nx2 matrix, where n is the number of points, the
    # first column contains the x coordinates and the second column contains
    # the y coordinates.
    test_pts = get_points_from_user(
        orig_img, 5, "Click 5 test points to visualize the homography"
    )

    # Apply homography
    dest_pts = apply_homography(H_3x3, test_pts)
    # test_pts and dest_pts are the coordinates of corresponding points
    # of the two images, and H_3x3 is the homography.

    result_img = show_correspondence(orig_img, warped_img, test_pts, dest_pts)
    cv2.imwrite("homography_result.png", result_img)


def challenge1a() -> None:
    bg_img = read_bgr("Osaka.png").astype(np.float32) / 255.0
    portrait_img = read_bgr("portrait_small.png").astype(np.float32) / 255.0

    # -------------------
    # Estimate homography
    # Choose 4 points (image corners work well) on the portrait image, and
    # select their corresponding locations in the bg_img.
    # You might find the getPointsFromUser function used in debug1 useful.
    # -------------------
    # Corners are 1-based so they match the meshgrid in backward_warp_img.
    # Order is top-left, top-right, bottom-right, bottom-left.
    portrait_h = int(portrait_img.shape[0])
    portrait_w = int(portrait_img.shape[1])
    portrait_pts = np.array(
        [
            [1, 1],
            [portrait_w, 1],
            [portrait_w, portrait_h],
            [1, portrait_h],
        ],
        dtype=np.float64,
    )
    bg_pts = np.array(
        [
            [101, 19],
            [275, 71],
            [283, 423],
            [85, 438],
        ],
        dtype=np.float64,
    )
    H = compute_homography(portrait_pts, bg_pts)

    dest_w = int(bg_img.shape[1])
    dest_h = int(bg_img.shape[0])

    # warp the portrait image
    (mask, dest_img) = backward_warp_img(
        portrait_img, np.linalg.inv(H), (dest_w, dest_h)
    )

    # mask should be of the type logical
    # it represents where the portrait is present in the canvas
    # we invert it because we need it to represent where the background image is present
    mask_inv = 1 - mask

    result = bg_img * mask_inv[:, :, None] + dest_img
    cv2.imwrite("Van_Gogh_in_Osaka.png", (result * 255).astype(np.uint8))


def challenge1b() -> None:
    # Test RANSAC -- outlier rejection

    imgs = read_bgr("mountain_left.png")
    imgd = read_bgr("mountain_center.png")

    xs, xd = gen_sift_matches(imgs, imgd)
    # xs and xd are the centers of matched frames
    # xs and xd are nx2 matrices, where the first column contains the x
    # coordinates and the second column contains the y coordinates

    before_img = show_correspondence(
        imgs, imgd, xs.astype(np.float64), xd.astype(np.float64)
    )
    cv2.imwrite("before_ransac.png", before_img)

    # Use RANSAC to reject outliers. Error is Euclidean distance in pixels.
    ransac_n = 100
    ransac_eps = 3

    inliers_id, _homography = run_ransac(
        xs.astype(np.float64), xd.astype(np.float64), ransac_n, ransac_eps
    )

    if len(inliers_id) > 0:
        after_img = show_correspondence(
            imgs,
            imgd,
            xs[inliers_id].astype(np.float64),
            xd[inliers_id].astype(np.float64),
        )
        cv2.imwrite("after_ransac.png", after_img)
    else:
        print("no correspondence points found.")


def challenge1c() -> None:
    # Test image blending
    fish = read_bgr("escher_fish.png")
    horse = read_bgr("escher_horsemen.png")

    # Assume masks precomputed or alpha channel
    fish_mask = (
        (fish[..., 2] > 0).astype(np.uint8)
        if fish.shape[2] == 3
        else np.ones(fish.shape[:2], np.uint8)
    )
    horse_mask = (
        (horse[..., 2] > 0).astype(np.uint8)
        if horse.shape[2] == 3
        else np.ones(horse.shape[:2], np.uint8)
    )

    blended_result = blend_image_pair(fish, fish_mask, horse, horse_mask, mode="blend")
    cv2.imwrite("blended_result.png", blended_result)

    overlay_result = blend_image_pair(
        fish, fish_mask, horse, horse_mask, mode="overlay"
    )
    cv2.imwrite("overlay_result.png", overlay_result)


def challenge1d() -> None:
    # Test image stitching
    imgc = read_bgr("mountain_center.png").astype(np.float32) / 255.0
    imgl = read_bgr("mountain_left.png").astype(np.float32) / 255.0
    imgr = read_bgr("mountain_right.png").astype(np.float32) / 255.0

    stitched_img = stitch_img(imgl, imgc, imgr)
    cv2.imwrite("mountain_panorama.png", (stitched_img * 255).astype(np.uint8))


def _load_photo(path: Path, max_side: int = 1000) -> NDArray[np.float32]:
    img = read_bgr(str(path))
    height = int(img.shape[0])
    width = int(img.shape[1])
    scale = max_side / max(height, width)
    if scale < 1:
        img = cv2.resize(
            img,
            (int(round(width * scale)), int(round(height * scale))),
            interpolation=cv2.INTER_AREA,
        )
    return img.astype(np.float32) / 255.0


def challenge1e() -> None:
    # Photos in my_photos/ must be ordered left to right, so name them
    # 01.jpg, 02.jpg, 03.jpg. The middle file is the reference image.
    photo_dir = Path("my_photos")
    photo_dir.mkdir(exist_ok=True)
    paths = sorted(
        p for p in photo_dir.iterdir() if p.suffix.lower() in {".jpg", ".jpeg", ".png"}
    )
    if len(paths) < 2:
        print(
            "Add at least 2 photos to my_photos/, named left to right "
            "(01.jpg, 02.jpg, 03.jpg), then run challenge1e again."
        )
        return

    images = [_load_photo(path) for path in paths]
    stitched_img = stitch_img(*images)
    cv2.imwrite("my_panorama.png", (np.clip(stitched_img, 0, 1) * 255).astype(np.uint8))
    print(
        "Wrote my_panorama.png from",
        ", ".join(path.name for path in paths),
    )


# -----------------------------------------------------------------------------
# Entry point
# -----------------------------------------------------------------------------
if __name__ == "__main__":
    run_hw3(*sys.argv[1:])
