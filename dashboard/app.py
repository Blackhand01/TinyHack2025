from __future__ import annotations
import os
import sys
import threading
import gradio as gr

# Aggiunge il percorso corrente per importare moduli locali
sys.path.insert(0, '.')

from core.config import load_configuration
from core.udp import udp_listener
from ui.components import create_interface_layout
from ui.update import snapshot_state
from core.state import clear_all_data

def main():
    """
    Funzione principale dell'applicazione.
    Carica la configurazione, pulisce i dati precedenti, avvia il listener UDP in background e lancia l'interfaccia Gradio.
    """
    configuration = load_configuration()
    # Pulisce tutti i dati di misurazione per garantire uno stato pulito all'avvio
    clear_all_data()

    # Avvia thread in background per ascoltare pacchetti UDP
    threading.Thread(target=udp_listener, kwargs={
        "udp_ip_address": configuration.udp_ip_address,
        "udp_port_number": configuration.udp_port_number,
        "safe_distance_mm": configuration.safe_distance_mm,
        "hysteresis_mm": configuration.hysteresis_mm,
        "min_dwell_seconds": configuration.min_dwell_seconds
    }, daemon=True).start()
    # Thread demo_generator rimosso come richiesto

    # Crea l'interfaccia Gradio
    with gr.Blocks(title="MuseINO Dashboard", fill_height=True) as demo:
        gr.Markdown("# 🖼️ MuseINO — Nicla Vision Dashboard")
        interface_components = create_interface_layout()

        # Timer per aggiornamenti in tempo reale ogni secondo
        timer = gr.Timer(1.0, active=True)
        timer.tick(
            fn=lambda selected_camera, safe_distance: snapshot_state(selected_camera, safe_distance, configuration.window_seconds, configuration.max_events_in_table),
            inputs=[interface_components["camera_dropdown"], interface_components["safe_distance_slider"]],
            outputs=[interface_components["summary_markdown"], interface_components["status_data_table"], interface_components["distance_plot"], interface_components["events_data_table"], interface_components["last_received_json"], interface_components["camera_dropdown"]],
        )

        # Handler per clear_btn rimosso come richiesto
        # Handler per download button rimosso come richiesto

    # Lancia il server Gradio
    demo.launch(
        server_name="0.0.0.0",
        server_port=int(os.getenv("PORT", "7860")),
        allowed_paths=[configuration.export_directory],  # Permette download dalla directory di esportazione
    )

if __name__ == "__main__":
    main()
