import numpy as np
from applyHomography import apply_homography
from computeHomography import compute_homography


def run_ransac(Xs, Xd, ransac_n, eps):
    num_pts = Xs.shape[0]
    pts_id = np.arange(num_pts)
    inliers_id = np.array([], dtype=int)
    H = np.eye(3)

    if num_pts < 4:
        return inliers_id, H

    for iter in range(ransac_n):
        # ---------------------------
        # START ADDING YOUR CODE HERE
        # ---------------------------

        # A homography needs 4 point pairs.
        sample_id = np.random.choice(pts_id, size=4, replace=False)
        H_candidate = compute_homography(Xs[sample_id], Xd[sample_id])
        projected = apply_homography(H_candidate, Xs)
        errors = np.linalg.norm(projected - Xd, axis=1)
        candidate_inliers = np.flatnonzero(np.isfinite(errors) & (errors < eps))

        if candidate_inliers.size > inliers_id.size:
            inliers_id = candidate_inliers
            H = H_candidate

        # ---------------------------
        # END ADDING YOUR CODE HERE
        # ---------------------------

    # Re-estimate H from every inlier, then keep points that still agree with it.
    if inliers_id.size >= 4:
        H = compute_homography(Xs[inliers_id], Xd[inliers_id])
        projected = apply_homography(H, Xs)
        errors = np.linalg.norm(projected - Xd, axis=1)
        inliers_id = np.flatnonzero(np.isfinite(errors) & (errors < eps))

    return inliers_id, H
