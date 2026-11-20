#include <LiquidCrystal.h>
#include <AccelStepper.h>
#include <EEPROM.h>
#include <stdio.h>

// Define pins
const uint8_t LCD_RS = A0;
const uint8_t LCD_EN = A1;
const uint8_t LCD_D4 = A2;
const uint8_t LCD_D5 = A3;
const uint8_t LCD_D6 = A4;
const uint8_t LCD_D7 = A5;

const uint8_t ENCODER_CLK_PIN = 6;   // Rotary Encoder Channel A
const uint8_t ENCODER_DT_PIN = 7;    // Rotary Encoder Channel B
const uint8_t ENCODER_BUTTON_PIN = 5; // Rotary Encoder push button

const uint8_t STEP_PIN = 3;   // Stepper motor - Step
const uint8_t DIR_PIN = 4;    // Stepper motor - Direction
const uint8_t ENABLE_PIN = 2; // Stepper motor - Enable

const uint8_t REMOTE_START_PIN = 10; // Remote signal pin
const uint8_t REMOTE_SOLENOID_1_PIN = 9;
const uint8_t REMOTE_SOLENOID_2_PIN = 8;

const uint8_t LIMIT_SWITCH_PIN_1 = 11; // Currently unused
const uint8_t LIMIT_SWITCH_PIN_2 = 12; // Currently unused

// Define constants
const uint8_t LCD_COLUMNS = 16;
const uint8_t LCD_ROWS = 2;

const unsigned long BUTTON_DEBOUNCE_MS = 35;

// Display refresh (currenly unused)
const unsigned long DISPLAY_REFRESH_MS = 250;

// TODO: to remove??? (MICROSTEP_SETTING * STEPS_PER_REVOLUTION * DEFAULT_RPM) / 60.0f = 333.333
// const float STEPS_PER_REVOLUTION = 200.0f;
// const int   MICROSTEP_SETTING = 2;
// const float DEFAULT_RPM = 50.0f;

const float DEFAULT_SPEEDSTEPSPERSEC = 250.0f; // [steps per second]
const float ABSOLUTE_MIN_SPEED = 50.0f; // [steps per second]
const float ABSOLUTE_MAX_SPEED = 500.0f; // [steps per second]
const float SPEED_STEP = 10.0f; // [steps per second]
const float ACCELERATION = 1000.0f;

const long DEFAULT_END_POSITION_1 = 600;
const long DEFAULT_END_POSITION_2 = -600;
const long POSITION_EDIT_STEP = 10;
const uint32_t SETTINGS_MAGIC = 0x504D5031UL; // fixed marker value used to tell whether the EEPROM data is valid. "PMP1" stands for Pump version 1

// Setup drivers for LCD and stepper motors
LiquidCrystal lcd(LCD_RS, LCD_EN, LCD_D4, LCD_D5, LCD_D6, LCD_D7);
AccelStepper stepper(AccelStepper::DRIVER, STEP_PIN, DIR_PIN);


// State model
enum Screen {
  SCREEN_HOME,
  SCREEN_MENU,
  SCREEN_EDIT,
  SCREEN_COUNT
};

struct StoredSettings {
  uint32_t magic;
  float speedStepsPerSec;
  long endPosition1;
  long endPosition2;
};

enum MenuItem {
  MENU_BACK,
  MENU_MODE,
  MENU_MANUAL_MOVE,
  MENU_SPEED,
  MENU_END_1,
  MENU_END_2,
  MENU_MID_POINT,
  MENU_ENABLE,
  MENU_ITEM_COUNT
};

enum PumpMode {
  PUMP_OFF,
  PUMP_IDLE,
  PUMP_MANUAL,
  PUMP_MANUAL_FORWARD,
  PUMP_MANUAL_REVERSE,
  PUMP_AUTO_RUNNING,
  PUMP_AUTO_STOPPING
};

enum PumpControlMode {
  CONTROL_LOCAL,
  CONTROL_REMOTE,
  CONTROL_COUNT
};

