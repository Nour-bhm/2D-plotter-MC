
#include <Arduino.h>
#include <ESP32Servo.h>
#include <math.h>

// ==========================================
// MINI 2D PLOTTER - ESP32-C3
// 2x 28BYJ-48 + ULN2003 + SG90
// USB Serial - No WiFi
// ==========================================

// IMPORTANT:
// These are provisional GPIO assignments.
// Confirm your exact ESP32-C3 board before wiring.

// X motor: ULN2003 IN1, IN2, IN3, IN4
const int X_PINS[4] = {2, 3, 4, 5};

// Y motor: ULN2003 IN1, IN2, IN3, IN4
const int Y_PINS[4] = {6, 7, 8, 10};

// Servo signal
const int SERVO_PIN = 1;

// ==========================================
// CONFIGURATION
// ==========================================

// These are calibration placeholders.
// They MUST be calibrated for your mechanics.
float X_STEPS_PER_MM = 100.0;
float Y_STEPS_PER_MM = 100.0;

// Stepper speed: microseconds between half-steps
const unsigned int STEP_DELAY_US = 1200;

// Servo positions (adjust for your pen mechanism)
const int PEN_UP_ANGLE = 90;
const int PEN_DOWN_ANGLE = 45;

Servo penServo;

// Current machine position
float currentX = 0.0;
float currentY = 0.0;

// G-code settings
bool absoluteMode = true;
float unitScale = 1.0; // G21 = mm, G20 = inches

bool programRunning = true;

// ==========================================
// 28BYJ-48 HALF-STEP SEQUENCE
// ==========================================

const uint8_t HALF_STEP_SEQUENCE[8] = {
  0b0001,
  0b0011,
  0b0010,
  0b0110,
  0b0100,
  0b1100,
  0b1000,
  0b1001
};

int xPhase = 0;
int yPhase = 0;

void writeMotor(const int pins[4], int phase) {
  uint8_t pattern = HALF_STEP_SEQUENCE[phase];

  for (int i = 0; i < 4; i++) {
    digitalWrite(pins[i], (pattern >> i) & 1);
  }
}

void releaseMotor(const int pins[4]) {
  for (int i = 0; i < 4; i++) {
    digitalWrite(pins[i], LOW);
  }
}

void stepX(int direction) {
  xPhase = (xPhase + direction + 8) % 8;
  writeMotor(X_PINS, xPhase);
}

void stepY(int direction) {
  yPhase = (yPhase + direction + 8) % 8;
  writeMotor(Y_PINS, yPhase);
}

// ==========================================
// PEN CONTROL (Z AXIS)
// ==========================================

void penUp() {
  penServo.write(PEN_UP_ANGLE);
  delay(350);
  Serial.println("PEN UP");
}

void penDown() {
  penServo.write(PEN_DOWN_ANGLE);
  delay(350);
  Serial.println("PEN DOWN");
}

// ==========================================
// XY MOVEMENT
// ==========================================

void moveTo(float targetX, float targetY) {

  long targetStepsX = lround(targetX * X_STEPS_PER_MM);
  long targetStepsY = lround(targetY * Y_STEPS_PER_MM);

  long currentStepsX = lround(currentX * X_STEPS_PER_MM);
  long currentStepsY = lround(currentY * Y_STEPS_PER_MM);

  long deltaX = targetStepsX - currentStepsX;
  long deltaY = targetStepsY - currentStepsY;

  int directionX = (deltaX >= 0) ? 1 : -1;
  int directionY = (deltaY >= 0) ? 1 : -1;

  long stepsX = labs(deltaX);
  long stepsY = labs(deltaY);

  long maxSteps = max(stepsX, stepsY);

  if (maxSteps == 0) return;

  long accumulatorX = 0;
  long accumulatorY = 0;

  for (long i = 0; i < maxSteps; i++) {

    accumulatorX += stepsX;
    accumulatorY += stepsY;

    if (accumulatorX >= maxSteps) {
      stepX(directionX);
      accumulatorX -= maxSteps;
    }

    if (accumulatorY >= maxSteps) {
      stepY(directionY);
      accumulatorY -= maxSteps;
    }

    delayMicroseconds(STEP_DELAY_US);
  }

  currentX = targetX;
  currentY = targetY;

  Serial.print("POSITION X:");
  Serial.print(currentX, 3);
  Serial.print(" Y:");
  Serial.println(currentY, 3);
}

