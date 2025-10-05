
from __future__ import annotations
import pandas as pd
import gradio as gr

def create_empty_time_series_dataframe() -> "pd.DataFrame":
    """
    Crea e restituisce un DataFrame vuoto per rappresentare una serie temporale.
    Questo DataFrame viene utilizzato quando non ci sono dati disponibili da mostrare nel grafico.
    Le colonne includono: Time (timestamp), Distance (mm) (distanza in millimetri), color (colore per il grafico).
    """
    return pd.DataFrame({
        "Time": pd.to_datetime([], unit="s"),
        "Distance (mm)": [],
        "color": []
    })

def create_interface_layout():
    """
    Crea e restituisce il layout completo dell'interfaccia utente utilizzando Gradio.
    Il layout è organizzato in righe e colonne per rendere la dashboard intuitiva e facile da usare.
    Include componenti per il controllo, la visualizzazione dei dati e il debug.
    Restituisce un dizionario con tutti i componenti creati per poterli aggiornare dinamicamente.
    """
    with gr.Row():
        with gr.Column(scale=2):
            # Componente per mostrare un riepilogo testuale dello stato delle telecamere
            status_summary_markdown = gr.Markdown("⏳ Avvio in corso...")
        with gr.Column(scale=1):
            # Menu a tendina per selezionare quale telecamera visualizzare
            camera_selection_dropdown = gr.Dropdown(
                label="Seleziona Telecamera",
                choices=[],
                value=None
            )
            # Cursore per impostare la distanza minima di sicurezza in millimetri
            safe_distance_slider = gr.Slider(
                minimum=0,
                maximum=1000,
                value=100,
                step=10,
                label="Distanza Sicura (mm)"
            )
            with gr.Row():
                # Spazio riservato per eventuali pulsanti futuri (attualmente vuoto)
                pass

    # Tabella che mostra lo stato corrente di tutte le telecamere con i dati più recenti
    current_status_data_table = gr.Dataframe(
        label="📊 Stato Attuale Telecamere",
        interactive=False
    )

    # Grafico interattivo che mostra la variazione della distanza nel tempo per la telecamera selezionata
    distance_over_time_plot = gr.Plot(
        value=None,
        label="Distanza (ToF) — Ultimi Minuti"
    )

    # Tabella che elenca gli eventi di allarme e altre notifiche importanti
    alarm_events_data_table = gr.Dataframe(
        headers=["tempo", "id_telecamera", "evento", "valore"],
        interactive=False
    )
    # Visualizzatore JSON per mostrare l'ultimo pacchetto di dati ricevuto, utile per il debug
    last_packet_debug_json = gr.JSON(label="Ultimo Pacchetto (Debug)")

    # Restituisce un dizionario con tutti i componenti dell'interfaccia per facilitare gli aggiornamenti
    return {
        "status_summary_markdown": status_summary_markdown,
        "camera_selection_dropdown": camera_selection_dropdown,
        "safe_distance_slider": safe_distance_slider,
        "current_status_data_table": current_status_data_table,
        "distance_over_time_plot": distance_over_time_plot,
        "alarm_events_data_table": alarm_events_data_table,
        "last_packet_debug_json": last_packet_debug_json,
    }
