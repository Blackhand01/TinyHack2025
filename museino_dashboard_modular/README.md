
# MuseINO Dashboard (modular)

This is a modular Gradio dashboard for Arduino **Nicla Vision** UDP streams.
- Realtime chart (ToF distance)
- Live status table per camera
- ALERT enter/exit with hysteresis + debounce
- CSV export with whitelisted download path

## Run
```bash
uv pip install -e .  # or: pip install -e .
python -m museino.app
```
Set environment variables as needed (see `museino/core/config.py`).