const char *const MENU_ITEM_LABELS[MENU_ITEM_COUNT] = {
  "..Back",
  "MODE",
  "MANUAL",
  "SPEED",
  "END STOP 1",
  "END STOP 2",
  "MIDDLE POSITION",
  "STOP BEHAVIOUR"
};

const char *const CONTROL_MODE_LABELS[CONTROL_COUNT] = {
  "LOCAL",
  "REMOTE"
};

struct PumpConfig {
  float speedStepsPerSec;
  long endPosition1;
  long endPosition2;
  long startPosition;
  long targetPosition; // For manual movement
  bool enableWhenStopped;
};

struct PumpState {
  PumpMode mode;
  PumpControlMode controlMode;
  bool autoDirectionToEnd1;
};

struct Button {
  uint8_t pin;
  bool stableState;
  bool lastReading;
  unsigned long lastChangeMs;
  bool fell;
  bool rose;
};

struct InputState {
  int encoderDelta;
  bool encoderPressed;
  bool remoteRunCommand;
  
};

struct UiState {
  Screen currentScreen;
  MenuItem selectedMenuItem;
  bool displayDirty;
  unsigned long lastDisplayMs;
  char lastLine0[17];
  char lastLine1[17];
};

// Initial settings
PumpConfig pumpConfig = {
  DEFAULT_SPEEDSTEPSPERSEC, // old code: (MICROSTEP_SETTING * STEPS_PER_REVOLUTION * DEFAULT_RPM) / 60.0f,
  DEFAULT_END_POSITION_1,
  DEFAULT_END_POSITION_2,
  0, // startPosition
  0, // targetPosition
  true // enableWhenStopped
};

PumpState pumpState = {
  PUMP_IDLE,
  CONTROL_LOCAL,
  true
};

UiState uiState = {
  SCREEN_HOME,
  MENU_BACK,
  true,
  0,
  {0},
  {0}
};

Button encoderButton = {ENCODER_BUTTON_PIN, HIGH, HIGH, 0, false, false};
Button remoteButton = {REMOTE_START_PIN, HIGH, HIGH, 0, false, false};

int previousEncoderClk = HIGH;
bool settingsSavePending = false;

void initializeButton(Button &button);
void initializeRemoteButton(Button &button);
void updateButton(Button &button, unsigned long nowMs);
void recalculateStartPosition();
void loadStoredSettings();
void markSettingsDirty();
void saveStoredSettingsIfNeeded();
void markDisplayDirty();
void pollInputs(InputState &inputs, unsigned long nowMs);
void updatePumpControl(const InputState &inputs);
void updateMenuController(const InputState &inputs);
void handleHomeScreen(const InputState &inputs);
void handleMenuScreen(const InputState &inputs);
void handleEditScreen(const InputState &inputs);
void handleRemoteScreen(const InputState &inputs);
void requestManualMove();
void startAutoCycle();
void requestAutoStop();
void requestPumpIdle();
void requestPumpOff();
void refreshPumpOffIdle();
void syncMotorEnable();
void serviceStepper();
void serviceAutoMotion();
void renderDisplayIfNeeded(unsigned long nowMs);
void renderHomeScreen();
void renderMenuScreen();
void renderEditScreen();
void writePaddedLine(uint8_t row, const char *text);
void writeLineIfChanged(uint8_t row, const char *text);
// bool isMotionActive();
int wrapIndex(int value, int count);
const char *menuItemToText(MenuItem item);
const char *controlModeToText(PumpControlMode mode);


