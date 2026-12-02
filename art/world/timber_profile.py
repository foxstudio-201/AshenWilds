from math import cos, pi, sin


def timber_profile(width):
    radius = width * .115
    center = width * .5 - radius
    points = []
    for corner, (cx, cy) in enumerate(((center, center), (-center, center),
                                      (-center, -center), (center, -center))):
        for step in range(4):
            angle = (corner + step / 3) * pi * .5
            points.append((cx + radius * cos(angle), cy + radius * sin(angle)))
    return points
