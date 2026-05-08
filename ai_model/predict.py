import cv2
import numpy as np
import requests
import time
from pathlib import Path

# ─────────────────────────────────────────
# CONFIG
# ─────────────────────────────────────────
STREAM_URL = "http://192.168.1.253/stream"   # Change to your ESP32 IP
import os
BASE_DIR = os.path.dirname(os.path.abspath(__file__))
MODEL_PATH = os.path.join(BASE_DIR, "keras_model.h5")
LABELS_PATH = os.path.join(BASE_DIR, "labels.txt")
IMG_SIZE = (224, 224)
CONFIDENCE_THRESHOLD = 0.6

# ─────────────────────────────────────────
# Check files
# ─────────────────────────────────────────
if not Path(MODEL_PATH).exists():
    print("\n[ERROR] keras_model.h5 not found")
    print("Place the file in the same folder as this script.")
    exit()

if not Path(LABELS_PATH).exists():
    print("\n[ERROR] labels.txt not found")
    exit()

# ─────────────────────────────────────────
# Load TensorFlow
# ─────────────────────────────────────────
try:
    import tensorflow as tf
    from tf_keras.models import load_model
except:
    print("[ERROR] TensorFlow not installed. Run: pip install tensorflow")
    exit()

print("[INFO] Loading model...")
model = load_model(MODEL_PATH, compile=False)
print("[INFO] Model loaded")

# ─────────────────────────────────────────
# Load labels
# ─────────────────────────────────────────
with open(LABELS_PATH, "r") as f:
    class_names = [line.strip().split(" ",1)[-1] for line in f.readlines()]

print("[INFO] Labels:", class_names)

# ─────────────────────────────────────────
# MJPEG stream reader
# ─────────────────────────────────────────
def stream_frames(url):
    print("[INFO] Connecting to:", url)
    stream = requests.get(url, stream=True)
    bytes_data = bytes()

    for chunk in stream.iter_content(chunk_size=4096):
        bytes_data += chunk
        a = bytes_data.find(b'\xff\xd8')
        b = bytes_data.find(b'\xff\xd9')
        if a != -1 and b != -1:
            jpg = bytes_data[a:b+2]
            bytes_data = bytes_data[b+2:]
            frame = cv2.imdecode(np.frombuffer(jpg, dtype=np.uint8), cv2.IMREAD_COLOR)
            if frame is not None:
                yield frame

# ─────────────────────────────────────────
# Preprocess
# ─────────────────────────────────────────
def preprocess(frame):
    img = cv2.resize(frame, IMG_SIZE)
    img = cv2.cvtColor(img, cv2.COLOR_BGR2RGB)
    img = img.astype(np.float32) / 127.5 - 1
    return np.expand_dims(img, axis=0)

# ─────────────────────────────────────────
# Main loop
# ─────────────────────────────────────────
fps_time = time.time()
frame_count = 0
text = "Initializing..."  # ← fix: initialize before loop
color = (0, 0, 255)       # ← fix: initialize before loop

for frame in stream_frames(STREAM_URL):

    # Predict only every 2 frames (faster)
    frame_count += 1
    if frame_count % 2 == 0:
        data = preprocess(frame)
        prediction = model.predict(data, verbose=0)[0]
        idx = np.argmax(prediction)
        confidence = prediction[idx]

        if confidence >= CONFIDENCE_THRESHOLD:
            label = class_names[idx]
            text = f"{label} ({confidence*100:.1f}%)"
            color = (0,255,0)
        else:
            text = "No object detected"
            color = (0,0,255)

    # FPS
    if time.time() - fps_time >= 1:
        fps = frame_count
        frame_count = 0
        fps_time = time.time()

    cv2.putText(frame, text, (10,30),
                cv2.FONT_HERSHEY_SIMPLEX, 0.8, color, 2)

    cv2.imshow("ESP32 AI", frame)

    if cv2.waitKey(1) & 0xFF == ord('q'):
        break

cv2.destroyAllWindows()
