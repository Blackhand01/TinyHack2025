
from __future__ import annotations
import socket, json, math
import sys
import os
from typing import Tuple, Dict, Any

# Aggiunge il percorso per importare moduli locali
sys.path.insert(0, os.path.dirname(os.path.dirname(__file__)))
from core.state import data_lock, latest_data_by_camera, time_series_by_camera
from core.normalization import normalize_timestamp
from core.alerts import process_alert

def _ensure_message(message: dict, address: Tuple[str, int]) -> dict:
    """
    Assicura che il messaggio UDP abbia tutti i campi necessari.
    Aggiunge timestamp se mancante, ID camera basato sull'indirizzo IP, ecc.
    """
    message = dict(message)
    if "ts" not in message:
        import time
        message["ts"] = time.time()
    if "cam_id" not in message:
        message["cam_id"] = f"{address[0]}:{address[1]}"
    if "tof_mm" not in message and "reading" in message:
        message["tof_mm"] = int(message["reading"])
    message.setdefault("fps", None)
    message.setdefault("people", None)
    message.setdefault("mode", "tof")
    return message

def udp_listener(udp_ip_address: str, udp_port_number: int, safe_distance_mm: int, hysteresis_mm: int, min_dwell_seconds: float):
    """
    Ascolta pacchetti UDP dalle camere MuseINO.
    Elabora i dati ricevuti, normalizza timestamp, aggiorna strutture dati e gestisce allarmi.
    """
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind((udp_ip_address, udp_port_number))
    print(f"[UDP] Listening on {udp_ip_address}:{udp_port_number}")

    while True:
        try:
            data, address = sock.recvfrom(8192)
            line = data.decode("utf-8", errors="ignore").strip()
            if not line:
                continue
            # Decodifica il messaggio JSON
            message = json.loads(line)
            message = _ensure_message(message, address)

            camera_id = message["cam_id"]
            timestamp = normalize_timestamp(camera_id, float(message["ts"]))

            if "event" in message:
                # Messaggio evento
                with data_lock:
                    from core.state import event_log
                    event_log.append(message)
                continue  # Non elaborare come telemetria

            # Telemetria
            distance_mm = float(message.get("tof_mm")) if message.get("tof_mm") is not None else None
            frames_per_second = float(message.get("fps")) if message.get("fps") is not None else float("nan")
            people_count = float(message.get("people")) if message.get("people") is not None else None
            # Nuovo formato Arduino: usa "count" se presente
            if people_count is None:
                count = message.get("count")
                if count is not None:
                    people_count = float(count)
                elif distance_mm is not None:
                    people_count = 1.0 if distance_mm < safe_distance_mm else 0.0

            with data_lock:
                # Aggiorna il messaggio con dati elaborati
                message["ts"] = timestamp
                message["people"] = people_count
                message["fps"] = frames_per_second if not (frames_per_second != frames_per_second) else None  # NaN -> None
                latest_data_by_camera[camera_id] = message

                if distance_mm is not None:
                    # Aggiungi alla serie temporale
                    time_series_by_camera[camera_id].append((
                        timestamp, distance_mm,
                        frames_per_second if frames_per_second == frames_per_second else float("nan"),
                        people_count if people_count is not None else float("nan")
                    ))
                    # Elabora allarme (adattato per conteggio)
                    process_alert(camera_id, distance_mm, timestamp, safe_distance_mm, hysteresis_mm, min_dwell_seconds)

        except json.JSONDecodeError:
            print("[UDP] Bad JSON")
        except Exception as e:
            print("[UDP] Error:", e)
