
from __future__ import annotations
import time
import threading
from collections import defaultdict, deque
from typing import Dict, Deque, Tuple

# Lock globale per proteggere le strutture dati condivise tra thread
# Necessario per evitare race conditions nei dati UDP e degli eventi
data_lock = threading.Lock()

def get_current_timestamp() -> float:
    """
    Restituisce il timestamp corrente in secondi dall'epoca Unix.
    Utilizzato per sincronizzare i dati temporali ricevuti via UDP.
    """
    return time.time()

# Strutture dati condivise per memorizzare lo stato dell'applicazione
# latest_data_by_camera: contiene l'ultimo pacchetto ricevuto per ogni camera
latest_data_by_camera: Dict[str, dict] = {}
# time_series_by_camera: serie temporale dei dati per ogni camera (timestamp, distanza, fps, conteggio persone)
# Utilizza deque con maxlen per limitare la memoria utilizzata
time_series_by_camera: Dict[str, Deque[Tuple[float, float, float, float]]] = defaultdict(lambda: deque(maxlen=20000))
# event_log: log degli eventi di allarme e altre notifiche
event_log: Deque[dict] = deque(maxlen=100000)

# Stati di allarme e offset di timestamp per ogni camera
# alert_states_by_camera: traccia se una camera è in allarme e quando è iniziato
alert_states_by_camera: Dict[str, dict] = defaultdict(lambda: {"in_alert": False, "t_start": None, "last_change": None})
# timestamp_offsets_by_camera: offset per normalizzare timestamp relativi in assoluti
timestamp_offsets_by_camera: Dict[str, float] = {}

def clear_all_data():
    """
    Pulisce tutti i dati di misurazione e stati.
    Chiamato all'avvio per garantire uno stato pulito.
    """
    global latest_data_by_camera, time_series_by_camera, event_log, alert_states_by_camera, timestamp_offsets_by_camera
    latest_data_by_camera.clear()
    time_series_by_camera.clear()
    event_log.clear()
    alert_states_by_camera.clear()
    timestamp_offsets_by_camera.clear()
