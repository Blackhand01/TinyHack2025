import gradio as gr
import socket
import json
import threading
import time

# UDP settings
UDP_IP = "0.0.0.0"
UDP_PORT = 5005

# Global to store latest data
latest_data = {}

def udp_listener():
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind((UDP_IP, UDP_PORT))
    print(f"[UDP] Listening on {UDP_IP}:{UDP_PORT}")
    while True:
        try:
            data, addr = sock.recvfrom(4096)
            line = data.decode("utf-8", errors="ignore").strip()
            if not line:
                continue
            msg = json.loads(line)
            global latest_data
            latest_data = msg
            print(f"Received: {msg}")
        except json.JSONDecodeError:
            print("Bad JSON:", line[:200])
        except Exception as e:
            print("Error:", e)

# Start UDP listener in a thread
threading.Thread(target=udp_listener, daemon=True).start()

def get_display_text():
    if not latest_data:
        return "Waiting for data..."
    return f"""
**Latest Data from {latest_data.get('cam_id', 'Unknown')}:**

- Timestamp: {latest_data.get('ts', 'N/A'):.3f}
- Mode: {latest_data.get('mode', 'N/A')}
- ToF Distance: {latest_data.get('tof_mm', 'N/A')} mm
- FPS: {latest_data.get('fps', 'N/A')}
"""

def update_display():
    return get_display_text()

with gr.Blocks(title="MuseINO Dashboard") as demo:
    gr.Markdown("# MuseINO Nicla Vision Receiver")
    display = gr.Markdown(value=get_display_text())
    timer = gr.Timer(1)  # Update every 1 second
    timer.tick(update_display, outputs=display)

if __name__ == "__main__":
    demo.launch()
