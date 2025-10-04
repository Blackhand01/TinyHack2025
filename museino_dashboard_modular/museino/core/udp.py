
from __future__ import annotations
import socket, json, math
from typing import Tuple, Dict, Any
from .state import lock, latest_by_cam, series_by_cam
from .normalization import normalize_ts
from .alerts import process_alert

def _ensure_msg(msg: dict, addr: Tuple[str, int]) -> dict:
    msg = dict(msg)
    if "ts" not in msg:
        import time
        msg["ts"] = time.time()
    if "cam_id" not in msg:
        msg["cam_id"] = f"{addr[0]}:{addr[1]}"
    if "tof_mm" not in msg and "reading" in msg:
        msg["tof_mm"] = int(msg["reading"])
    msg.setdefault("fps", None)
    msg.setdefault("people", None)
    msg.setdefault("mode", "tof")
    return msg

def udp_listener(udp_ip: str, udp_port: int, safe_mm: int, hyst_mm: int, min_dwell_sec: float):
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind((udp_ip, udp_port))
    print(f"[UDP] Listening on {udp_ip}:{udp_port}")

    while True:
        try:
            data, addr = sock.recvfrom(8192)
            line = data.decode("utf-8", errors="ignore").strip()
            if not line:
                continue
            msg = json.loads(line)
            msg = _ensure_msg(msg, addr)

            cam = msg["cam_id"]
            ts  = normalize_ts(cam, float(msg["ts"]))
            tof = float(msg.get("tof_mm")) if msg.get("tof_mm") is not None else None
            fps = float(msg.get("fps")) if msg.get("fps") is not None else float("nan")
            ppl = float(msg.get("people")) if msg.get("people") is not None else None
            if ppl is None and tof is not None:
                ppl = 1.0 if tof < safe_mm else 0.0

            with lock:
                msg["ts"] = ts
                msg["people"] = ppl
                msg["fps"] = fps if not (fps != fps) else None  # NaN -> None
                latest_by_cam[cam] = msg

                if tof is not None:
                    series_by_cam[cam].append((
                        ts, tof,
                        fps if fps == fps else float("nan"),
                        ppl if ppl is not None else float("nan")
                    ))
                    process_alert(cam, tof, ts, safe_mm, hyst_mm, min_dwell_sec)

        except json.JSONDecodeError:
            print("[UDP] Bad JSON")
        except Exception as e:
            print("[UDP] Error:", e)
