from __future__ import annotations
from datetime import datetime
import os.path as op
import pandas as pd
import gradio as gr
import plotly.express as px
import logging

from ..core.state import lock, latest_by_cam, series_by_cam, events, now_ts
from ..core.events import to_events_df, clear_events_df, export_events_csv

logger = logging.getLogger(__name__)

def build_status_df(cams: list[str], safe_mm: int) -> "pd.DataFrame":
    rows = []
    for cam in cams:
        points = series_by_cam.get(cam, [])
        for point in points:
            ts, tof_mm, fps, people = point
            ts_iso = datetime.fromtimestamp(ts).isoformat(timespec="seconds")
            mode = latest_by_cam.get(cam, {}).get("mode", "")
            zone = "SAFE" if (isinstance(tof_mm, (int, float)) and tof_mm >= safe_mm) else "ALERT"
            rows.append({
                "time": ts_iso,
                "cam_id": cam,
                "mode": mode,
                "tof_mm": tof_mm,
                "fps": fps,
                "people": people,
                "state": zone,
            })
    if not rows:
        return pd.DataFrame(columns=["time","cam_id","mode","tof_mm","fps","people","state"])
    df = pd.DataFrame(rows)
    return df.sort_values(["time"], kind="stable").reset_index(drop=True)

def snapshot_state(selected_cam: str, safe_mm: int, win_sec: int, max_events_in_table: int):
    with lock:
        cams = sorted(latest_by_cam.keys())
        logger.debug(f"Available cams: {cams}")
        cur_cam = selected_cam if (selected_cam in cams) else (cams[0] if cams else None)
        logger.debug(f"Selected cam: {selected_cam}, Current cam used: {cur_cam}")

        if not cams:
            summary = "⏳ In attesa di pacchetti UDP..."
        else:
            parts = []
            for cam in cams:
                last = latest_by_cam.get(cam, {})
                tof = last.get("tof_mm", "N/A")
                fps = last.get("fps", "N/A")
                ppl = last.get("people", "N/A")
                zone = "SAFE" if (isinstance(tof, (int,float)) and tof >= safe_mm) else "ALERT"
                parts.append(f"- **{cam}** · ToF: **{tof} mm** · FPS: **{fps}** · People: **{ppl}** · {zone}")
            summary = "### 📡 Stream attivi\n" + "\n".join(parts)

        # Ensure selected_cam is in choices to avoid dropdown error
        choices = cams.copy()
        if selected_cam and selected_cam not in choices:
            logger.warning(f"Selected cam {selected_cam} not in choices, adding it.")
            choices.append(selected_cam)
        dd_update = gr.update(choices=choices, value=cur_cam)
        status_df = build_status_df(cams, safe_mm)

        # timeseries
        if cur_cam and series_by_cam.get(cur_cam):
            t_cut = now_ts() - win_sec
            points = [r for r in series_by_cam[cur_cam] if r[0] >= t_cut]
            if points:
                df = pd.DataFrame(points, columns=["ts", "tof_mm", "fps", "people"])
                df["Time"] = pd.to_datetime(df["ts"], unit="s")
                df.sort_values("Time", inplace=True)
                df["ToF (mm)"] = pd.to_numeric(df["tof_mm"], errors="coerce")
                df["color"] = df["ToF (mm)"].apply(lambda x: "green" if x < safe_mm else "red")
                tof_df = df[["Time", "ToF (mm)", "color"]].copy()
            else:
                tof_df = pd.DataFrame({"Time": pd.to_datetime([], unit="s"), "ToF (mm)": [], "color": []})
        else:
            tof_df = pd.DataFrame({"Time": pd.to_datetime([], unit="s"), "ToF (mm)": [], "color": []})

        # events
        ev_list = list(events)
        if max_events_in_table > 0:
            ev_list = ev_list[-max_events_in_table:]
        ev_df = to_events_df(ev_list)

        last_debug = latest_by_cam.get(cur_cam, {}) if cur_cam else {}

    # Create plot with lines connecting points and horizontal threshold line
    if not tof_df.empty:
        # Correct color mapping to match labels and colors in the plot
        color_discrete_map = {
            "SAFE": "#2ca02c",  # green color for SAFE
            "ALERT": "#d62728"     # red color for ALERT
        }
        # Map color column to SAFE/ALERT labels for consistency
        tof_df["color"] = tof_df["color"].map({"green": "SAFE", "red": "ALERT"})

        # Calculate margin to reduce fluctuations between SAFE and ALERT
        safe_vals = tof_df[tof_df["color"] == "SAFE"]["ToF (mm)"]
        alert_vals = tof_df[tof_df["color"] == "ALERT"]["ToF (mm)"]
        if not safe_vals.empty and not alert_vals.empty:
            safe_min = safe_vals.min()
            alert_max = alert_vals.max()
            margin = max((alert_max - safe_min) / 2, 10)  # minimum margin of 10
            lower_bound = safe_min - margin
            upper_bound = alert_max + margin
        else:
            lower_bound = safe_mm - 10
            upper_bound = safe_mm + 10

        fig = px.scatter(tof_df, x="Time", y="ToF (mm)", color="color", title="Distanza (ToF) — ultimi minuti",
                         color_discrete_map=color_discrete_map)
        fig.update_traces(showlegend=False)  # Rimuove la legenda automatica duplicata

        fig.add_hrect(y0=lower_bound, y1=upper_bound, fillcolor="#98fb98", opacity=0.3, line_width=0)  # light green
        # Only connect points below threshold, outliers (red) are not connected
        safe_df = tof_df[tof_df["color"] == "SAFE"]
        alert_df = tof_df[tof_df["color"] == "ALERT"]
        fig.add_scatter(x=safe_df["Time"], y=safe_df["ToF (mm)"], mode="lines+markers", name="SAFE", line=dict(color=color_discrete_map["SAFE"]))
        fig.add_scatter(x=alert_df["Time"], y=alert_df["ToF (mm)"], mode="markers", name="ALERT", marker=dict(color=color_discrete_map["ALERT"]))
    else:
        fig = None

    return [summary, status_df, fig, ev_df, last_debug, dd_update]

def handle_clear_events():
    # Clear the events dataframe and also return empty plot and reset dropdown
    with lock:
        cleared_df = clear_events_df()
    empty_fig = None
    empty_dd_update = gr.update(choices=[], value=None)
    return [cleared_df, empty_fig, empty_dd_update]
