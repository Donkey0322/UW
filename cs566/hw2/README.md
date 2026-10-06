# HW2 README

## Challenge 1b: What voting scheme did you use, and why?

I vote with the line equation `x sin(theta) - y cos(theta) + rho = 0`. The origin is the center of the image. Theta is split into 360 bins over `[0, pi)`, and rho into 500 bins over `[-R, R]`, where `R` is the distance from the center to a corner.

Each edge pixel votes once for every theta bin. For rho, it does not vote for only the single nearest bin. It votes for a 3-bin patch centered on that bin, with weights `(1, 2, 1)`.

I do this because an edge pixel has integer coordinates, so the rho of one straight line often falls on the boundary between two bins. Voting for only one bin splits the votes of the same line across neighboring bins and makes the peak weaker. Sharing the vote with the two neighboring rho bins keeps the peak in one place. I do not spread the vote across theta, because nearby but different line directions should stay separate.

After voting, I scale the accumulator to 0-255.

## Challenge 1c: How did you find the peaks?

I use a threshold and then non-maximum suppression. The threshold is a fraction of the strongest bin: 0.28, 0.42, and 0.48 for `hough_1`, `hough_2`, and `hough_3`. I take bins above that cutoff from strongest to weakest. After I keep a peak, I suppress any later peak within 4 degrees and 22 pixels of it.

The 22-pixel window is there because Canny fires on both sides of a thick grid line, about 15-20 pixels apart. Those two responses are one line. Neighboring grid lines are much farther apart, so they are kept. Theta is circular with period pi, and rho flips sign across that boundary, so a horizontal line is not reported twice. I also discard a peak when it is the image frame itself, within 12 pixels of the top, bottom, left, or right edge.

Each kept peak is drawn as a red line across the original image.

## Challenge 1d: How did you turn the infinite lines into line segments?

For each peak from Challenge 1c, I walk along that line on the original image. A sample is kept when the original pixels have a brightness gradient of at least 12 gray levels per pixel, the gradient points along the line normal (alignment at least 0.7), and that edge lies within 3 pixels of the line. I split wherever two kept samples are more than 22 pixels apart. I draw a piece only when it is at least 40 pixels long, contains at least 25 samples, and those samples cover at least 30% of its length. The drawn segment lies on the detected line, between the first and last kept sample. Empty gaps, including the part of a box edge hidden by the vase, are not filled in. This step does not call Canny again.

## Parameters not specified in the assignment

- Canny `sigma = 1.5` for the edge images in Challenge 1a, with the default hysteresis thresholds. Challenge 1d uses the original image gradient instead of calling Canny again.
- 360 theta bins and 500 rho bins, as above.
- Peak thresholds 0.28, 0.42, and 0.48.
- Suppression window: 4 degrees and 22 pixels. At most 40 peaks. Image-frame peaks within 12 pixels are removed.
- Segment inlier distance: 3 pixels. Gradient strength: 12 gray levels per pixel. Normal alignment: 0.7. Gap that splits a segment: 22 pixels. Minimum length: 40 pixels. Minimum supporting samples: 25. Minimum density: 30% of the segment length.
