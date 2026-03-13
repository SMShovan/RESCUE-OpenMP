"""
evacuee.py - Evacuee movement model for the RESCUE framework.

Models individual evacuee movement along pre-computed MOSP paths using a
Beta-CDF-based velocity function that captures speed variation due to
stress, proximity to safety, and congestion.

Reference: RESCUE paper, Equation 5 (Estimated Traffic Delay in MOSEP).
"""

from scipy.stats import beta


def compute_velocity(d1, d2, total_dist_to_cover, delay, alpha=5, beta_param=2):
    """
    Compute evacuee velocity on a road segment using Beta CDF model.

    The velocity decreases as the evacuee approaches the end of the route,
    modeling panic-driven deceleration near exits.

    Args:
        d1: Cumulative distance at the far end of the segment.
        d2: Cumulative distance at the near end of the segment.
        total_dist_to_cover: Total path length for this evacuee.
        delay: Time delay for this segment (from cumDist w3).
        alpha: Beta distribution shape parameter (default 5, right-skewed).
        beta_param: Beta distribution shape parameter (default 2).

    Returns:
        Velocity in meters per minute.
    """
    distance = d1 - d2
    if distance <= 0 or delay <= 0:
        return 0.0

    vmax = distance / delay  # m/min
    vmin = max(0, vmax - 150)  # min speed is 150 m/min less than max

    x_prime = total_dist_to_cover - (d1 + d2) / 2
    z = x_prime / total_dist_to_cover if total_dist_to_cover else 0

    return round(vmax + (vmax - vmin) * (1 - beta.cdf(z, alpha, beta_param)), 3)


class Evacuee:
    """
    Represents a single evacuee following a pre-computed MOSP path.

    Attributes:
        eid: Unique evacuee identifier (e.g., "car_1").
        path: List of node IDs along the evacuation route.
        cum: List of (cumDist, cumRisk, cumDelay) tuples per path segment.
        location_idx: Current position index along the path.
        finished: Whether the evacuee has reached the destination.
        total_dist_to_cover: Total distance of the path (w1).
        total_risk: Total risk exposure along the path (w2).
        total_delay: Total delay along the path (w3).
    """

    def __init__(self, eid, starting_time, path, cum):
        self.eid = eid
        self.path = path
        self.cum = cum
        self.location_idx = 0
        self.total_distance = 0.0
        self.finished = False
        self.starting_time = starting_time
        self.total_dist_to_cover = cum[-1][0]
        self.total_risk = cum[-1][1]
        self.total_delay = cum[-1][2]

    def move(self, current_time):
        """
        Simulate evacuee movement up to the given time.

        Computes how far the evacuee has traveled based on velocity
        along each segment and updates location_idx accordingly.

        Args:
            current_time: Current simulation time in minutes.
        """
        traveled_time = 0
        time_elapsed = current_time - self.starting_time

        for i in reversed(range(1, len(self.cum))):
            d2, d1 = self.cum[i - 1][0], self.cum[i][0]
            delay = self.cum[i][2] - self.cum[i - 1][2]
            speed = compute_velocity(d1, d2, self.total_dist_to_cover, delay)
            if speed == 0:
                break
            traveled_time += (d1 - d2) / speed
            if traveled_time <= time_elapsed:
                self.location_idx = i
            else:
                break

        if self.location_idx >= len(self.path) - 1:
            self.finished = True

    def current_edge(self):
        """
        Get the edge the evacuee is currently traversing.

        Returns:
            Tuple (prev_node, next_node) or None if finished/invalid.
            Note: Returns direction-inverted edge for traffic counting.
        """
        if (
            self.finished
            or self.location_idx >= len(self.path) - 1
            or self.path[self.location_idx - 1] == 0
        ):
            return None
        return (self.path[self.location_idx - 1], self.path[self.location_idx])
