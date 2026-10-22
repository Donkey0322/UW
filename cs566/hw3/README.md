# HW3 README

## Challenge 1a: Where are the four points, and how is the portrait warped?

The portrait corners are the four corners of `portrait_small.png`, in the order top-left, top-right, bottom-right, bottom-left. The billboard corners in `Osaka.png`, in the same order, are `(101, 19)`, `(275, 71)`, `(283, 423)`, and `(85, 438)`.

These coordinates are 1-based. `backward_warp_img` builds its destination grid with `np.arange(1, width + 1)`, so the homography has to use that same coordinate system. Sampling then subtracts 1, because `map_coordinates` is 0-based and takes `(row, col)`.

A destination pixel is inside the mask when the mapped source point lies in `[1, width] x [1, height]`. The color is bilinear (`order=1`). Pixels outside the mask stay black.

## Challenge 1b: How does RANSAC choose the homography?

Each trial draws 4 point pairs and estimates a homography. A match is an inlier when the Euclidean distance between the projected point and the destination point is strictly less than `eps`. The trial with the most inliers is kept.

That homography is estimated from only 4 points, so I estimate it again from every inlier. I then recompute the inlier set with the same `eps`, so the returned indices agree with the returned matrix.

For the mountain pair I use the suggested values: `ransac_n = 100` and `ransac_eps = 3`.

## Challenge 1c: How are the blend weights computed?

`bwdist` in this file is SciPy's Euclidean distance transform. It measures the distance to the nearest zero, so I pass the foreground mask directly. A pixel deep inside a mask gets a large weight, a pixel near the mask edge gets a small weight, and a pixel outside the mask gets weight 0.

The output is the weighted average of the two images, divided by the sum of the two weights. Where that sum is 0, the output stays 0. One image alone is copied through. In the overlap, the image that owns more of the interior wins, so the seam fades instead of cutting on a hard edge.

## Challenge 1d: How are the three mountain images stitched?

The middle image is the reference. It is pasted into the center of a canvas whose height is the sum of the input heights and whose width is the sum of the input widths. Each other image is matched with SIFT against the canvas so far. The homography maps canvas coordinates to that image, which is the direction `backward_warp_img` expects. SIFT points are 0-based, so I add 1 before RANSAC.

I use `ransac_n = 500` and `ransac_eps = 3`, and I allow up to 4 attempts. One hundred trials is enough for a clean pair, but after the first photo has been blended in, most new SIFT matches are outliers. A short run then sometimes accepts a homography that stretches the next photo across the whole canvas. A candidate is kept only when the warped photo is between 0.4 and 2.2 times the source width and height, and its footprint overlaps the mosaic already on the canvas.

The new photo is combined with `blend` mode. `bbox_crop` removes the black border. The black triangles at the corners are the parts of the bounding box that no warped photo covers.

## Challenge 1e: What did I photograph?

I took three photos of my living room, standing in place and turning from left to right: the window, the corner with the television, then the television and the table. They are `my_photos/01.jpg`, `02.jpg`, and `03.jpg`. The middle photo is the reference. Before stitching, each photo is scaled so its long side is at most 1000 pixels. The result is `my_panorama.png`.

## Parameters not specified in the assignment

- Billboard corners, 1-based: `(101, 19)`, `(275, 71)`, `(283, 423)`, `(85, 438)`.
- Backward warp: bilinear interpolation. Source samples are accepted on `[1, width] x [1, height]`.
- Challenge 1b: `ransac_n = 100`, `ransac_eps = 3`. The homography is re-estimated from all inliers.
- Stitching: `ransac_n = 500`, `ransac_eps = 3`, at most 4 attempts. A warp is rejected outside 0.4 to 2.2 times the source size, or when it misses the current mosaic.
- Own photos: long side at most 1000 pixels.
- `compute_homography` returns the real part of the eigenvector. `np.linalg.eig` uses a complex dtype even when the imaginary part is zero, and `map_coordinates` cannot sample with that dtype.