// Setup section
void setup() {
  pinMode(ENCODER_CLK_PIN, INPUT_PULLUP);
  pinMode(ENCODER_DT_PIN, INPUT_PULLUP);
  pinMode(ENABLE_PIN, OUTPUT);
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(REMOTE_SOLENOID_1_PIN, OUTPUT);
  pinMode(REMOTE_SOLENOID_2_PIN, OUTPUT);

  initializeButton(encoderButton);
  initializeRemoteButton(remoteButton);

  // Set remote control pins for solenoid control to low (both sets off)
  digitalWrite(REMOTE_SOLENOID_1_PIN, LOW);
  digitalWrite(REMOTE_SOLENOID_2_PIN, LOW);

  syncMotorEnable();
  digitalWrite(LED_BUILTIN, LOW);

  lcd.begin(LCD_COLUMNS, LCD_ROWS);
  lcd.clear();
  strcpy(uiState.lastLine0, "");
  strcpy(uiState.lastLine1, "");

  loadStoredSettings();
  previousEncoderClk = digitalRead(ENCODER_CLK_PIN);

  stepper.setMaxSpeed(pumpConfig.speedStepsPerSec);
  stepper.setSpeed(0);
  stepper.setAcceleration(ACCELERATION);
  stepper.setCurrentPosition(pumpConfig.startPosition);

  // Serial.begin(9600);
}

// Main loop
void loop() {
  const unsigned long nowMs = millis();
  InputState inputs = {0, false, false};

  serviceStepper(); // UpdateStepperMotor
  pollInputs(inputs, nowMs);
  updatePumpControl(inputs);
  updateMenuController(inputs);
  saveStoredSettingsIfNeeded();
  renderDisplayIfNeeded(nowMs);
}

void initializeButton(Button &button) {
  pinMode(button.pin, INPUT_PULLUP);
  button.stableState = digitalRead(button.pin);
  button.lastReading = button.stableState;
  button.lastChangeMs = millis();
  button.fell = false;
  button.rose = false;
}

void initializeRemoteButton(Button &button) {
  pinMode(button.pin, INPUT_PULLUP); // Maybe INPUT is better if it actually connect does not work here?
  button.stableState = digitalRead(button.pin);
  button.lastReading = button.stableState;
  button.lastChangeMs = millis();
  button.fell = false;
  button.rose = false;
}

void updateButton(Button &button, unsigned long nowMs) {
  const bool reading = digitalRead(button.pin);
  button.fell = false;
  button.rose = false;

  if (reading != button.lastReading) {
    button.lastReading = reading;
    button.lastChangeMs = nowMs;
  }

  if ((nowMs - button.lastChangeMs) >= BUTTON_DEBOUNCE_MS && reading != button.stableState) {
    button.stableState = reading;
    button.fell = (button.stableState == LOW);
    button.rose = (button.stableState == HIGH);
  }
}

void recalculateStartPosition() {
  pumpConfig.startPosition = (pumpConfig.endPosition1 + pumpConfig.endPosition2) / 2;
}

void loadStoredSettings() {
  StoredSettings storedSettings;
  EEPROM.get(0, storedSettings);

  if (storedSettings.magic != SETTINGS_MAGIC) {
    recalculateStartPosition();
    return;
  }

  pumpConfig.speedStepsPerSec = storedSettings.speedStepsPerSec;
  pumpConfig.endPosition1 = storedSettings.endPosition1;
  pumpConfig.endPosition2 = storedSettings.endPosition2;
  recalculateStartPosition();
}

void markSettingsDirty() {
  settingsSavePending = true;
}

void saveStoredSettingsIfNeeded() {
  if (!settingsSavePending) {
    return;
  }

  const StoredSettings storedSettings = {
    SETTINGS_MAGIC,
    pumpConfig.speedStepsPerSec,
    pumpConfig.endPosition1,
    pumpConfig.endPosition2
  };

  EEPROM.put(0, storedSettings);
  settingsSavePending = false;
}

void markDisplayDirty() {
  uiState.displayDirty = true;
}

void pollInputs(InputState &inputs, unsigned long nowMs) {
  updateButton(encoderButton, nowMs);
  updateButton(remoteButton, nowMs);

  static uint8_t lastState = 0;
  static int8_t accum = 0;

  const uint8_t state = (digitalRead(ENCODER_CLK_PIN) << 1) | digitalRead(ENCODER_DT_PIN);

  static const int8_t table[16] = {
    0, -1,  1,  0,
    1,  0,  0, -1,
   -1,  0,  0,  1,
    0,  1, -1,  0
  };

  accum += table[(lastState << 2) | state];
  lastState = state;

  // EC11E15244G1 is 30 detents / 15 pulses, so emit once per detent
  if (state == 0b00 || state == 0b11) {
    if (accum >= 2) {
      inputs.encoderDelta = 1;
      accum = 0;
    } else if (accum <= -2) {
      inputs.encoderDelta = -1;
      accum = 0;
    }
  }

  inputs.encoderPressed = encoderButton.fell;
  inputs.remoteRunCommand = (remoteButton.stableState == LOW);

}

