# Implementation Plan - ESP32-CAM Cigarette Butt Detection with Roboflow

This plan addresses the "error 40" camera initialization issue, implements the Roboflow object detection API for cigarette butts (colillas), and sets up the compilation and flashing process on Windows using the local Arduino IDE installation.

## User Review Required

> [!IMPORTANT]
> **Understanding "Error 40":**
> In the ESP32 log output (e.g., `E (40) camera: ...`), the number `(40)` is **not** an error code. It is the time in milliseconds since the board booted when the log was printed. The actual error message follows the colon (for example, `Camera probe failed with error 0x20001` or `Detected camera not supported`).
>
> To resolve this issue, we must check:
> 1. **Ribbon Cable:** The camera module's ribbon cable is very fragile. Please disconnect power, open the black latch on the FPC connector, re-seat the camera cable completely flat and straight, and close the latch.
> 2. **Power Supply:** The ESP32-CAM requires a lot of current during camera initialization and Wi-Fi transmission. Ensure you are using a high-quality USB cable and connecting it to a stable 5V source (like a USB 3.0 port or external power supply).
> 3. **Pin Configuration:** Ensure we define the correct camera pins for the **AI-Thinker ESP32-CAM** (the most common model).

> [!WARNING]
> We will write the code to send captured frames to the Roboflow API directly from the ESP32 using a secure HTTPS connection. This requires the ESP32 to have enough heap memory. We will set the camera frame size to `FRAMESIZE_QVGA` or `FRAMESIZE_SVGA` to optimize memory usage and speed up the API requests.

## Proposed Changes

We will create the Arduino project in the workspace `c:\Users\catao\OneDrive\Escritorio\esp32 CAMERA`. Since the folder is named `esp32 CAMERA`, the main sketch must be named `esp32 CAMERA.ino` for the Arduino IDE toolchain to compile it correctly.

---

### ESP32-CAM Firmware

#### [NEW] [esp32 CAMERA.ino](file:///c:/Users/catao/OneDrive/Escritorio/esp32%20CAMERA/esp32%20CAMERA.ino)
- Implement ESP32-CAM initialization and Wi-Fi connection.
- Define a function `detectCigaretteButt()` that takes a camera frame (`fb->buf`), makes an HTTPS POST request to the Roboflow Inference API with the raw JPEG bytes, and parses the JSON response using `ArduinoJson`.
- Toggle the built-in flash LED (pin 4) or status LED (pin 33) when a cigarette butt is successfully detected.
- Implement a simple Web Server so you can:
  - Access a web page to see a live camera view.
  - Trigger detection manually via a web interface or view the results on a beautiful dashboard.

#### [NEW] [board_config.h](file:///c:/Users/catao/OneDrive/Escritorio/esp32%20CAMERA/board_config.h)
- Define standard camera pin numbers for the AI-Thinker ESP32-CAM board.
- Provide options for other models (e.g., ESP-EYE, M5Stack) in case your board is different.

---

## Verification Plan

### Automated Compilation Test
We will compile the project using the local `arduino-cli` installed in your Arduino IDE folder:
```powershell
& "C:\Users\catao\AppData\Local\Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe" compile --fqbn esp32:esp32:esp32cam "c:\Users\catao\OneDrive\Escritorio\esp32 CAMERA"
```

### Flashing the Board
We will flash the compiled binary to the ESP32-CAM connected on the COM port (we will verify which COM port is active, e.g., COM3, COM7, etc.):
```powershell
& "C:\Users\catao\AppData\Local\Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe" upload -p COM7 --fqbn esp32:esp32:esp32cam "c:\Users\catao\OneDrive\Escritorio\esp32 CAMERA"
```

### Manual Verification
1. Open the Serial Monitor at 115200 baud to check if the camera initializes without errors (no more `E (40) camera:` failures) and connects to the `Alumnos_UDD` Wi-Fi.
2. Obtain the local IP address printed in the Serial Monitor.
3. Access `http://<ESP32_IP>/` in a web browser to test the live stream and trigger Roboflow detections.
4. Place a cigarette butt in front of the camera and verify if the Serial Monitor or the web dashboard successfully reports the detection with its confidence score.
