
from flask import Flask, render_template, request, jsonify
import subprocess
import os
import sys
import shutil
import time

try:
    import serial
except ImportError:
    serial = None


app = Flask(__name__)

BASE_DIR = os.path.dirname(os.path.abspath(__file__))

# USB connection settings
SERIAL_PORT = os.environ.get("PLOTTER_PORT", "").strip()
BAUD_RATE = 115200
ACK_TIMEOUT = 120


def find_python_executable():
    candidates = [
        os.path.join(BASE_DIR, ".venv", "Scripts", "python.exe"),
        os.path.join(BASE_DIR, os.pardir, ".venv", "Scripts", "python.exe"),
    ]

    for path in candidates:
        if os.path.exists(path):
            return os.path.abspath(path)

    return sys.executable


def find_vpype_executable():
    candidates = [
        os.path.join(BASE_DIR, ".venv", "Scripts", "vpype.exe"),
        os.path.join(BASE_DIR, os.pardir, ".venv", "Scripts", "vpype.exe"),
    ]

    for path in candidates:
        if os.path.exists(path):
            return os.path.abspath(path)

    return shutil.which("vpype")


VENV_PYTHON = find_python_executable()
VENV_VPYPE = find_vpype_executable()


@app.route("/")
def index():
    return render_template("index.html")


@app.route("/upload", methods=["POST"])
def upload():
    file = request.files.get("file")

    if not file or not file.filename:
        return jsonify({
            "success": False,
            "message": "Please choose an image first."
        }), 400

    img_path = os.path.join(BASE_DIR, "input.png")
    bmp_path = os.path.join(BASE_DIR, "input.bmp")
    svg_path = os.path.join(BASE_DIR, "output.svg")
    gcode_path = os.path.join(BASE_DIR, "final.gcode")

    potrace_exe = os.path.join(BASE_DIR, "potrace.exe")

    if not os.path.exists(potrace_exe):
        return jsonify({
            "success": False,
            "message": "The drawing tool could not be found."
        }), 500

    if not VENV_VPYPE:
        return jsonify({
            "success": False,
            "message": "The drawing software could not be found."
        }), 500

    try:
        # Remove an older G-code file so an old result
        # cannot be mistaken for the new drawing.
        if os.path.exists(gcode_path):
            os.remove(gcode_path)

        file.save(img_path)

        # 1. ImageMagick
        subprocess.run(
            [
                "magick",
                "convert",
                img_path,
                "-threshold",
                "50%",
                f"BMP3:{bmp_path}",
            ],
            capture_output=True,
            text=True,
            check=True,
        )

        # 2. Potrace
        subprocess.run(
            [
                potrace_exe,
                bmp_path,
                "-b",
                "svg",
                "-o",
                svg_path,
            ],
            capture_output=True,
            text=True,
            check=True,
        )

        # 3. Vpype
        vpype_cmd_args = [
            VENV_VPYPE,
            "read",
            svg_path,
            "pagesize",
            "8.5inx11in",
            "linesort",
            "gwrite",
            "-p",
            "gcode",
            gcode_path,
        ]

        result = subprocess.run(
            vpype_cmd_args,
            capture_output=True,
            text=True,
            cwd=BASE_DIR,
        )

        if result.returncode != 0:
            print("Vpype error:", result.stderr or result.stdout)

            return jsonify({
                "success": False,
                "message": "Could not convert the image into drawing instructions."
            }), 500

        if os.path.exists(gcode_path):
            return jsonify({
                "success": True,
                "message": "Your drawing is ready!"
            })

        return jsonify({
            "success": False,
            "message": "The drawing instructions could not be created."
        }), 500

    except subprocess.CalledProcessError as e:
        print("Command error:", e.stderr or e.stdout or str(e))

        return jsonify({
            "success": False,
            "message": "An error occurred while preparing your drawing."
        }), 500

    except Exception as e:
        print("Upload error:", str(e))

        return jsonify({
            "success": False,
            "message": "Something went wrong while preparing your drawing."
        }), 500


@app.route("/send", methods=["POST"])
def send():
    gcode_path = os.path.join(BASE_DIR, "final.gcode")

    if not os.path.exists(gcode_path):
        return jsonify({
            "success": False,
            "message": "Please prepare a drawing first."
        }), 400

    if serial is None:
        return jsonify({
            "success": False,
            "message": "USB communication is not installed."
        }), 500

    if not SERIAL_PORT:
        return jsonify({
            "success": False,
            "message": "The plotter connection is not configured yet."
        }), 400

    try:
        with serial.Serial(
            SERIAL_PORT,
            BAUD_RATE,
            timeout=ACK_TIMEOUT
        ) as connection:

            # Allow the ESP32 time to restart after USB connection.
            time.sleep(2)
            connection.reset_input_buffer()

            with open(gcode_path, "r", encoding="utf-8") as gcode_file:
                for line_number, line in enumerate(gcode_file, start=1):
                    command = line.strip()

                    if not command:
                        continue

                    connection.write((command + "\n").encode("utf-8"))
                    connection.flush()

                    response = connection.readline().decode(
                        "utf-8", errors="replace"
                    ).strip()

                    if not response:
                        raise TimeoutError(
                            f"No response received at line {line_number}."
                        )

                    if response.lower().startswith("error"):
                        raise RuntimeError(
                            f"Plotter error at line {line_number}: {response}"
                        )

                    if response.lower() != "ok":
                        raise RuntimeError(
                            f"Unexpected response at line {line_number}: {response}"
                        )

        return jsonify({
            "success": True,
            "message": "Drawing completed!"
        })

    except Exception as e:
        print("Sending error:", str(e))

        return jsonify({
            "success": False,
            "message": "The plotter could not complete the drawing. Check its connection."
        }), 500


if __name__ == "__main__":
    app.run(debug=True, host="0.0.0.0", port=5000)