void updateMenuController(const InputState &inputs) {
  if (inputs.encoderDelta != 0 || inputs.encoderPressed) {
    markDisplayDirty();
  }

  switch (uiState.currentScreen) {
    case SCREEN_HOME:
      handleHomeScreen(inputs);
      break;
    case SCREEN_MENU:
      handleMenuScreen(inputs);
      break;
    case SCREEN_EDIT:
      handleEditScreen(inputs);
      break;
    case SCREEN_COUNT:
      break;
  }
}

void updatePumpControl(const InputState &inputs) {
  if (pumpState.controlMode == CONTROL_REMOTE) {
    if (inputs.remoteRunCommand && pumpState.mode != PUMP_AUTO_RUNNING) {
      startAutoCycle();
      markDisplayDirty();
    } else if (!inputs.remoteRunCommand && pumpState.mode == PUMP_AUTO_RUNNING) {
      requestAutoStop();
      markDisplayDirty();
    }
    return;
  }

  // Only let the encoder button control the pump from the home screen.
  if (!inputs.encoderPressed || uiState.currentScreen != SCREEN_HOME) {
    return;
  }

  if (pumpState.mode == PUMP_AUTO_RUNNING) {
    requestAutoStop();
  } else if (pumpState.mode == PUMP_IDLE ||
             pumpState.mode == PUMP_OFF) {
    startAutoCycle();
  }
  markDisplayDirty();
}

void handleHomeScreen(const InputState &inputs) {
  if (inputs.encoderDelta != 0) {
    uiState.currentScreen = SCREEN_MENU;
    markDisplayDirty();
  }
}

void handleMenuScreen(const InputState &inputs) {
  if (inputs.encoderPressed) {
    if (uiState.selectedMenuItem == MENU_BACK){
      uiState.currentScreen = SCREEN_HOME;
    } else {
      uiState.currentScreen = SCREEN_EDIT;
    }
    markDisplayDirty();
  }

  if (inputs.encoderDelta != 0) {
    uiState.selectedMenuItem = static_cast<MenuItem>(
      wrapIndex(static_cast<int>(uiState.selectedMenuItem) + inputs.encoderDelta, MENU_ITEM_COUNT)
    );
    markDisplayDirty();
  }
}

void handleEditScreen(const InputState &inputs) {

  if (inputs.encoderPressed) {
    switch (uiState.selectedMenuItem) {
      case MENU_SPEED:
      case MENU_END_1:
      case MENU_END_2:
        markSettingsDirty();
        break;
      default:
        break;
    }
    uiState.currentScreen = SCREEN_MENU;
    markDisplayDirty();
    return;
  }

  if (inputs.encoderDelta != 0){ 
    switch (uiState.selectedMenuItem) {
      case MENU_BACK:
        break;
      case MENU_MODE:
        pumpState.controlMode = static_cast<PumpControlMode>(
          wrapIndex(static_cast<int>(pumpState.controlMode) + inputs.encoderDelta, CONTROL_COUNT)
        );
        break;
      case MENU_MANUAL_MOVE:
        if (pumpState.mode != PUMP_MANUAL) {
          pumpConfig.targetPosition = stepper.currentPosition();
        }
        pumpConfig.targetPosition += inputs.encoderDelta * POSITION_EDIT_STEP;
        requestManualMove();
        break;
      case MENU_SPEED:
        pumpConfig.speedStepsPerSec += inputs.encoderDelta * SPEED_STEP;
        if (pumpConfig.speedStepsPerSec < ABSOLUTE_MIN_SPEED) {
          pumpConfig.speedStepsPerSec = ABSOLUTE_MIN_SPEED;
        } else if (pumpConfig.speedStepsPerSec > ABSOLUTE_MAX_SPEED) {
          pumpConfig.speedStepsPerSec = ABSOLUTE_MAX_SPEED;
        }
        stepper.setMaxSpeed(pumpConfig.speedStepsPerSec);
        break;
      case MENU_END_1:
        pumpConfig.endPosition1 += inputs.encoderDelta * POSITION_EDIT_STEP;
        recalculateStartPosition();
        break;
      case MENU_END_2:
        pumpConfig.endPosition2 += inputs.encoderDelta * POSITION_EDIT_STEP;
        recalculateStartPosition();
        break;
      case MENU_ENABLE:
        pumpConfig.enableWhenStopped = !pumpConfig.enableWhenStopped;
        refreshPumpOffIdle();
        break;
      case MENU_MID_POINT:
        break; // TODO: FINISH THIS
      case MENU_ITEM_COUNT:
        break;
    }
  markDisplayDirty();
  }
}

