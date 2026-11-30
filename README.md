# Mini 2D Plotter

A mini 2D pen plotter that converts digital images into G-code instructions and uses an ESP32-C3 microcontroller to control two stepper motors and a servo motor.

The project combines a Python-based image-processing application with embedded firmware to create a system that can reproduce drawings on paper.

---

## 1. Project Overview

The main goal is to build a small, affordable 2D plotter.

A user uploads an image through a web interface. The software processes the image, converts it into vector paths, and generates G-code. The G-code is then intended to be sent to an ESP32-C3, which controls the plotter's movement and pen position.

The project is divided into two main parts:

- **Software:** Image upload, image processing, vectorization, G-code generation, and communication with the microcontroller.
- **Hardware:** ESP32-C3, stepper motors, motor drivers, servo motor, and the mechanical plotter structure.

The first version uses USB serial communication.

## 2. How the Project Works

The complete intended workflow is:

                   SYSTEM ARCHITECTURE
                            
                           USER
                            |
                            v
                  +---------------------+
                  |    WEB INTERFACE    |
                  |     HTML / CSS      |
                  +---------------------+
                            |
                            v
                  +---------------------+
                  |   FLASK APPLICATION |
                  |       Python        |
                  +---------------------+
                            |
                            v
              IMAGE PROCESSING PIPELINE
              =========================

                  +---------------------+
                  |     IMAGEMAGICK     |
                  |   Image Preparation|
                  +---------------------+
                            |
                            v
                  +---------------------+
                  |       POTRACE       |
                  |     Bitmap -> SVG  |
                  +---------------------+
                            |
                            v
                  +---------------------+
                  |        VPYPE        |
                  |      SVG -> G-code |
                  +---------------------+
                            |
                            |
                  USB SERIAL CONNECTION
                            |
                            v
              PLOTTER CONTROL
              ===============

                  +---------------------+
                  |       ESP32-C3      |
                  |   G-code Interpreter|
                  +---------------------+
                     /        |        \
                    /         |         \
                   v          v          v
             +---------+ +---------+ +---------+
             | X MOTOR | | Y MOTOR | |  SERVO  |
             | 28BYJ-48| | 28BYJ-48| | PEN LIFT|
             +---------+ +---------+ +---------+
                   \          |          /
                    \         |         /
                     v        v        v
                  +---------------------+
                  |    FINAL DRAWING    |
                  |      ON PAPER       |
                  +---------------------+


### Step 1: Image Upload

The user opens the Flask web interface and selects an image.

The HTML interface sends the selected file to the Python application through the `/upload` route.

The application saves the uploaded image as `input.png`.

### Step 2: Image Preparation – ImageMagick

ImageMagick prepares the image for tracing.

The application uses a threshold operation to convert the image into a black-and-white bitmap.

This is important because Potrace works with bitmap images and needs clear shapes to trace.

**Input:** Uploaded image.

**Output:** `input.bmp`.

### Step 3: Vectorization – Potrace

Potrace converts the bitmap into an SVG file.

But why SVG?

An ordinary image is made of pixels. An SVG contains vector paths that describe shapes using mathematical coordinates.

A plotter needs paths to follow with its pen, rather than a grid of pixels.

**Input:** `input.bmp`.

**Output:** `output.svg`.

### Step 4: Path Processing and G-code Generation – vpype

vpype processes the SVG and prepares its paths for plotting.

The current application uses:

- `read`: Loads the SVG.
- `pagesize`: Sets the drawing page size to 8.5 × 11 inches.
- `linesort`: Reorders paths to improve drawing efficiency.
- `gwrite`: Exports the paths as G-code using the G-code plugin.

**Input:** `output.svg`.

**Output:** `final.gcode`.

### Step 5: Sending G-code to the ESP32-C3

The generated G-code contains movement instructions.

The intended next step is to send these instructions from the Python application to the ESP32-C3 through USB serial communication.

The ESP32 reads the commands line by line, interprets them, and controls the motors and servo.

The firmware uses serial communication at 115200 baud.

Each command is expected to receive an `ok` response before the next command is sent. This prevents the computer from sending instructions faster than the controller can process them.

### Step 6: Physical Drawing

The ESP32 controls:

- The X-axis stepper motor.
- The Y-axis stepper motor.
- The servo motor that raises and lowers the pen.

Together, these movements allow the plotter to reproduce the uploaded drawing on paper.

---

## 3. Understanding G-code

G-code is a language used to describe movement and operations for machines such as CNC machines and plotters.

The generated file contains commands that describe where the plotter should move.

Some commands used in the current project include:

| Command | Meaning |
|---|---|
| `G20` | Use inches as the measurement unit |
| `G21` | Use millimeters as the measurement unit |
| `G17` | Select the XY working plane |
| `G90` | Use absolute positioning |
| `G91` | Use relative positioning |
| `G00` | Rapid movement |
| `G01` | Linear movement |
| `M2` | End of program |

