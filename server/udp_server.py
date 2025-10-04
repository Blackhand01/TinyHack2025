import json, socket, time

UDP_IP = "0.0.0.0"
UDP_PORT = 5005
sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
sock.bind((UDP_IP, UDP_PORT))

print(f"[UDP] listening on {UDP_IP}:{UDP_PORT}")

while True:
    data, addr = sock.recvfrom(4096)
    line = data.decode("utf-8", errors="ignore").strip()
    if not line:
        continue
    try:
        msg = json.loads(line)
        ts = msg.get("ts", time.time())
        cam = msg.get("cam_id")
        mode = msg.get("mode")
        tof  = msg.get("tof_mm")
        fps  = msg.get("fps")
        print(f"[{addr[0]}] ts={ts:.3f} cam={cam} mode={mode} tof={tof}mm fps={fps}")
        # TODO: push a dashboard / DB / tracker
    except json.JSONDecodeError:
        print("bad json:", line[:200])
