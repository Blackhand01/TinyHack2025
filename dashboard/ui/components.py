
from __future__ import annotations
import pandas as pd
import gradio as gr

def empty_time_series_dataframe() -> "pd.DataFrame":
    """
    Restituisce un DataFrame vuoto per la serie temporale.
    Utilizzato quando non ci sono dati da visualizzare.
    """
    return pd.DataFrame({ "Time": pd.to_datetime([], unit="s"), "Distance (mm)": [], "color": [] })

def create_interface_layout():
    """
    Crea il layout dell'interfaccia utente Gradio.
    Organizza i componenti in righe e colonne per una dashboard intuitiva.
    """
    with gr.Row():
        with gr.Column(scale=2):
            # Sommario dello stato delle camere
            summary_markdown = gr.Markdown("⏳ Starting...")
        with gr.Column(scale=1):
            # Dropdown per selezionare la camera
            camera_dropdown = gr.Dropdown(label="Camera", choices=[], value=None)
            # Slider per impostare la distanza di sicurezza
            safe_distance_slider = gr.Slider(0, 1000, value=100, step=10, label="Safe Distance (mm)")
            with gr.Row():
                # Pulsante clear rimosso come richiesto dall'utente
                pass

    # Tabella dello stato attuale delle camere
    status_data_table = gr.Dataframe(label="📊 Current Camera Status", interactive=False)

    # Grafico della distanza nel tempo
    distance_plot = gr.Plot(
        value=None,
        label="Distance (ToF) — Last Minutes"
    )

    # Tabella degli eventi di allarme
    events_data_table = gr.Dataframe(headers=["time","camera_id","event","value"], interactive=False)
    # JSON dell'ultimo pacchetto ricevuto per debug
    last_received_json = gr.JSON(label="Last Packet (Debug)")

    return {
        "summary_markdown": summary_markdown,
        "camera_dropdown": camera_dropdown,
        "safe_distance_slider": safe_distance_slider,
        # clear_btn rimosso dal dizionario di ritorno
        "status_data_table": status_data_table,
        "distance_plot": distance_plot,
        "events_data_table": events_data_table,
        "last_received_json": last_received_json,
    }