// ==========================================
// G-CODE PARSER
// ==========================================

bool getValue(String line, char letter, float &value) {

  int index = line.indexOf(letter);

  if (index == -1) return false;

  int start = index + 1;
  int end = start;

  while (end < line.length()) {
    char c = line.charAt(end);

    if (c == ' ' || c == '\t' ||
        c == '\r' || c == '\n' ||
        c == ';') {
      break;
    }

    end++;
  }

  value = line.substring(start, end).toFloat();
  return true;
}

void processGCode(String line) {

  line.trim();
  line.toUpperCase();

  if (line.length() == 0) return;

  // Remove comments
  int comment = line.indexOf(';');
  if (comment >= 0) {
    line = line.substring(0, comment);
    line.trim();
  }

  if (line.length() == 0) return;

  // Unit selection
  if (line.startsWith("G20")) {
    unitScale = 25.4;
    Serial.println("OK: INCHES");
    return;
  }

  if (line.startsWith("G21")) {
    unitScale = 1.0;
    Serial.println("OK: MILLIMETERS");
    return;
  }

  // Positioning mode
  if (line.startsWith("G90")) {
    absoluteMode = true;
    Serial.println("OK: ABSOLUTE");
    return;
  }

  if (line.startsWith("G91")) {
    absoluteMode = false;
    Serial.println("OK: RELATIVE");
    return;
  }

  // End program
  if (line.startsWith("M2") || line.startsWith("M30")) {
    programRunning = false;
    penUp();
    releaseMotor(X_PINS);
    releaseMotor(Y_PINS);
    Serial.println("OK: PROGRAM END");
    return;
  }

  // Pen control using Z
  float z;

  if (getValue(line, 'Z', z)) {
    if (z <= 0.0) {
      penUp();
    } else {
      penDown();
    }
  }

  // Movement
  if (line.startsWith("G0") || line.startsWith("G1")) {

    float x = currentX;
    float y = currentY;

    float valueX, valueY;

    bool hasX = getValue(line, 'X', valueX);
    bool hasY = getValue(line, 'Y', valueY);

    if (hasX) {
      valueX *= unitScale;
      x = absoluteMode ? valueX : currentX + valueX;
    }

    if (hasY) {
      valueY *= unitScale;
      y = absoluteMode ? valueY : currentY + valueY;
    }

    moveTo(x, y);
  }

  Serial.println("OK");
}

// ==========================================
// SETUP
// ==========================================

void setup() {

  Serial.begin(115200);

  for (int i = 0; i < 4; i++) {
    pinMode(X_PINS[i], OUTPUT);
    pinMode(Y_PINS[i], OUTPUT);
  }

  releaseMotor(X_PINS);
  releaseMotor(Y_PINS);

  penServo.setPeriodHertz(50);
  penServo.attach(SERVO_PIN, 500, 2400);

  penUp();

  Serial.println();
  Serial.println("================================");
  Serial.println("MINI 2D PLOTTER READY");
  Serial.println("ESP32-C3");
  Serial.println("USB SERIAL: 115200");
  Serial.println("WAITING FOR G-CODE");
  Serial.println("================================");
}

// ==========================================
// MAIN LOOP
// ==========================================

void loop() {

  if (Serial.available()) {

    String line = Serial.readStringUntil('\n');

    if (programRunning) {
      processGCode(line);
    }
  }
}
