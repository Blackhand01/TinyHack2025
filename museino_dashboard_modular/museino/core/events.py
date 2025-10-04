
from __future__ import annotations
import os.path as op
from datetime import datetime
import pandas as pd
from .state import now_ts, events, lock

def push_event(ev_type: str, cam_id: str, payload: dict):
    with lock:
        events.append({
            "time": datetime.fromtimestamp(now_ts()).isoformat(timespec="seconds"),
            "cam_id": cam_id,
            "event": ev_type,
            "value": pd.io.json.dumps(payload, ensure_ascii=False),
        })

def clear_events_df():
    with lock:
        events.clear()
    return to_events_df([])

def to_events_df(ev_list: list[dict] | None = None) -> "pd.DataFrame":
    import pandas as pd
    if ev_list is None:
        with lock:
            ev_list = list(events)
    if not ev_list:
        return pd.DataFrame(columns=["time", "cam_id", "event", "value"])
    return pd.DataFrame(ev_list).copy()

def export_events_csv(path: str) -> str:
    import pandas as pd
    with lock:
        df = pd.DataFrame(list(events))
    df.to_csv(path, index=False)
    return op.abspath(path)
