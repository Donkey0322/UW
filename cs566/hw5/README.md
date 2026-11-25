# HW5 - Part 1: Optical Flow

Part 1 is implemented. Part 2 (histogram tracking) and the academic honesty
placeholders are still unfinished. `python runHw5.py all` therefore is not a
submission check yet.

## Algorithm and parameters

`compute_flow` compares a grayscale template from the first image with a local
search window in the second image using the assignment-approved
`skimage.feature.match_template` (normalized cross-correlation). Its peak gives
the matched template's top-left corner. Add the search window's image origin
and the template radius to recover the matched center, then subtract the
original center to obtain horizontal `U` and downward-positive vertical `V`.
The public function arguments and RGB visualization return value are preserved.

Both `debug1a` and `challenge1a` use:

- `template_radius = 5`: an 11 by 11 template.
- `search_radius = 20`: a 41 by 41 search window, permitting complete-template
  displacements of at most 15 pixels along each axis away from image borders.
- `grid_MN = [20, 28]`: 560 equally spaced sample locations.

The grid is inset by the search radius to reduce border ambiguity. For images
smaller than the search window, the grid is centered and search bounds are
clipped to the image. Templates remain complete, including at the bottom and
right boundaries. Constant templates produce zero flow because their motion
cannot be inferred from normalized correlation. No smoothing or filtering is
applied. Textureless regions, occlusions, repeated patterns, and displacements
outside the search range can still yield inaccurate matches.

Arrows use image coordinates (`angles="xy"`) and a scale of one pixel per
pixel of displacement. The rendered RGB figure is returned and saved as PNG.

## Run

From `hw5/`, using the existing workspace environment:

```bash
../.venv/bin/python runHw5.py debug1a
../.venv/bin/python runHw5.py challenge1a
../.venv/bin/python -m unittest test_computeFlow -v
```

For a display-free run, set `MPLBACKEND=Agg`. Part 1 requires NumPy, Matplotlib,
scikit-image, and OpenCV (the provided image-resizing dependency). The tracking
module is loaded only when a tracking challenge is requested, so Part 1 does
not require scikit-learn.

The outputs are `simpleresult.png` and `result1_2.png` through `result5_6.png`.
The supplied synthetic pair yields `U = 10`, `V = 0` at all 560 grid points.
The regression tests cover identity, positive and negative two-dimensional
translations, clipped search windows on small images, constant patches, and
invalid parameters. They inspect displacement arrays, not only rendered PNGs.

## Static checks

From the workspace root:

```bash
.venv/bin/ruff check .
.venv/bin/ruff format --check .
.venv/bin/basedpyright
```

Both Pyright configurations retain strict checking and include the completed
Part 1 files and regression tests. The unfinished `trackingTester.py` and
unused `drawBox.py` scaffold are not yet included in the type-check targets.
Untyped library calls are confined to `typed_io.py`; a few Matplotlib methods
need specific `reportUnknownMemberType` ignores because of incomplete stubs.
