
from __future__ import annotations
import pandas as pd
import gradio as gr

def empty_timeseries_df() -> "pd.DataFrame":
    return pd.DataFrame({ "Time": pd.to_datetime([], unit="s"), "ToF (mm)": [], "color": [] })

def build_layout():
    with gr.Row():
        with gr.Column(scale=2):
            summary_md = gr.Markdown("⏳ Avvio...")
        with gr.Column(scale=1):
            cam_dd = gr.Dropdown(label="Camera", choices=[], value=None)
            safe_slider = gr.Slider(0, 2000, value=800, step=10, label="Distanza di sicurezza (mm)")
            with gr.Row():
                # Removed clear_btn as per user request since it does not work
                pass

    status_table = gr.Dataframe(label="📊 Stato attuale camere", interactive=False)

    tof_plot = gr.Plot(
        value=None,
        label="Distanza (ToF) — ultimi minuti"
    )

    events_table = gr.Dataframe(headers=["time","cam_id","event","value"], interactive=False)
    last_json = gr.JSON(label="Ultimo pacchetto (debug)")

    return {
        "summary_md": summary_md,
        "cam_dd": cam_dd,
        "safe_slider": safe_slider,
        # Removed clear_btn from return dict
        "status_table": status_table,
        "tof_plot": tof_plot,
        "events_table": events_table,
        "last_json": last_json,
    }
