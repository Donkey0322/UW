import numpy as np
from numpy.typing import NDArray

from applyHomography import apply_homography
from computeHomography import compute_homography
from typed_io import Homography, Points


def run_ransac(
    Xs: Points, Xd: Points, ransac_n: int, eps: float
) -> tuple[NDArray[np.intp], Homography]:
    num_pts = int(Xs.shape[0])
    pts_id = np.arange(num_pts, dtype=np.intp)
    inliers_id = np.array([], dtype=np.intp)
    homography = np.eye(3)

    if num_pts < 4:
        return inliers_id, homography

    for _iteration in range(ransac_n):
        # ---------------------------
        # START ADDING YOUR CODE HERE
        # ---------------------------

        # A homography needs 4 point pairs.
        sample_id = np.random.choice(pts_id, size=4, replace=False)
        candidate = compute_homography(Xs[sample_id], Xd[sample_id])
        projected = apply_homography(candidate, Xs)
        errors = np.linalg.norm(projected - Xd, axis=1)
        candidate_inliers = np.flatnonzero(np.isfinite(errors) & (errors < eps))

        if candidate_inliers.size > inliers_id.size:
            inliers_id = candidate_inliers
            homography = candidate

        # ---------------------------
        # END ADDING YOUR CODE HERE
        # ---------------------------

    # Re-estimate H from every inlier, then keep points that still agree with it.
    if inliers_id.size >= 4:
        homography = compute_homography(Xs[inliers_id], Xd[inliers_id])
        projected = apply_homography(homography, Xs)
        errors = np.linalg.norm(projected - Xd, axis=1)
        inliers_id = np.flatnonzero(np.isfinite(errors) & (errors < eps))

    return inliers_id, homography