void startAutoCycle() {
  pumpState.mode = PUMP_AUTO_RUNNING;
  pumpState.autoDirectionToEnd1 = true;
  stepper.setMaxSpeed(pumpConfig.speedStepsPerSec);
  stepper.moveTo(pumpConfig.startPosition);
  digitalWrite(REMOTE_SOLENOID_1_PIN, HIGH);
  digitalWrite(REMOTE_SOLENOID_2_PIN, HIGH);
  syncMotorEnable();
  // Serial.println("Auto cycle start");
}

void requestManualMove() {
  pumpState.mode = PUMP_MANUAL;
  stepper.setMaxSpeed(pumpConfig.speedStepsPerSec);
  stepper.moveTo(pumpConfig.targetPosition);
  digitalWrite(REMOTE_SOLENOID_1_PIN, HIGH);
  digitalWrite(REMOTE_SOLENOID_2_PIN, HIGH);
  syncMotorEnable();
  // Serial.println("Auto cycle start");
}

void requestAutoStop() {
  if (pumpState.mode == PUMP_AUTO_RUNNING) {
    pumpState.mode = PUMP_AUTO_STOPPING;
    stepper.moveTo(pumpConfig.startPosition);
    digitalWrite(REMOTE_SOLENOID_1_PIN, HIGH);
    digitalWrite(REMOTE_SOLENOID_2_PIN, HIGH);
    syncMotorEnable();
  }
}

void requestPumpIdle() {
  pumpState.mode = PUMP_IDLE;
  stepper.setSpeed(0.0f);
  digitalWrite(REMOTE_SOLENOID_1_PIN, LOW);
  digitalWrite(REMOTE_SOLENOID_2_PIN, LOW);
  pumpConfig.targetPosition = stepper.currentPosition();
  syncMotorEnable();
}

void requestPumpOff() {
  pumpState.mode = PUMP_OFF;
  stepper.stop();
  stepper.setSpeed(0.0f);
  digitalWrite(REMOTE_SOLENOID_1_PIN, LOW);
  digitalWrite(REMOTE_SOLENOID_2_PIN, LOW);
  pumpConfig.targetPosition = stepper.currentPosition();
  syncMotorEnable();
}

void refreshPumpOffIdle(){
  if (pumpState.mode == PUMP_OFF ||
      pumpState.mode == PUMP_IDLE){
        pumpState.mode = pumpConfig.enableWhenStopped ? PUMP_IDLE : PUMP_OFF;
        syncMotorEnable();
      }
}

void syncMotorEnable() {
  digitalWrite(ENABLE_PIN, pumpState.mode == PUMP_OFF ? HIGH : LOW);
}

void serviceStepper() {
  syncMotorEnable();

  switch (pumpState.mode) {
    case PUMP_OFF:
      return;
    case PUMP_IDLE:
      return;
    case PUMP_MANUAL:
      serviceManualMotion();
      return;
    case PUMP_MANUAL_FORWARD:
      stepper.setSpeed(pumpConfig.speedStepsPerSec);
      stepper.runSpeed();
      return;
    case PUMP_MANUAL_REVERSE:
      stepper.setSpeed(-pumpConfig.speedStepsPerSec);
      stepper.runSpeed();
      return;
    case PUMP_AUTO_RUNNING:
    case PUMP_AUTO_STOPPING:
      serviceAutoMotion();
      return;
  }
}

