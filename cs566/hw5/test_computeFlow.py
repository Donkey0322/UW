"""Known translations exercise displacement signs and clipped search windows."""

import unittest
from typing import cast
from unittest.mock import patch

import matplotlib.pyplot as plt
import numpy as np
from numpy.typing import NDArray

from computeFlow import compute_flow
from typed_io import GrayImage


class OpticalFlowTests(unittest.TestCase):
    def flow(
        self, first: GrayImage, second: GrayImage
    ) -> tuple[
        NDArray[np.int64], NDArray[np.int64], NDArray[np.float64], NDArray[np.float64]
    ]:
        fig, ax = plt.subplots()
        with (
            patch("computeFlow.plt.subplots", return_value=(fig, ax)),
            patch.object(ax, "quiver", wraps=ax.quiver) as arrows,  # pyright: ignore[reportUnknownMemberType]
        ):
            result = compute_flow(first, second, 10, 3, [7, 9])
        self.assertEqual(result.ndim, 3)
        self.assertEqual(result.shape[2], 3)
        self.assertEqual(result.dtype, np.uint8)
        args = arrows.call_args.args
        self.assertEqual(arrows.call_args.kwargs["angles"], "xy")
        return (
            cast(NDArray[np.int64], args[0]),
            cast(NDArray[np.int64], args[1]),
            cast(NDArray[np.float64], args[2]),
            cast(NDArray[np.float64], args[3]),
        )

    def test_known_translations(self) -> None:
        first = np.random.default_rng(566).integers(0, 256, (48, 64), dtype=np.uint8)
        for dx, dy in [(0, 0), (4, 3), (-4, -3), (4, -3), (-4, 3)]:
            with self.subTest(dx=dx, dy=dy):
                second = np.roll(first, (dy, dx), axis=(0, 1))
                x, y, u, v = self.flow(first, second)
                # Ignore only patches whose translated footprint leaves the image.
                valid_x = (x + dx >= 3) & (x + dx < first.shape[1] - 3)
                valid_y = (y + dy >= 3) & (y + dy < first.shape[0] - 3)
                valid = valid_y[:, None] & valid_x[None, :]
                np.testing.assert_array_equal(u[valid], np.full(valid.sum(), dx))
                np.testing.assert_array_equal(v[valid], np.full(valid.sum(), dy))

    def test_clipped_search_window(self) -> None:
        first = np.random.default_rng(5).integers(0, 256, (12, 14), dtype=np.uint8)
        second = np.roll(first, (1, -1), axis=(0, 1))
        _, _, u, v = self.flow(first, second)
        np.testing.assert_array_equal(u, -np.ones_like(u))
        np.testing.assert_array_equal(v, np.ones_like(v))

    def test_constant_image_has_no_motion_evidence(self) -> None:
        image = np.ones((24, 32), dtype=np.uint8)
        _, _, u, v = self.flow(image, image)
        np.testing.assert_array_equal(u, np.zeros_like(u))
        np.testing.assert_array_equal(v, np.zeros_like(v))

    def test_invalid_parameters(self) -> None:
        image = np.zeros((24, 32), dtype=np.uint8)
        for search, template, grid in [
            (2, 3, [2, 2]),
            (5, 3, [0, 2]),
            (20, 12, [2, 2]),
            (5, -1, [2, 2]),
        ]:
            with self.subTest(search=search, template=template, grid=grid):
                with self.assertRaises(ValueError):
                    compute_flow(image, image, search, template, grid)


if __name__ == "__main__":
    unittest.main()
