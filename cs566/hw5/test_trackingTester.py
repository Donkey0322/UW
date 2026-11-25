"""Regression tests for fixed-palette histogram tracking and RGB output."""

import csv
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import cv2
import numpy as np
from numpy.typing import NDArray

from drawBox import draw_box
from runHw5 import generate_video
from trackingTester import expand_rect, match_histogram, rgb2ind, tracking_tester
from typed_io import DataParams, TrackingParams, read_image, save_image


class TrackingTests(unittest.TestCase):
    def test_integral_histograms_match_exhaustive_reference(self) -> None:
        indexed = np.random.default_rng(566).integers(0, 4, (13, 17), dtype=np.int32)
        target = np.array([0.1, 0.2, 0.3, 0.4], dtype=np.float64)
        w, h = 5, 4
        expected: list[tuple[float, int, int]] = []
        for y in range(13 - h + 1):
            for x in range(17 - w + 1):
                counts, _ = np.histogram(
                    indexed[y : y + h, x : x + w], bins=np.arange(5)
                )
                distance = 1 - float(np.sqrt(target * counts / (w * h)).sum())
                expected.append((distance, x, y))
        best = min(distance for distance, _, _ in expected)
        x, y, distance = match_histogram(indexed, target, (w, h), (0, 0))
        self.assertAlmostEqual(distance, best)
        self.assertTrue(
            any(
                ex == x and ey == y and np.isclose(score, best)
                for score, ex, ey in expected
            )
        )

    def test_uniform_tie_keeps_previous_position(self) -> None:
        indexed = np.zeros((12, 14), dtype=np.int32)
        self.assertEqual(
            match_histogram(indexed, np.array([1.0]), (4, 5), (7, 6)), (7, 6, 0.0)
        )

    def test_quantization_preserves_inputs_and_fixed_palette(self) -> None:
        image = np.array([[[255.0, 0, 0], [0, 0, 255.0]]], dtype=np.float32)
        palette = np.array([[255.0, 0, 0], [0, 0, 255.0]], dtype=np.float32)
        before, colors_before = image.copy(), palette.copy()
        indexed, colors = rgb2ind(image, palette=palette)
        np.testing.assert_array_equal(indexed, [[0, 1]])
        np.testing.assert_array_equal(image, before)
        np.testing.assert_array_equal(palette, colors_before)
        np.testing.assert_allclose(colors, colors_before / 255)

    def test_box_preserves_image_and_interior(self) -> None:
        image = np.full((15, 17, 3), 80, dtype=np.uint8)
        output = draw_box(image, [2, 3, 11, 9], [0, 255, 0], 3)
        np.testing.assert_array_equal(image, np.full_like(image, 80))
        np.testing.assert_array_equal(output[6:9, 5:10], image[6:9, 5:10])
        np.testing.assert_array_equal(output[3, 2], [0, 255, 0])
        clipped = draw_box(image, [-4, -4, 7, 7], [0, 255, 0], 3)
        np.testing.assert_array_equal(clipped[-1, -1], image[-1, -1])

    def test_float_box_keeps_normalized_colors(self) -> None:
        image = np.full((8, 10, 3), 0.25, dtype=np.float32)
        boxed = draw_box(image, [1, 1, 7, 5], [0, 255, 0], 1)
        self.assertEqual(boxed.dtype, np.float32)
        np.testing.assert_array_equal(boxed[1, 1], [0, 1, 0])
        np.testing.assert_array_equal(image, np.full_like(image, 0.25))

    def test_search_rectangle_clips_edges(self) -> None:
        self.assertEqual(expand_rect([0, 0, 5, 7], 3, (12, 14, 3)), (0, 0, 8, 10))
        self.assertEqual(expand_rect([9, 5, 5, 7], 3, (12, 14, 3)), (6, 2, 8, 10))

    def test_end_to_end_translation_rgba_and_palette_reuse(self) -> None:
        rng = np.random.default_rng(9)
        colors = np.array(
            [[230, 10, 10], [10, 10, 230], [230, 230, 10]], dtype=np.uint8
        )
        target = colors[rng.integers(0, 3, (7, 7))]
        with tempfile.TemporaryDirectory() as temp:
            source, output = Path(temp) / "input", Path(temp) / "output"
            source.mkdir()
            positions = [(2, 3), (4, 4), (6, 5)]
            for fid, (x, y) in enumerate(positions, 1):
                frame: NDArray[np.uint8] = np.full((18, 22, 4), 128, dtype=np.uint8)
                frame[:, :, 3] = 255
                frame[y : y + 7, x : x + 7, :3] = target
                save_image(str(source / f"frame{fid}.png"), frame)
            data: DataParams = {
                "data_dir": str(source),
                "out_dir": str(output),
                "video_out_dir": temp,
                "video_out_fname": "test.mp4",
                "frame_ids": [1, 2, 3],
                "genFname": lambda i: f"frame{i}.png",
            }
            params: TrackingParams = {
                "rect": [2, 3, 7, 7],
                "bin_n": 3,
                "search_radius": 4,
            }
            # Only initialization may fit a palette; later frames must reuse it.
            from trackingTester import fit_color_palette

            with patch(
                "trackingTester.fit_color_palette", wraps=fit_color_palette
            ) as fit:
                tracking_tester(data, params)
            self.assertEqual(fit.call_count, 1)
            with (output / "trajectory.csv").open() as trace:
                rows = list(csv.DictReader(trace))
            self.assertEqual([(int(r["x"]), int(r["y"])) for r in rows], positions)
            saved = read_image(str(output / "frame3.png"))
            self.assertEqual(saved.shape, (18, 22, 3))
            np.testing.assert_array_equal(saved[0, 0], [128, 128, 128])
            np.testing.assert_array_equal(saved[8, 9], target[3, 3])
            generate_video(data)
            video = cv2.VideoCapture(str(Path(temp) / "test.mp4"))
            try:
                self.assertTrue(video.isOpened())
                self.assertEqual(int(video.get(cv2.CAP_PROP_FRAME_COUNT)), 3)
                self.assertEqual(int(video.get(cv2.CAP_PROP_FRAME_WIDTH)), 22)
                self.assertEqual(int(video.get(cv2.CAP_PROP_FRAME_HEIGHT)), 18)
                self.assertAlmostEqual(video.get(cv2.CAP_PROP_FPS), 20)
                decoded = 0
                while video.read()[0]:
                    decoded += 1
                self.assertEqual(decoded, 3)
            finally:
                video.release()

    def test_invalid_window_and_histogram(self) -> None:
        indexed = np.zeros((5, 5), dtype=np.int32)
        with self.assertRaises(ValueError):
            match_histogram(indexed, np.array([1.0]), (6, 2), (0, 0))
        with self.assertRaises(ValueError):
            match_histogram(indexed, np.array([0.5]), (2, 2), (0, 0))


if __name__ == "__main__":
    unittest.main()
