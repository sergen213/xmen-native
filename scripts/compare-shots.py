#!/usr/bin/env python3
"""Compares pictures of the original game with pictures of the native build.

    scripts/compare-shots.py REFERENCE OTHER [--tolerance N] [--mask X,Y,W,H]... [--diff DIR] [--limit PERCENT]

REFERENCE and OTHER are two pictures, or two folders with equally named pictures. Per picture it prints the number and
share of different pixels, the largest channel difference and the box around them. --mask leaves out areas.
Exit status: 1 when a picture is missing, has another size, or differs in more than --limit percent of its pixels.
"""
import argparse
import pathlib
import sys

import numpy
from PIL import Image


def load(path):
    return numpy.asarray(Image.open(path).convert("RGB")).astype(numpy.int16)


def compare(one, two, tolerance=0, masks=()):
    """(different pixels as a boolean picture, largest difference), without the masked areas."""
    distance = numpy.abs(one - two).max(axis=2)
    for x, y, width, height in masks:
        distance[max(0, y):max(0, y + height), max(0, x):max(0, x + width)] = 0
    return distance > tolerance, int(distance.max())


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("reference", type=pathlib.Path)
    parser.add_argument("other", type=pathlib.Path)
    parser.add_argument("--tolerance", type=int, default=0, help="largest channel difference that counts as equal")
    parser.add_argument("--mask", action="append", default=[], metavar="X,Y,W,H", help="area to leave out; repeatable")
    parser.add_argument("--limit", type=float, metavar="PERCENT", help="fail above this share of different pixels")
    parser.add_argument("--diff", type=pathlib.Path, help="folder for pictures of the different pixels")
    options = parser.parse_args()
    masks = [tuple(map(int, mask.split(","))) for mask in options.mask]

    if options.reference.is_dir():
        pairs = [(path, options.other / path.name) for path in sorted(options.reference.glob("*.png"))]
    else:
        pairs = [(options.reference, options.other)]

    failed = not pairs
    for path, other in pairs:
        if not other.exists():
            print(f"{path.stem:24} MISSING")
            failed = True
            continue
        one, two = load(path), load(other)
        if one.shape != two.shape:
            print(f"{path.stem:24} SIZE {one.shape[1]}x{one.shape[0]} / {two.shape[1]}x{two.shape[0]}")
            failed = True
            continue
        different, largest = compare(one, two, options.tolerance, masks)
        share = 100 * different.mean()
        box = ""
        if different.any():
            rows, columns = numpy.nonzero(different)
            box = f"  box {columns.min()},{rows.min()} - {columns.max()},{rows.max()}"
        print(f"{path.stem:24} {different.sum():7d} pixels {share:7.3f} %  max {largest:3d}{box}")
        failed |= options.limit is not None and share > options.limit
        if options.diff and different.any():
            options.diff.mkdir(parents=True, exist_ok=True)
            Image.fromarray((different * 255).astype(numpy.uint8)).save(options.diff / path.name)
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
