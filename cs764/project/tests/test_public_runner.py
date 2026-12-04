#!/usr/bin/env python3
"""Checks for the official-test result judge. Uses no third-party packages.

The cases feed captured text to the judge. They do not modify tests/public
or any expected TSV.
"""

import importlib.util
import os
import sys
import unittest
from unittest import mock

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RUNNER_PATH = os.path.join(ROOT, "tools", "run_public_tests.py")
spec = importlib.util.spec_from_file_location("run_public_tests", RUNNER_PATH)
runner = importlib.util.module_from_spec(spec)
spec.loader.exec_module(runner)


def line(verdict, name):
    return "%-4s %-34s description" % (verdict, name)


def transcript(names, verdict="PASS"):
    body = [line(verdict, name) for name in names]
    body.append("%d of %d tests passed" % (len(names), len(names)))
    return "\n".join(body) + "\n"


class PublicRunnerJudgeTest(unittest.TestCase):
    def test_project_adapter_is_passed_to_official_make(self):
        with mock.patch.object(runner.subprocess, "run") as run:
            run.return_value = mock.Mock(returncode=0, stdout=b"", stderr=b"")
            runner.run_make("make", "/tmp/work", ROOT, "g++", "-std=c++11", [],
                            os.path.join(ROOT, "tests", "adapters"))
            command = run.call_args[0][0]
            self.assertIn("ADAPTER=" + os.path.join(ROOT, "tests", "adapters"), command)
            self.assertIn("test", command)

    def test_nineteen_pass_lines_succeed(self):
        self.assertEqual(runner.judge(transcript(runner.FULL_TESTS), runner.FULL_TESTS, 0), [])

    def test_subset_succeeds(self):
        chosen, missing = runner.select_tests(runner.FULL_TESTS, ["t02", "t09"])
        self.assertEqual(missing, [])
        self.assertEqual(chosen, ["t02_sort", "t09_inner_join"])
        self.assertEqual(runner.judge(transcript(chosen), chosen, 0), [])

    def test_summary_alone_is_not_a_pass(self):
        text = "19 of 19 tests passed\n"
        problems = runner.judge(text, runner.FULL_TESTS, 0)
        self.assertTrue(any(item.startswith("missing result") for item in problems))

    def test_eighteen_passes_fail_even_when_make_exits_zero(self):
        short = list(runner.FULL_TESTS[:-1])
        text = transcript(short).replace("18 of 18", "18 of 18")
        problems = runner.judge(text, runner.FULL_TESTS, 0)
        self.assertIn("missing result for t19_filter_is_null", problems)

    def test_fail_and_unsupported_fail(self):
        names = list(runner.FULL_TESTS)
        lines = [line("PASS", name) for name in names]
        lines[1] = line("FAIL", names[1])
        lines[8] = line("UNSP", names[8])
        problems = runner.judge("\n".join(lines) + "\n", names, 1)
        self.assertIn("FAIL t02_sort", problems)
        self.assertIn("UNSP t09_inner_join", problems)

    def test_duplicate_result_fails(self):
        names = ["t02_sort"]
        text = line("PASS", "t02_sort") + "\n" + line("PASS", "t02_sort") + "\n"
        problems = runner.judge(text, names, 0)
        self.assertIn("duplicate result for t02_sort", problems)

    def test_unknown_prefix_does_not_select_everything(self):
        chosen, missing = runner.select_tests(runner.FULL_TESTS, ["t02", "not-a-test"])
        self.assertEqual(missing, ["not-a-test"])
        self.assertEqual(chosen, ["t02_sort"])
        chosen, missing = runner.select_tests(runner.FULL_TESTS, ["not-a-test"])
        self.assertEqual(chosen, [])
        self.assertEqual(missing, ["not-a-test"])

    def test_nonzero_make_fails_a_complete_transcript(self):
        problems = runner.judge(transcript(runner.FULL_TESTS), runner.FULL_TESTS, 1)
        self.assertEqual(problems, ["official make exited 1"])

    def test_runner_path_stays_inside_this_project(self):
        root = runner.project_root()
        self.assertEqual(os.path.abspath(root), ROOT)
        suite = runner.suite_dir(root)
        self.assertEqual(os.path.basename(suite), "public")
        self.assertNotIn("Downloads", suite.split(os.sep))


if __name__ == "__main__":
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(PublicRunnerJudgeTest)
    result = unittest.TextTestRunner(verbosity=1).run(suite)
    sys.exit(0 if result.wasSuccessful() else 1)
