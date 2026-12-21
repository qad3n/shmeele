"""Plane geometry for collision outlines."""

import math


def mirror(point: list) -> list:
    return [-point[0], point[1]]


def signed_area(loop: list) -> float:
    total = 0.0
    for i, (x0, y0) in enumerate(loop):
        x1, y1 = loop[(i + 1) % len(loop)]
        total += x0 * y1 - x1 * y0
    return total / 2


def outward_normal(start: list, end: list) -> tuple:
    """Left of travel, which is outside for a clockwise loop with y up."""
    dx, dy = end[0] - start[0], end[1] - start[1]
    length = math.hypot(dx, dy)
    return -dy / length, dx / length


def segments_cross(a: list, b: list, c: list, d: list) -> bool:
    def side(p, q, r) -> float:
        return (q[0] - p[0]) * (r[1] - p[1]) - (q[1] - p[1]) * (r[0] - p[0])

    return side(a, b, c) * side(a, b, d) < 0 and side(c, d, a) * side(c, d, b) < 0


def simple(loop: list) -> bool:
    count = len(loop)
    for i in range(count):
        for j in range(i + 2, count):
            if i == 0 and j == count - 1:
                continue
            if segments_cross(
                loop[i], loop[(i + 1) % count], loop[j], loop[(j + 1) % count]
            ):
                return False
    return True


def floor_below(x: float, y: float, floors: list) -> float | None:
    """Height of the nearest floor segment under a point."""
    best = None
    for start, end in floors:
        left, right = sorted((start, end), key=lambda point: point[0])
        if not left[0] <= x <= right[0] or right[0] == left[0]:
            continue
        t = (x - left[0]) / (right[0] - left[0])
        height = left[1] + t * (right[1] - left[1])
        if height <= y and (best is None or height > best):
            best = height
    return best


def slope_degrees(start: list, end: list) -> float:
    return math.degrees(math.atan2(abs(end[1] - start[1]), abs(end[0] - start[0])))


def clip(loop: list, level: float, above: bool) -> list:
    """Sutherland Hodgman against the half plane y >= level, or y <= level."""

    def keep(point) -> bool:
        return point[1] >= level if above else point[1] <= level

    result = []
    for i, current in enumerate(loop):
        previous = loop[i - 1]
        if keep(current) != keep(previous):
            t = (level - previous[1]) / (current[1] - previous[1])
            result.append([previous[0] + t * (current[0] - previous[0]), level])
        if keep(current):
            result.append(list(current))
    return result
