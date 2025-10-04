
from __future__ import annotations
import time
import threading
from collections import defaultdict, deque
from typing import Dict, Deque, Tuple

# Global lock for shared structures
lock = threading.Lock()

def now_ts() -> float:
    return time.time()

# Shared data structures
latest_by_cam: Dict[str, dict] = {}
# (ts_epoch_s, tof_mm, fps, people)
series_by_cam: Dict[str, Deque[Tuple[float, float, float, float]]] = defaultdict(lambda: deque(maxlen=20000))
events: Deque[dict] = deque(maxlen=100000)

# Alert state and timestamp offsets per camera
alert_state: Dict[str, dict] = defaultdict(lambda: {"in_alert": False, "t_start": None, "last_change": None})
ts_offset: Dict[str, float] = {}