void serviceManualMotion() {
  stepper.run();

  if (stepper.distanceToGo() != 0) {
    return;
  }
  
  if (pumpConfig.enableWhenStopped){
    requestPumpIdle();
  } else {
    requestPumpOff();
  }
  markDisplayDirty();
}

void serviceAutoMotion() {
  stepper.run();

  if (stepper.distanceToGo() != 0) {
    return;
  }

  pumpConfig.targetPosition = stepper.currentPosition();

  if (pumpState.mode == PUMP_AUTO_STOPPING) {
    if (pumpConfig.enableWhenStopped){
      requestPumpIdle();
    } else {
      requestPumpOff();
    }
    markDisplayDirty();
    // Serial.println("Auto cycle stopped");
    return;
  }

  if (pumpState.autoDirectionToEnd1) {
    stepper.moveTo(pumpConfig.endPosition1);
    digitalWrite(REMOTE_SOLENOID_1_PIN, HIGH);
    digitalWrite(REMOTE_SOLENOID_2_PIN, LOW);
  } else {
    stepper.moveTo(pumpConfig.endPosition2);
    digitalWrite(REMOTE_SOLENOID_1_PIN, LOW);
    digitalWrite(REMOTE_SOLENOID_2_PIN, HIGH);
  }

  pumpState.autoDirectionToEnd1 = !pumpState.autoDirectionToEnd1;
}

// bool isMotionActive() {
//   return pumpState.mode != PUMP_IDLE;
// }

int wrapIndex(int value, int count) {
  while (value < 0) {
    value += count;
  }

  while (value >= count) {
    value -= count;
  }

  return value;
}

const char *menuItemToText(MenuItem item) {
  if (item < 0 || item >= MENU_ITEM_COUNT) {
    return "Unknown";
  }
  return MENU_ITEM_LABELS[item];
}

const char *controlModeToText(PumpControlMode mode) {
  if (mode < 0 || mode >= CONTROL_COUNT) {
    return "UNKNOWN";
  }
  return CONTROL_MODE_LABELS[mode];
}

void renderDisplayIfNeeded(unsigned long nowMs) {
  // const unsigned long refreshInterval = isMotionActive() ? MOTION_DISPLAY_REFRESH_MS : IDLE_DISPLAY_REFRESH_MS;

  // Only redraw when the UI has changed, or when enough time has passed.
  // While moving, this greatly reduces the amount of LCD work that can steal time from stepping.
  if (!uiState.displayDirty) { // && (nowMs - uiState.lastDisplayMs) < refreshInterval) {
    return;
  }

  uiState.lastDisplayMs = nowMs;
  uiState.displayDirty = false;

  switch (uiState.currentScreen) {
    case SCREEN_HOME:
      renderHomeScreen();
      break;
    case SCREEN_MENU:
      renderMenuScreen();
      break;
    case SCREEN_EDIT:
      renderEditScreen();
      break;
    case SCREEN_COUNT:
      break;
  }
}

void renderHomeScreen() {
  char line0[17];
  char line1[17];

  snprintf(
    line0,
    sizeof(line0),
    "Spd: %3d %s",
    static_cast<int>(pumpConfig.speedStepsPerSec),
    controlModeToText(pumpState.controlMode)
  );

  switch (pumpState.mode) {
    case PUMP_OFF:
      snprintf(line1, sizeof(line1), "STATUS: OFF");
      break;
    case PUMP_IDLE:
      snprintf(line1, sizeof(line1), "STATUS: IDLE");
      break;
    case PUMP_AUTO_RUNNING:
      snprintf(line1, sizeof(line1), "STATUS: RUNNING");
      break;
    case PUMP_AUTO_STOPPING:
      snprintf(line1, sizeof(line1), "STATUS: STOPPING");
      break;
    case PUMP_MANUAL:
      snprintf(line1, sizeof(line1), "STATUS: MANUAL");
      break;
    case PUMP_MANUAL_FORWARD:
    case PUMP_MANUAL_REVERSE:
      snprintf(line1, sizeof(line1), "STATUS: RUN MAN");
      break;
  }


  writeLineIfChanged(0, line0);
  writeLineIfChanged(1, line1);
}

