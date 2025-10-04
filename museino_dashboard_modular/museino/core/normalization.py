
from __future__ import annotations
from .state import now_ts, ts_offset

def normalize_ts(cam_id: str, ts_raw: float) -> float:
    """Normalize various timestamp formats to epoch seconds (float).
    - If it's in milliseconds (>=1e12) -> divide by 1000
    - If it's 'relative' (<1e9) -> anchor to now using a per-camera offset
    """
    t = float(ts_raw)
    if t >= 1_000_000_000_000:
        t = t / 1000.0
    if t < 1_000_000_000:
        off = ts_offset.get(cam_id)
        if off is None:
            off = now_ts() - t
            ts_offset[cam_id] = off
        t = t + off
    return t
