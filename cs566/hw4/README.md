# HW4 README

## How is the focal stack loaded?

`stack/` has 25 images, `frame1.jpg` through `frame25.jpg`. Sorting the names as strings puts `frame10` before `frame2`, so I sort by the integer in the filename. Axis 2 of both stacks is then the focus order.

`rgb_stack` is `(H, W, 3N)` and stays `uint8`. Image `i` occupies channels `[3*i, 3*i+3)`. `gray_stack` is `(H, W, N)`. Each plane is `skimage.color.rgb2gray`, a float image in about `[0, 1]`. For this stack, `H = 679`, `W = 860`, and `N = 25`.

## How is the index map computed?

The per-pixel focus measure is the squared modified Laplacian already computed in `generate_index_map`. That measure is noisy, so I sum it over a centered square window before choosing a layer. `half_window_size` is 16, so the window is 33 by 33. The sum uses an integral image with symmetric padding. The sharpest layer is `argmax` along the focus axis.

Each pixel of `index_map.png` is that layer's 0-based index, an integer from 0 to 24, stored as `uint8`. `challenge1b` reads the value back and uses it as an index into the stack. A normal image viewer shows the file as nearly black, because 24 is far below 255.

On this scene the nearest fruit falls near 0–2, the bottle near 7, the steps near 18, and the columns and people near 23.

## How does refocusing work?

The window opens on layer `N // 2`, which is `frame13.jpg`. A left click gives `(x, y)` in data coordinates. I round `x` to a column and `y` to a row, then read the index map. From the current layer to that layer, the app calls `imshow` once per frame and pauses for 0.04 seconds.

`ginput` only reports a click that lands inside the axes. The axes extend 40 pixels past the photo, and that border is gray. A click on the gray border is outside the image, so the loop ends and the window closes. Pressing Enter or Escape, or clicking the middle mouse button, also ends the loop, because `ginput` then returns no point.

## Parameters not specified in the assignment

- `half_window_size = 16`, a 33×33 moving sum, set in `runHw4.py`.
- Index-map values are the raw 0-based layer indices.
- The first displayed layer is `N // 2`.
- The pause between animated frames is 0.04 seconds.
- The clickable margin outside the photo is 40 pixels.
