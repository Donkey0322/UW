import sys
from collections.abc import Callable

from generateHoughAccumulator import generate_hough_accumulator
from hw2_walkthrough1 import hw2_walkthrough1
from lineFinder import line_finder
from lineSegmentFinder import line_segment_finder
from signAcademicPolicy import sign_academic_honesty_policy
from typed_io import detect_canny, read_gray, read_image, save_image

# -----------------------------------------------------------------------------
# Main entry point
# -----------------------------------------------------------------------------


def run_hw2(*args: str) -> None:
    """
    run_hw2 is the "main" interface that lets you execute all the walkthroughs
    and challenges in homework 2.

    Usage:
        run_hw2()                  -> list all registered functions
        run_hw2('function_name')   -> execute a specific test
        run_hw2('all')             -> execute all registered functions
    """

    fun_handles: dict[str, Callable[[], None]] = {
        "honesty": honesty,
        "walkthrough1": walkthrough1,
        "challenge1a": challenge1a,
        "challenge1b": challenge1b,
        "challenge1c": challenge1c,
        "challenge1d": challenge1d,
    }

    if len(args) == 0:
        print("Available functions:")
        for name in fun_handles:
            print(" -", name)
        return

    arg = args[0].lower()
    if arg == "all":
        for name, func in fun_handles.items():
            print(f"Running {name}...")
            func()
    elif arg in fun_handles:
        print(f"Running {arg}...")
        fun_handles[arg]()
    else:
        print(f"Unknown argument: {arg}")
        print("Valid options are:", list(fun_handles.keys()) + ["all"])


# -----------------------------------------------------------------------------
# Academic Honesty Policy
# -----------------------------------------------------------------------------


def honesty() -> None:
    # Replace with your own name and uni
    sign_academic_honesty_policy("YUN-CHEN LEE", "ylee965")


# -----------------------------------------------------------------------------
# Walkthrough 1
# -----------------------------------------------------------------------------


def walkthrough1() -> None:
    hw2_walkthrough1()


# -----------------------------------------------------------------------------
# Challenge 1a: Edge detection
# -----------------------------------------------------------------------------


def challenge1a() -> None:
    img_list = ["hough_1", "hough_2", "hough_3"]
    canny_sigma = 1.5
    for img_name in img_list:
        img = read_gray(f"{img_name}.png")
        edge_img = detect_canny(img, canny_sigma)
        save_image(f"edge_{img_name}.png", edge_img)


# -----------------------------------------------------------------------------
# Challenge 1b: Hough accumulator
# -----------------------------------------------------------------------------


def challenge1b() -> None:
    img_list = ["hough_1", "hough_2", "hough_3"]
    # Half-degree theta bins, and about 1.6 px per rho bin on these images.
    rho_num_bins = 500
    theta_num_bins = 360

    for img_name in img_list:
        img = read_gray(f"edge_{img_name}.png")
        hough_accumulator = generate_hough_accumulator(
            img, theta_num_bins, rho_num_bins
        )
        save_image(
            f"accumulator_{img_name}.png",
            hough_accumulator / hough_accumulator.max(),
        )


# -----------------------------------------------------------------------------
# Challenge 1c: Line finding
# -----------------------------------------------------------------------------


def challenge1c() -> None:
    img_list = ["hough_1", "hough_2", "hough_3"]
    hough_threshold = [0.28, 0.42, 0.48]

    for i, img_name in enumerate(img_list):
        orig_img = read_image(f"{img_name}.png")
        hough_img = read_gray(f"accumulator_{img_name}.png")
        line_img = line_finder(orig_img, hough_img, hough_threshold[i])
        save_image(f"line_{img_name}.png", line_img)


# -----------------------------------------------------------------------------
# Challenge 1d: Line segment finding
# -----------------------------------------------------------------------------


def challenge1d() -> None:
    img_list = ["hough_1", "hough_2", "hough_3"]
    hough_threshold = [0.28, 0.42, 0.48]

    for i, img_name in enumerate(img_list):
        orig_img = read_image(f"{img_name}.png")
        hough_img = read_gray(f"accumulator_{img_name}.png")
        line_img = line_segment_finder(orig_img, hough_img, hough_threshold[i])
        save_image(f"linedetected_{img_name}.png", line_img)


# -----------------------------------------------------------------------------
# Entry point
# -----------------------------------------------------------------------------
if __name__ == "__main__":
    run_hw2(*sys.argv[1:])
