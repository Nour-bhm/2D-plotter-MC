
#include <Arduino.h>
#include <ESP32Servo.h>
#include <math.h>

// X motor: ULN2003 IN1, IN2, IN3, IN4
const int X_PINS[4] = {2, 3, 4, 5};

// Y motor: ULN2003 IN1, IN2, IN3, IN4
const int Y_PINS[4] = {6, 7, 8, 10};

// Servo signal
const int SERVO_PIN = 1;

// CONFIGURATION

// Calibration placeholders: must be calibrated
float X_STEPS_PER_MM = 100.0;
float Y_STEPS_PER_MM = 100.0;

// Delay between motor half steps
const unsigned int STEP_DELAY_US = 1200;

// Servo positions
const int PEN_UP_ANGLE = 90;
const int PEN_DOWN_ANGLE = 45;

Servo penServo;

// Remember pen state
bool penIsDown = false;
bool penStateKnown = false;

// Current machine position (mm)
float currentX = 0.0;
float currentY = 0.0;

// G-code settings
bool absoluteMode = true;
float unitScale = 1.0;

// 28BYJ-48 HALF-STEP SEQUENCE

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

// MOTOR CONTROL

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

// PEN CONTROL - SERVO / Z AXIS

void penUp() {

  // Do nothing if pen is already up
  if (penStateKnown && !penIsDown) {
    return;
  }

  penServo.write(PEN_UP_ANGLE);
  delay(350);

  penIsDown = false;
  penStateKnown = true;
}

void penDown() {

  // Do nothing if pen is already down
  if (penStateKnown && penIsDown) {
    return;
  }

  penServo.write(PEN_DOWN_ANGLE);
  delay(350);

  penIsDown = true;
  penStateKnown = true;
}

// XY MOVEMENT

void moveTo(float targetX, float targetY) {

  // Convert target coordinates from mm to steps
  long targetStepsX = lround(targetX * X_STEPS_PER_MM);
  long targetStepsY = lround(targetY * Y_STEPS_PER_MM);

  long currentStepsX = lround(currentX * X_STEPS_PER_MM);
  long currentStepsY = lround(currentY * Y_STEPS_PER_MM);

  // Calculate distance to travel
  long deltaX = targetStepsX - currentStepsX;
  long deltaY = targetStepsY - currentStepsY;

  // Determine motor directions
  int directionX = (deltaX >= 0) ? 1 : -1;
  int directionY = (deltaY >= 0) ? 1 : -1;

  // Number of steps for each motor
  long stepsX = labs(deltaX);
  long stepsY = labs(deltaY);

  long maxSteps = max(stepsX, stepsY);

  if (maxSteps == 0) {
    currentX = targetX;
    currentY = targetY;
    return;
  }

  long accumulatorX = 0;
  long accumulatorY = 0;

  // Move both motors together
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

  // Update remembered position
  currentX = targetX;
  currentY = targetY;
}

// G-CODE VALUE EXTRACTION

bool getValue(String line, char letter, float &value) {

  int index = line.indexOf(letter);

  if (index == -1) {
    return false;
  }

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

// G-CODE PROCESSING

void processGCode(String line) {

  line.trim();
  line.toUpperCase();

  if (line.length() == 0) {
    return;
  }

  // Remove comments
  int comment = line.indexOf(';');

  if (comment >= 0) {
    line = line.substring(0, comment);
    line.trim();
  }

  if (line.length() == 0) {
    return;
  }

  // Extract exact command
  int commandEnd = 0;

  while (commandEnd < line.length() &&
         line.charAt(commandEnd) != ' ' &&
         line.charAt(commandEnd) != '\t') {

    commandEnd++;
  }

  String command = line.substring(0, commandEnd);

  // UNIT SELECTION

  if (command == "G20") {
    unitScale = 25.4;
    Serial.println("ok");
    return;
  }

  if (command == "G21") {
    unitScale = 1.0;
    Serial.println("ok");
    return;
  }

  // POSITIONING MODE

  if (command == "G90") {
    absoluteMode = true;
    Serial.println("ok");
    return;
  }

  if (command == "G91") {
    absoluteMode = false;
    Serial.println("ok");
    return;
  }

  // XY PLANE

  if (command == "G17") {
    Serial.println("ok");
    return;
  }

  // END PROGRAM

  if (command == "M2" || command == "M30") {

    penUp();

    releaseMotor(X_PINS);
    releaseMotor(Y_PINS);

    Serial.println("ok");
    return;
  }

  // PEN CONTROL FROM G00 / G01

  if (command == "G0" || command == "G00") {
    penUp();
  }

  else if (command == "G1" || command == "G01") {
    penDown();
  }

  // Explicit Z command can also control the pen
  float z;

  if (getValue(line, 'Z', z)) {

    if (z <= 0.0) {
      penUp();
    }
    else {
      penDown();
    }
  }

  // XY MOVEMENT

  if (command == "G0" || command == "G00" ||
      command == "G1" || command == "G01") {

    float x = currentX;
    float y = currentY;

    float valueX;
    float valueY;

    bool hasX = getValue(line, 'X', valueX);
    bool hasY = getValue(line, 'Y', valueY);

    if (hasX) {

      valueX *= unitScale;

      x = absoluteMode
          ? valueX
          : currentX + valueX;
    }

    if (hasY) {

      valueY *= unitScale;

      y = absoluteMode
          ? valueY
          : currentY + valueY;
    }

    moveTo(x, y);

    Serial.println("ok");
    return;
  }

  // UNKNOWN COMMAND

  Serial.println("error: unsupported command");
}

// SETUP

void setup() {

  Serial.begin(115200);

  // Configure motor pins
  for (int i = 0; i < 4; i++) {

    pinMode(X_PINS[i], OUTPUT);
    pinMode(Y_PINS[i], OUTPUT);
  }

  releaseMotor(X_PINS);
  releaseMotor(Y_PINS);

  // Configure servo
  penServo.setPeriodHertz(50);
  penServo.attach(SERVO_PIN, 500, 2400);

  // Start with pen raised
  penUp();

  Serial.println();
  Serial.println("================================");
  Serial.println("MINI 2D PLOTTER READY");
  Serial.println("ESP32-C3");
  Serial.println("USB SERIAL: 115200");
  Serial.println("WAITING FOR G-CODE");
  Serial.println("================================");
}

// MAIN LOOP

void loop() {

  if (Serial.available()) {

    String line = Serial.readStringUntil('\n');

    processGCode(line);
  }
}
