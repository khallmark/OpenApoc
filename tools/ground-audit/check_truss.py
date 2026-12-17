# /// script
# dependencies = ["opencv-python-headless", "numpy"]
# ///
"""Review Cityclean's two openings and an independent Slums opening."""
import argparse
import sys

import cv2
import numpy as np


def check(strip, openings, y):
    if strip is None or strip.shape != (360, 1920, 3):
        raise ValueError('Expected a native four-panel strip')
    reference, _, projection, final = np.split(strip, 4, axis=1)
    failed = False
    for x in openings:
        def bright(image):
            return image[y:y+25, x:x+13].mean(axis=2) > 145

        target = bright(reference)
        if not 0 < target.sum() < target.size:
            raise ValueError('No reference brace or opening, check camera and sprite')
        for name, image in [('projection', projection), ('final', final)]:
            actual = bright(image)
            # A featureless bright panel must fail just like missing diagonals.
            overlap = (actual & target).sum() / (actual | target).sum()
            print(f'{name} x={x}: {actual.sum()} bright vs {target.sum()}, IoU {overlap:.3f}')
            failed |= overlap < 0.25
    return not failed


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cityclean1')
    parser.add_argument('slums1', nargs='?')
    args = parser.parse_args()
    passed = check(cv2.imread(args.cityclean1), (95, 116), 174)
    if args.slums1:
        # The second Slums opening also contains bright background masonry.
        passed &= check(cv2.imread(args.slums1), (399,), 30)
    if not passed:
        sys.exit('Review 02F221 on floor 1: Cityclean x95/116 or Slums x399')
