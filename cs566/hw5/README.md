# HW5 README

## How is optical flow computed?

For each grid point in the first grayscale image, `compute_flow` extracts a
square template and searches nearby in the second image. The assignment's
`skimage.feature.match_template` computes normalized cross-correlation. The
maximum gives the matched template's top-left corner relative to the search
window. I add the search origin and template radius to recover its center,
then subtract the original center to get horizontal `U` and vertical `V`.

The grid is inset by the search radius where possible. Small images use clipped
search windows, while templates stay complete. A constant template gives zero
flow because its correlation provides no motion evidence. No smoothing is used.
Arrows use `angles="xy"`, so positive `V` points downward in image coordinates,
and one unit of displacement is one image pixel.

Both optical-flow challenges use 560 points on a `20 x 28` grid, an `11 x 11`
template, and a `41 x 41` search window. The maximum complete-template shift is
15 pixels along each axis away from image borders. The synthetic pair gives
`U = 10`, `V = 0` at all 560 points. Outputs are `simpleresult.png` and the five
`result1_2.png` through `result5_6.png` images.

## How is the target tracked?

In the first frame, `rgb2ind` uses the supplied KMeans quantization to build a
palette from the target ROI. I compute its normalized color histogram. Both
palette and histogram remain fixed for the sequence.

In each later frame, I expand the previous target rectangle, clip it to the
image, and map its pixels to the original palette using the supplied KD-tree
method. Every candidate window has the initial target's width and height. Its
histogram is compared to the initial histogram with
`1 - sum(sqrt(p[k] * q[k]))`, the squared Hellinger distance. The smallest
distance wins; exact ties prefer the nearest previous location.

For each color bin, a summed-area table computes all candidate windows' counts
with four array slices. This gives the same exhaustive comparison as explicit
sliding-window histograms without recounting each patch. The search origin is
added back to the winning coordinates. There are no later-frame manual resets
or model updates.

## What is saved?

`draw_box` adds a three-pixel green border to a copy of the RGB frame. RGBA input
has its alpha channel discarded; grayscale input is repeated into three
channels. Quantization never replaces the original colors in the output.

Each `*_result/` folder contains 250 annotated PNGs at the input resolution and
a `trajectory.csv` with frame coordinates and histogram distances. The three
MP4s in `video_results/` contain 250 frames at 20 fps, or 12.5 seconds each.
Missing input frames or an unavailable video writer raise an error.

## Parameters not specified in the assignment

- Optical flow: `template_radius = 5`, `search_radius = 20`,
  `grid_MN = [20, 28]`, arrow scale `1`.
- Palette initialization: the supplied KMeans settings `random_state = 0`,
  `n_init = 5`.
- Tracking: fixed palette, initial histogram, and rectangle size; squared
  Hellinger distance; nearest-position tie breaking; three-pixel green border.
- Video frame rate: the supplied 20 fps.

| Sequence | Target | Initial `[x,y,w,h]` | Search radius | Bins |
| --- | --- | --- | --- | --- |
| walking_person | Walking person | `[193,62,43,127]` | 15 | 16 |
| rolling_ball | Red/white ball | `[151,128,49,49]` | 20 | 16 |
| basketball | Green jersey number 9 | `[303,221,49,101]` | 15 | 32 |

The tighter basketball ROI, 15-pixel search radius, and 32 bins gave better
visual continuity than the initial larger search and 16 bins. Similar jerseys
and occlusion can still cause jitter or identity ambiguity. The ball can grow
larger than the fixed initial box. Sampled frames were visually inspected;
no ground-truth tracking accuracy is available.

## How do I run and check the code?

Extract each tracking ZIP into its named folder so it contains `frame1.png`
through `frame250.png`. Dependencies are pinned in the workspace-root
`requirements.txt`. From `hw5/`, run:

```bash
../.venv/bin/python runHw5.py
../.venv/bin/python runHw5.py all
../.venv/bin/python -m unittest discover -p 'test_*.py' -v
```

A single test can also be selected, such as `python runHw5.py challenge2c`.
All target rectangles are fixed in `runHw5.py`; no GUI selection is required.
For a display-free run, set `MPLBACKEND=Agg`.

From the workspace root, run `.venv/bin/ruff check .`,
`.venv/bin/ruff format --check .`, and `.venv/bin/basedpyright`. Both Pyright
configurations include all of `hw5/` in strict mode. As in HW4, `typed_io.py`
wraps incompletely typed third-party APIs. The 12 regression tests cover known
optical-flow translations, histogram search against an exhaustive reference,
palette reuse, image preservation, drawing, and MP4 generation/decoding.

For submission, include all Python files, README, optical-flow inputs/results,
and the three MP4s. Following the HW5-specific exception, omit the three
tracking datasets, their ZIPs, and individual annotated tracking frames. Use a
single `hw5_ylee965/` folder inside `hw5_ylee965.zip`.
