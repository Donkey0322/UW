from typing import Literal

import numpy as np
from scipy.ndimage import distance_transform_edt as bwdist

from typed_io import ColorImage, Mask


def blend_image_pair(
    wrapped_imgs: ColorImage,
    masks: Mask,
    wrapped_imgd: ColorImage,
    maskd: Mask,
    mode: Literal["overlay", "blend"],
) -> ColorImage:
    height_s = int(wrapped_imgs.shape[0])
    width_s = int(wrapped_imgs.shape[1])
    channels = int(wrapped_imgs.shape[2])
    height_d = int(wrapped_imgd.shape[0])
    width_d = int(wrapped_imgd.shape[1])
    channels_d = int(wrapped_imgd.shape[2])

    assert (height_s == height_d) and (width_s == width_d) and (channels == channels_d)

    assert wrapped_imgs.dtype == wrapped_imgd.dtype
    assert wrapped_imgs.dtype in [np.uint8, np.float32, np.float64]

    out_img = np.zeros((height_s, width_s, channels), dtype=np.float64)
    input_type = wrapped_imgs.dtype

    # convert to float64 to avoid overflow/underflow when multiplying with
    # the weighted mask
    src = wrapped_imgs.astype(np.float64)
    dest = wrapped_imgd.astype(np.float64)

    binary_mask_s = masks > 0
    binary_mask_d = maskd > 0

    # Distance to the mask edge. Interior pixels weigh more than boundary pixels.
    # bwdist here is SciPy's distance transform, so pass the foreground mask directly.
    weight_s = np.zeros((height_s, width_s), dtype=np.float64)
    weight_d = np.zeros((height_s, width_s), dtype=np.float64)
    if mode == "blend":
        weight_s = np.asarray(bwdist(binary_mask_s), dtype=np.float64)
        weight_d = np.asarray(bwdist(binary_mask_d), dtype=np.float64)
    weight_sum = weight_s + weight_d

    for channel in range(channels):
        channel_out = np.zeros((height_s, width_s), dtype=np.float64)
        source_channel = src[:, :, channel]
        dest_channel = dest[:, :, channel]
        if mode == "overlay":
            # s first, then d overwrites s wherever there is overlap.
            channel_out[binary_mask_s] = source_channel[binary_mask_s]
            channel_out[binary_mask_d] = dest_channel[binary_mask_d]
        elif mode == "blend":
            # ---------------------------
            # ADD YOUR CODE HERE
            # ---------------------------
            valid = weight_sum > 0
            channel_out[valid] = (
                source_channel[valid] * weight_s[valid]
                + dest_channel[valid] * weight_d[valid]
            ) / weight_sum[valid]
            # ---------------------------
            # END YOUR CODE HERE
            # ---------------------------
        out_img[:, :, channel] = channel_out

    # convert out_img to right type
    if input_type == np.uint8:
        out_img = np.clip(np.round(out_img), 0, 255).astype(np.uint8)
    elif input_type == np.float32:
        out_img = out_img.astype(np.float32)

    return out_img
