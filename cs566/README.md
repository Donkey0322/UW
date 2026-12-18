# CS566 — Introduction to Computer Vision

Homework implementations in Python. Each assignment is driven by `hwN/runHwN.py`. Run one case with `python runHwN.py <name>`, or everything with `python runHwN.py all`. Function signatures in those files stay as assigned.

Python · NumPy · Matplotlib · scikit-image (`skimage.io` for load and save)

Dependencies are listed in `requirements.txt`. Submission notes for the course are in `guidelines.md`.

## Homework

| | What it covers |
| --- | --- |
| [hw1](hw1) | Python and image walkthroughs: loading, display, and a collage |
| [hw2](hw2) | Canny edges, a Hough accumulator with a small rho neighborhood vote, peak picking, and line segments |
| [hw3](hw3) | Homography, RANSAC, distance-transform blending, and a three-photo panorama |
| [hw4](hw4) | A 25-frame focal stack, a modified-Laplacian index map, and click-to-refocus |
| [hw5](hw5) | Template optical flow, then color-histogram tracking with a summed-area table |

`hw2` through `hw5` each have a `README.md` with the parameter choices that the write-up left open. Generated images and the short tracking clips stay next to the code.

## Project

[Interactive website](https://grassvio.donkeylee.com/) · [Wind replay](https://grassvio.donkeylee.com/#/results/wind?section=explore) · [Reports and data](https://grassvio.donkeylee.com/#/resources)

[GrassVIO](project) estimates which visual landmarks to trust in vegetation. It does not replace a VIO estimator. Descriptors are ORB, SIFT, HOG, and Bessel–Fourier moments. Recordings come from an Intel RealSense D455f (RGB, stereo depth, IMU). The pipeline extracts bags, scores RGB-D matches, aligns them with IMU, and compares the filtered trajectory with OpenVINS.

Commands, the output tree, and the OpenVINS adapter are in [project/README.md](project/README.md). Findings are in `project/report/`.
