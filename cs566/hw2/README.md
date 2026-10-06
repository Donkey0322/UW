# HW2 README

## Challenge 1b: What voting scheme did you use, and why?

I vote with the line equation `x sin(theta) - y cos(theta) + rho = 0`. The origin is the center of the image. Theta is split into 360 bins over `[0, pi)`, and rho into 500 bins over `[-R, R]`, where `R` is the distance from the center to a corner.

Each edge pixel votes once for every theta bin. For rho, it does not vote for only the single nearest bin. It votes for a 3-bin patch centered on that bin, with weights `(1, 2, 1)`.

I do this because an edge pixel has integer coordinates, so the rho of one straight line often falls on the boundary between two bins. Voting for only one bin splits the votes of the same line across neighboring bins and makes the peak weaker. Sharing the vote with the two neighboring rho bins keeps the peak in one place. I do not spread the vote across theta, because nearby but different line directions should stay separate.

After voting, I scale the accumulator to 0-255.

## Parameters not specified in the assignment

- Canny `sigma = 1.5` for the edge images in Challenge 1a, with the default hysteresis thresholds.
- 360 theta bins and 500 rho bins, as above.