For example:

```gcode
G20
G17
G90
G00 X1.0 Y2.0
G01 X3.0 Y2.0
M2
```

This example selects inches, the XY plane, and absolute positioning, then performs two movements and ends the program.

**Important project-specific detail:**

The current firmware also uses the movement commands to determine pen state:

- `G00`: Pen up.
- `G01`: Pen down.

This is a convention used by the current project implementation, not a universal rule for all G-code controllers.

Explicit Z-axis commands are also handled by the firmware for pen positioning.

The Python application generates the G-code. The ESP32 firmware is responsible for interpreting and executing it.

---

## 4. Software Components

| Component | Responsibility |
|---|---|
| Python | Main application logic |
| Flask | Web server and upload handling |
| HTML/CSS/JavaScript | User interface |
| ImageMagick | Image preparation and thresholding |
| Potrace | Bitmap-to-SVG conversion |
| vpype | SVG path processing |
| vpype-gcode | G-code export |
| PlatformIO | Firmware development and compilation |
| ESP32 Arduino framework | Microcontroller programming |
| ESP32Servo | Servo motor control |
| PySerial | USB serial communication from Python |

### Why use separate software components?

Each tool has a specific responsibility.

Instead of writing one large program that handles everything, the project uses specialized tools:

- ImageMagick handles image preparation.
- Potrace handles vectorization.
- vpype handles vector paths and G-code generation.
- Flask connects the processing pipeline to the user interface.
- The ESP32 firmware handles the physical machine.

This makes the project easier to understand, maintain, and improve.

---

## 5. Hardware Components

The planned first hardware version uses:

| Component | Quantity | Purpose |
|---|---:|---|
| ESP32-C3 | 1 | Main controller |
| 28BYJ-48 stepper motor | 2 | X and Y movement |
| ULN2003 driver board | 2 | Controls the stepper motors |
| SG-series servo motor | 1 | Pen lifting and lowering |
| USB cable | 1 | Programming and serial communication |
| External power supply | As required | Powers motors and servo |


---

## 6. Project Structure

The project is organized into the following main files and folders:

```text
2D-plotter-MC/
│
├── app.py
│
├── templates/
│   └── index.html
│
├── firmware/
│   └── src/
│       └── main.cpp
│
├── platformio.ini
│
├── potrace.exe
│
├── README.md
│
└── .gitignore
```

### Important files

**`app.py`**

The main Python application.

Responsibilities:
- Starts the Flask web server.
- Displays the web interface.
- Receives uploaded images.
- Executes ImageMagick, Potrace, and vpype.
- Generates `final.gcode`.
- Provides the endpoint for sending G-code to the plotter.

**`templates/index.html`**

The user interface.

Responsibilities:
- Allows users to select an image.
- Sends the image to Flask.
- Displays processing status.
- Provides the button to start drawing after successful preparation.

**`firmware/src/main.cpp`**

The ESP32 firmware.

Responsibilities:
- Initializes the ESP32.
- Reads G-code from USB serial.
- Interprets movement commands.
- Controls the two stepper motors.
- Controls the pen-lift servo.
- Sends responses to the computer.

**`platformio.ini`**

The PlatformIO configuration file.

It defines the board, framework, source directory, and required firmware libraries.

**`final.gcode`**

The generated machine instructions.

This file is created when an image is processed. It is a generated file and should not normally be committed to Git.

---

## 7. Installation and Required Tools

### 7.1 Python

Required version: **Python 3.13.17**

Download:

https://www.python.org/downloads/release/python-31317/

### 7.2 ImageMagick

Download:

https://imagemagick.org/download/

### 7.3 Potrace

Download:

https://potrace.sourceforge.net/

### 7.4 vpype and vpype-gcode

vpype:

https://github.com/abey79/vpype

vpype-gcode:

https://github.com/plottertools/vpype-gcode

### 7.5 PlatformIO

https://platformio.org/

### 7.6 ESP32 libraries

The firmware uses the Arduino framework and ESP32Servo library.

The library dependency is declared in `platformio.ini`.

---

## 8. Running the Software

### Step 1: Open the project

Open the `2D-plotter-MC` folder in Visual Studio Code.

### Step 2: Activate the Python environment

On Windows PowerShell:

```powershell
.venv\Scripts\Activate.ps1
```

### Step 3: Start the Flask application

```powershell
python app.py
```

### Step 4: Open the interface

In a browser, visit:

```text
http://127.0.0.1:5000
```

### Step 5: Prepare a drawing

1. Select an image.
2. Click **PREPARE DRAWING**.
3. Wait for the image-processing pipeline to finish.
4. The application generates `final.gcode`.

### Step 6: Start the plotter

Once the ESP32 is connected, configured, and tested, the **START DRAWING** button can be used to send the G-code through USB serial.

The serial port must be configured correctly before sending.

---
