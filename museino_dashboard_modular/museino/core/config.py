from __future__ import annotations
import os
import os.path as op
from dataclasses import dataclass

@dataclass
class Config:
    udp_ip: str = "0.0.0.0"
    udp_port: int = 5005
    safe_mm: int = 800
    win_sec: int = 300
    max_points: int = 20000
    max_events_in_table: int = 0  # 0 = no limit
    hyst_mm: int = 100
    min_dwell_sec: float = 0.8
    demo: bool = False
    export_dir: str = "./exports"

def load_config() -> Config:
    cfg = Config(
        udp_ip=os.getenv("MUSEINO_UDP_IP", "0.0.0.0"),
        udp_port=int(os.getenv("MUSEINO_UDP_PORT", "5005")),
        safe_mm=int(os.getenv("MUSEINO_SAFE_MM", "800")),
        win_sec=int(os.getenv("MUSEINO_WINDOW_SEC", "300")),
        max_points=int(os.getenv("MUSEINO_MAX_POINTS", "20000")),
        max_events_in_table=int(os.getenv("MUSEINO_MAX_EVENTS_IN_TABLE", "0") or "0"),
        hyst_mm=int(os.getenv("MUSEINO_HYST_MM", "60")),
        min_dwell_sec=float(os.getenv("MUSEINO_MIN_DWELL", "0.8")),
        demo=os.getenv("MUSEINO_DEMO", "0") == "1",
        export_dir=op.abspath(os.getenv("MUSEINO_EXPORT_DIR", "./exports"))
    )
    os.makedirs(cfg.export_dir, exist_ok=True)
    return cfg
