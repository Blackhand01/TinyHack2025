# serial2udp.py
import serial, socket, json, time

SERIAL_PORT = '/dev/ttyACM0'       # Windows es: 'COM5'
BAUD        = 921600
SERVER      = ('10.100.18.17', 5005)

sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

while True:
    try:
        with serial.Serial(SERIAL_PORT, BAUD, timeout=1) as ser:
            while True:
                line = ser.readline()          # prende fino a '\n'
                if not line:
                    continue
                text = line.decode('utf-8', 'ignore').strip()
                if not text:
                    continue
                json.loads(text)               # opzionale: valida JSON
                sock.sendto(text.encode('utf-8'), SERVER)
                print('->', text)
    except Exception as e:
        print("Serial error:", e)
        time.sleep(1)  # tenta di riconnettersi
