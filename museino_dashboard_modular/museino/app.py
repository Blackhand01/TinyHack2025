from __future__ import annotations
import os
import threading
import gradio as gr

from .core.config import load_config
from .core.udp import udp_listener
from .ui.components import build_layout
from .ui.update import snapshot_state, handle_clear_events

def main():
    cfg = load_config()

    # Start background threads
    threading.Thread(target=udp_listener, args=(cfg.udp_ip, cfg.udp_port, cfg.safe_mm, cfg.hyst_mm, cfg.min_dwell_sec), daemon=True).start()
    # Removed demo_generator thread as per request

    with gr.Blocks(title="MuseINO Dashboard", fill_height=True) as demo:
        gr.Markdown("# 🖼️ MuseINO — Nicla Vision Dashboard")
        comps = build_layout()

        # Timer realtime
        timer = gr.Timer(1.0, active=True)
        timer.tick(
            fn=lambda cam, safe: snapshot_state(cam, safe, cfg.win_sec, cfg.max_events_in_table),
            inputs=[comps["cam_dd"], comps["safe_slider"]],
            outputs=[comps["summary_md"], comps["status_table"], comps["tof_plot"], comps["events_table"], comps["last_json"], comps["cam_dd"]],
        )

        comps["clear_btn"].click(fn=handle_clear_events, inputs=None, outputs=[comps["events_table"], comps["tof_plot"], comps["cam_dd"]])
        # Removed download button click handler as per request

    demo.launch(
        server_name="0.0.0.0",
        server_port=int(os.getenv("PORT", "7860")),
        allowed_paths=[cfg.export_dir],
    )

if __name__ == "__main__":
    main()
