from typing import cast

import numpy as np

from applyHomography import apply_homography
from backwardWarpImg import backward_warp_img
from bboxCrop import bbox_crop
from blendImagePair import blend_image_pair
from genSIFTMatches import gen_sift_matches
from runRANSAC import run_ransac
from typed_io import BoolMask, ColorImage, Homography


def _homography_is_plausible(
    canvas_to_img_H: Homography, src_shape: tuple[int, ...], stitch_mask: BoolMask
) -> bool:
    """Reject homographies that blow the source image up across the canvas."""
    src_h, src_w = src_shape[:2]
    corners = np.array(
        [[1, 1], [src_w, 1], [src_w, src_h], [1, src_h]], dtype=np.float64
    )
    try:
        projected = apply_homography(np.linalg.inv(canvas_to_img_H), corners)
    except np.linalg.LinAlgError:
        return False
    if not np.all(np.isfinite(projected)):
        return False

    span = projected.max(axis=0) - projected.min(axis=0)
    if not (0.4 * src_w <= span[0] <= 2.2 * src_w):
        return False
    if not (0.4 * src_h <= span[1] <= 2.2 * src_h):
        return False

    # 1-based canvas coordinates to 0-based mask indices.
    canvas_h, canvas_w = stitch_mask.shape
    x0 = max(int(np.floor(projected[:, 0].min())) - 1, 0)
    y0 = max(int(np.floor(projected[:, 1].min())) - 1, 0)
    x1 = min(int(np.ceil(projected[:, 0].max())), canvas_w)
    y1 = min(int(np.ceil(projected[:, 1].max())), canvas_h)
    if x1 <= x0 or y1 <= y0:
        return False
    return bool(stitch_mask[y0:y1, x0:x1].any())


def stitch_img(*args: ColorImage) -> ColorImage:
    # GENERAL NOTE: Feel free to change all of this file, not just the
    #               "ADD YOUR CODE HERE" sections. We're just trying to help
    #               get you started.

    # The code below makes sure there is a very large canvas for us to put
    # the stitched image in. It's height is twice the sum of the heights of
    # the input images, and its width is twice the sum of their widths.
    #
    # This makes the image really large, so you might want to crop the
    # blank borders at the end, using the helper function bbox_crop.
    H_stitched = sum([img.shape[0] for img in args])
    W_stitched = sum([img.shape[1] for img in args])

    # Images should be all grayscale or all colour
    assert max([img.shape[2] for img in args]) == min([img.shape[2] for img in args])
    C_stitched = args[0].shape[2]

    stitched_img = cast(
        ColorImage,
        np.zeros(
            (int(H_stitched), int(W_stitched), int(C_stitched)),
            dtype=args[0].dtype,
        ),
    )

    # NOTE: The scaffolding code given below assumes that the reference
    # image is the "middle" image in the image sequence passed in through
    # 'varargin'. So if you call this function like:
    #       stitchImg(img_l, img_c, img_r)
    # for images taken left-to-right in the sequence [img_l, img_c, img_r],
    # this code will assume img_c is the reference and it covers the middle
    # of the canvas.
    #
    # If you'd like to do something else, you will have to change the
    # scaffolding code in addition to the new code that you add.
    num_imgs = len(args)
    middle_idx = round((num_imgs + 1) / 2)
    # NOTE: you can put a different value here if you want!
    ref_idx = middle_idx - 1  # adjust for 0-based indexing

    # paste the reference image into the output canvas.
    ref_img = args[ref_idx]
    H_ref, W_ref, _ = ref_img.shape
    ref_start_x = 0 + (W_stitched - W_ref) // 2
    ref_start_y = 0 + (H_stitched - H_ref) // 2

    stitched_img[
        ref_start_y : ref_start_y + H_ref, ref_start_x : ref_start_x + W_ref, :
    ] = ref_img

    stitch_mask = np.zeros((H_stitched, W_stitched), dtype=bool)
    stitch_mask[
        ref_start_y : ref_start_y + H_ref, ref_start_x : ref_start_x + W_ref
    ] = True

    for n in range(num_imgs):
        if n == ref_idx:
            continue
        img_n = args[n]

        kp_stitched, kp_n = gen_sift_matches(stitched_img, img_n)

        # ---------------------------------------
        # ADD YOUR CODE HERE
        # ---------------------------------------
        # Blend img_n into stitched_img, after finding the right homography
        # to register it, and warping it with the reverse transformation
        # (backward warp).
        # Use RANSAC to avoid problems caused by outliers.
        if kp_stitched.ndim != 2 or kp_stitched.shape[0] < 4:
            continue

        # SIFT points are 0-based. backward_warp_img samples a 1-based canvas.
        # 100 draws is often not enough once earlier images have been blended in,
        # because most new SIFT matches are outliers. Keep drawing until the
        # homography is about the size of the source and overlaps the canvas.
        ransac_n = 500
        ransac_eps = 3
        canvas_to_img_H = None
        for _ in range(4):
            inliers_id, H_try = run_ransac(
                (kp_stitched + 1).astype(np.float64),
                (kp_n + 1).astype(np.float64),
                ransac_n,
                ransac_eps,
            )
            if inliers_id.size < 4 or not np.all(np.isfinite(H_try)):
                continue
            if _homography_is_plausible(H_try, img_n.shape, stitch_mask):
                canvas_to_img_H = H_try
                break
        if canvas_to_img_H is None:
            continue

        mask_n, warped_n = backward_warp_img(
            img_n, canvas_to_img_H, (W_stitched, H_stitched)
        )
        if np.issubdtype(stitched_img.dtype, np.integer):
            warped_aligned = cast(
                ColorImage, np.clip(np.round(warped_n), 0, 255).astype(np.uint8)
            )
        elif stitched_img.dtype == np.float32:
            warped_aligned = cast(ColorImage, warped_n.astype(np.float32))
        else:
            warped_aligned = cast(ColorImage, warped_n.astype(np.float64))

        stitched_img = blend_image_pair(
            stitched_img, stitch_mask, warped_aligned, mask_n, mode="blend"
        )
        stitch_mask = stitch_mask | mask_n

        # ---------------------------------------
        # END ADD YOUR CODE HERE
        # ---------------------------------------

    # Remove the blank border around the panorama.
    return cast(ColorImage, bbox_crop(stitched_img))
