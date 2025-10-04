
from __future__ import annotations
from .state import alert_state
from .events import push_event

def process_alert(cam_id: str, tof: float, ts: float, safe_mm: int, hyst_mm: int, min_dwell_sec: float):
    st = alert_state[cam_id]
    prev = st["in_alert"]
    lo, hi = safe_mm - hyst_mm, safe_mm + hyst_mm

    # hysteresis
    if tof < lo:
        new_state = True
    elif tof > hi:
        new_state = False
    else:
        new_state = prev

    last_change = st.get("last_change") or ts
    if new_state != prev:
        if (ts - last_change) >= min_dwell_sec:
            st["last_change"] = ts
        else:
            new_state = prev  # debounce

    if new_state and not prev:
        st["in_alert"] = True
        st["t_start"] = ts
        push_event("ALERT_ENTER", cam_id, {"tof_mm": tof, "safe_mm": safe_mm})
    elif (not new_state) and prev:
        st["in_alert"] = False
        dwell = ts - (st["t_start"] or ts)
        push_event("ALERT_EXIT", cam_id, {"dwell_sec": round(dwell, 2), "safe_mm": safe_mm})