// void renderMoveScreen() {
//   char line0[17];
//   char line1[17];

//   if (pumpState.mode == PUMP_MANUAL_FORWARD) {
//     snprintf(line0, sizeof(line0), "MOVE FWD");
//   } else if (pumpState.mode == PUMP_MANUAL_REVERSE) {
//     snprintf(line0, sizeof(line0), "MOVE REV");
//   } else {
//     snprintf(line0, sizeof(line0), "MOVE IDLE");
//   }

//   snprintf(line1, sizeof(line1), "POS %ld", stepper.currentPosition());

//   writeLineIfChanged(0, line0);
//   writeLineIfChanged(1, line1);
// }

void renderMenuScreen() {
  char line0[17];
  char line1[17];

  const MenuItem nextMenuItem = static_cast<MenuItem>((uiState.selectedMenuItem + 1) % MENU_ITEM_COUNT);
  snprintf(line0, sizeof(line0), ">%s", menuItemToText(uiState.selectedMenuItem));
  snprintf(line1, sizeof(line1), " %s", menuItemToText(nextMenuItem));

  writeLineIfChanged(0, line0);
  writeLineIfChanged(1, line1);
}

void renderEditScreen() {
  char line0[17];
  char line1[17];

  snprintf(line0, sizeof(line0), "Edit: %s", menuItemToText(uiState.selectedMenuItem));

  switch (uiState.selectedMenuItem) {
    case MENU_MODE:
      snprintf(line1, sizeof(line1), "%s", controlModeToText(pumpState.controlMode));
      break;
    case MENU_MANUAL_MOVE:
      snprintf(line1, sizeof(line1), "Target: %ld", pumpConfig.targetPosition);
      break;
    case MENU_SPEED:
      snprintf(line1, sizeof(line1), "%3d steps/s", static_cast<int>(pumpConfig.speedStepsPerSec));
      break;
    case MENU_END_1:
      snprintf(line1, sizeof(line1), "%ld", pumpConfig.endPosition1);
      break;
    case MENU_END_2:
      snprintf(line1, sizeof(line1), "%ld", pumpConfig.endPosition2);
      break;
    case MENU_MID_POINT:
      snprintf(line1, sizeof(line1), "%ld", pumpConfig.startPosition);
      break;
    case MENU_ENABLE:
      snprintf(line1, sizeof(line1), "%s", 
        pumpConfig.enableWhenStopped ? "Hold during stop" : "Free during stop");
      break;
    case MENU_ITEM_COUNT:
      snprintf(line1, sizeof(line1), "");
      break;
  }

  writeLineIfChanged(0, line0);
  writeLineIfChanged(1, line1);
}


void writeLineIfChanged(uint8_t row, const char *text) {
  char padded[LCD_COLUMNS + 1];
  size_t index = 0;

  while (index < LCD_COLUMNS && text[index] != '\0') {
    padded[index] = text[index];
    index++;
  }

  while (index < LCD_COLUMNS) {
    padded[index] = ' ';
    index++;
  }

  padded[LCD_COLUMNS] = '\0';

  char *last = (row == 0) ? uiState.lastLine0 : uiState.lastLine1;
  if (strncmp(last, padded, LCD_COLUMNS) == 0) {
    return;
  }

  strcpy(last, padded);
  lcd.setCursor(0, row);
  lcd.print(padded);
}

void writePaddedLine(uint8_t row, const char *text) {
  char padded[LCD_COLUMNS + 1];
  size_t index = 0;

  while (index < LCD_COLUMNS && text[index] != '\0') {
    padded[index] = text[index];
    index++;
  }

  while (index < LCD_COLUMNS) {
    padded[index] = ' ';
    index++;
  }

  padded[LCD_COLUMNS] = '\0';
  lcd.setCursor(0, row);
  lcd.print(padded);
}



