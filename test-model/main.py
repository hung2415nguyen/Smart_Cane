# main.py — MQTT LAN (Mosquitto) receiver for ESP32-CAM, YOLO inference, publish JSON
import json, time, sys, signal
import numpy as np
import cv2
import paho.mqtt.client as mqtt
from ultralytics import YOLO

# ==== MQTT (LAN) ====
MQTT_HOST = "localhost"          # nếu chạy cùng máy với broker; hoặc đặt IP Wi-Fi của Mac
MQTT_PORT = 1883
TOPIC_IMAGE = "cam/image"
TOPIC_JSON  = "smartcane/detections"   # ESP32 Master lắng nghe JSON duy nhất

# ==== YOLO ====
MODEL_PATH = "best.pt"           # đặt file cạnh script
CONF_THRESHOLD = 0.45
IMG_SIZE = 320
DRAW = True

model = YOLO(MODEL_PATH)

def safe_imshow(name, img):
    try:
        cv2.imshow(name, img)
        cv2.waitKey(1)
    except cv2.error:
        pass

def best_detection(results):
    if not results or len(results)==0: return None, -1.0, None
    r0 = results[0]
    if r0.boxes is None or len(r0.boxes)==0: return None, -1.0, None
    xyxy = r0.boxes.xyxy.cpu().numpy()
    conf = r0.boxes.conf.cpu().numpy()
    cls  = r0.boxes.cls.cpu().numpy().astype(int)
    names = r0.names
    bi = int(np.argmax(conf))
    label = names.get(int(cls[bi]), str(int(cls[bi])))
    c = float(conf[bi])
    x1,y1,x2,y2 = map(int, xyxy[bi])
    return label, c, (x1,y1,x2,y2)

# ==== MQTT Callbacks (API v2 để khỏi cảnh báo) ====
def on_connect(client, userdata, flags, reason_code, properties):
    print(f"[MQTT] Connected rc={reason_code}")
    client.subscribe(TOPIC_IMAGE, qos=0)

def on_message(client, userdata, msg):
    if msg.topic != TOPIC_IMAGE: 
        return

    nparr = np.frombuffer(msg.payload, np.uint8)
    img = cv2.imdecode(nparr, cv2.IMREAD_COLOR)
    if img is None:
        print("[ERR] imdecode failed")
        return

    t0 = time.time()
    results = model(img, imgsz=IMG_SIZE, verbose=False)
    label, conf, box = best_detection(results)
    dt_ms = (time.time()-t0)*1000.0

    if label is not None and conf >= CONF_THRESHOLD:
        payload = json.dumps({"label": label, "score": round(float(conf), 4)})
        client.publish(TOPIC_JSON, payload, qos=0)
        print(f"[PUB] {payload}  {dt_ms:.1f} ms")
        if DRAW and box:
            x1,y1,x2,y2 = box
            cv2.rectangle(img,(x1,y1),(x2,y2),(0,255,0),2)
            cv2.putText(img,f"{label}:{conf:.2f}",(x1,max(0,y1-8)),
                        cv2.FONT_HERSHEY_SIMPLEX,0.6,(0,255,0),2)
    else:
        # <<< QUAN TRỌNG: luôn publish JSON unknown trên TOPIC_JSON
        payload = json.dumps({"label": "unknown", "score": 0.0})
        client.publish(TOPIC_JSON, payload, qos=0)
        print(f"[PUB] {payload}  {dt_ms:.1f} ms")

    if DRAW:
        safe_imshow("YOLO Detection", img)

def cleanup(*_):
    try: cv2.destroyAllWindows()
    except: pass
    sys.exit(0)

def main():
    signal.signal(signal.SIGINT, cleanup)
    signal.signal(signal.SIGTERM, cleanup)

    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2)
    client.on_connect = on_connect
    client.on_message = on_message
    client.reconnect_delay_set(min_delay=1, max_delay=10)

    print("[MQTT] Connecting LAN broker...")
    client.connect(MQTT_HOST, MQTT_PORT, keepalive=60)
    client.loop_forever()

if __name__ == "__main__":
    main()
