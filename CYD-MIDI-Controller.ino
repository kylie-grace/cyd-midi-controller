/*******************************************************************
 MIDI Controller Main Launcher for ESP32 Cheap Yellow Display
 Main file - handles setup, menu, and mode switching
 *******************************************************************/

#include <SPI.h>
#if !defined(CYD_FREENOVE)
#include <XPT2046_Touchscreen.h>
#endif
#include <TFT_eSPI.h>
#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEServer.h>
#if !defined(CYD_FREENOVE)
#include <BLE2902.h>
#endif
#if defined(CYD_FREENOVE)
#include <atomic>
#include <host/ble_hs.h>
#include <host/ble_hs_mbuf.h>
#include <host/ble_gatt.h>
#include "midi_host.h"
#include "launcher_return.h"
#include "menu_layout.h"
#endif

// Include mode files
#include "keyboard_mode.h"
#include "sequencer_mode.h"
#include "bouncing_ball_mode.h"
#include "physics_drop_mode.h"
#include "random_generator_mode.h"
#include "xy_pad_mode.h"
#include "arpeggiator_mode.h"
#include "grid_piano_mode.h"
#include "auto_chord_mode.h"
#include "lfo_mode.h"
#include "ui_elements.h"
#include "midi_utils.h"

// Hardware setup
#define XPT2046_IRQ 36
#define XPT2046_MOSI 32
#define XPT2046_MISO 39
#define XPT2046_CLK 25
#define XPT2046_CS 33

// Global objects
#if defined(CYD_FREENOVE)
CydDisplay tft;
#else
SPIClass mySpi = SPIClass(VSPI);
XPT2046_Touchscreen ts(XPT2046_CS, XPT2046_IRQ);
TFT_eSPI tft = TFT_eSPI();
#endif

// BLE MIDI globals
BLECharacteristic *pCharacteristic;
#if defined(CYD_FREENOVE)
std::atomic<bool> deviceConnected{false};
static std::atomic<bool> bleUiChanged{false};
static std::atomic<uint16_t> bleNotifyConnection{BLE_HS_CONN_HANDLE_NONE};
#else
bool deviceConnected = false;
#endif
uint8_t midiPacket[] = {0x80, 0x80, 0x00, 0x60, 0x7F};
#if !defined(CYD_FREENOVE)
esp_gatt_if_t midiGattsIf = ESP_GATT_IF_NONE;
volatile uint16_t midiConnId = 0;
BLE2902 *midiCccd = nullptr;
#endif

// Touch state
TouchState touch;

// App state
AppMode currentMode = MENU;

// Forward declarations
void drawMenu();

// Scalable App Icon System
// To add new apps:
// 1. Add new mode to AppMode enum in common_definitions.h
// 2. Create mode header file (e.g., new_mode.h)
// 3. Include header in this file
// 4. Add to initialization, loop, and enterMode switch statements
// 5. Add entry to apps[] array below
// 6. Add graphics case to drawAppGraphics() function
// 7. Increment numApps
struct AppIcon {
  String name;
  String symbol;
  uint16_t color;
  AppMode mode;
};

#define MAX_APPS 12  // Can easily expand to 3x4 grid
AppIcon apps[] = {
  {"KEYS", "♪", 0xF800, KEYBOARD},     // Red
  {"BEATS", "♫", 0xFD00, SEQUENCER},   // Orange
  {"ZEN", "●", 0xFFE0, BOUNCING_BALL}, // Yellow
  {"DROP", "⬇", 0x07E0, PHYSICS_DROP}, // Green
  {"RNG", "※", 0x001F, RANDOM_GENERATOR}, // Blue
  {"XY PAD", "◈", 0x781F, XY_PAD},     // Purple
  {"ARP", "↗", 0xF81F, ARPEGGIATOR},   // Magenta
  {"GRID", "▣", 0x07FF, GRID_PIANO},   // Cyan
  {"CHORD", "⚘", 0xFBE0, AUTO_CHORD},  // Light Orange
  {"LFO", "", 0xAFE5, LFO}             // Light Green
};

#if defined(CYD_FREENOVE)
static_assert(sizeof(apps) / sizeof(apps[0]) <= 10,
              "Freenove menu needs a new layout before adding more than ten modes");
#endif
int numApps = 10;

bool midiIsConnected() {
#if defined(CYD_FREENOVE)
  return deviceConnected.load() || cydmidiusb::connected();
#else
  return deviceConnected;
#endif
}

const char* midiConnectionLabel() {
#if defined(CYD_FREENOVE)
  if (deviceConnected.load() && cydmidiusb::connected()) return "USB + Bluetooth connected";
  if (cydmidiusb::connected()) return "USB MIDI connected";
#endif
  return deviceConnected ? "Bluetooth connected" : "USB / Bluetooth waiting";
}

#if defined(CYD_FREENOVE)
void cydSendBleMidi(uint8_t cmd, uint8_t note, uint8_t vel) {
  if (!deviceConnected.load() || !pCharacteristic) return;
  const uint16_t connection = bleNotifyConnection.load();
  if (connection == BLE_HS_CONN_HANDLE_NONE) return;
  uint8_t packet[5] = {midiPacket[0], midiPacket[1], cmd, note, vel};
  // The installed NimBLE API copies this local buffer into an owned mbuf.
  // notify_custom consumes it even on error; never free it or retry implicitly.
  auto *buffer = ble_hs_mbuf_from_flat(packet, sizeof(packet));
  if (buffer) (void)ble_gatts_notify_custom(connection, pCharacteristic->getHandle(), buffer);
}

static void pollCydConsole() {
  static char line[40];
  static size_t used = 0;
  static bool overflow = false;
  while (Serial.available()) {
    const char ch = Serial.read();
    if (ch == '\r') continue;
    if (ch != '\n') {
      if (used + 1 < sizeof(line)) line[used++] = ch;
      else overflow = true;
      continue;
    }
    line[used] = 0;
    if (!overflow && !strcmp(line, "status")) {
      Serial.printf("{\"app\":\"CYDMidiController\",\"version\":\"%s\",\"usb\":%s,\"ble\":%s,\"launcher\":%s}\n",
          CYD_PLATFORM_VERSION, cydmidiusb::connected() ? "true" : "false",
          deviceConnected.load() ? "true" : "false", cydLauncherAvailable() ? "true" : "false");
    } else if (!overflow && !strcmp(line, "launcher")) {
      if (!cydReturnToLauncher()) Serial.println("ERR Launcher return unavailable or cleanup incomplete");
    } else Serial.println("ERR use status or launcher");
    used = 0;
    overflow = false;
  }
}
#endif

class MIDICallbacks: public BLEServerCallbacks {
  public:
    void onConnect(BLEServer* pServer) {
#if defined(CYD_FREENOVE)
      bleNotifyConnection.store(BLE_HS_CONN_HANDLE_NONE);
      deviceConnected = true;
      bleUiChanged.store(true);
      // Arduino3.3.12's NimBLE wrapper sets getConnId() before this callback.
      pServer->updateConnParams(pServer->getConnId(), 0x09, 0x0C, 0, 400);
#else
      deviceConnected = true;
      if (currentMode == MENU) {
        drawMenu(); // Redraw menu to clear "BLE WAITING..."
      }
      updateStatus();
#endif
    }
#if !defined(CYD_FREENOVE)
    void onConnect(BLEServer* pServer, esp_ble_gatts_cb_param_t* param) {
      // BLE MIDI asks for a connection interval of 15 ms or less (units of 1.25 ms: 11.25-15 ms),
      // no peripheral latency, 4 s supervision timeout. The computer or phone has the final say.
      pServer->updateConnParams(param->connect.remote_bda, 0x09, 0x0C, 0, 400);
    }
#endif
    void onDisconnect(BLEServer* pServer) {
      (void)pServer;
      deviceConnected = false;
#if defined(CYD_FREENOVE)
      bleNotifyConnection.store(BLE_HS_CONN_HANDLE_NONE);
      bleUiChanged.store(true);
#else
      if (currentMode == MENU) {
        drawMenu(); // Redraw menu to show "BLE WAITING..."
      }
      updateStatus();
      // Stop all notes
      for (int i = 0; i < 128; i++) {
        sendMIDI(0x80, i, 0);
      }
#endif
      // Restart advertising so new connections can be made
      BLEDevice::startAdvertising();
    }
};

// The GATT interface and connection id, for sendMIDI's notifications (the library keeps them private).
// sendMIDI notifies from its own buffer and never stores into the characteristic, so a read of it always
// returns no data, as BLE MIDI requires (e.g. when a computer or phone reconnects).
#if !defined(CYD_FREENOVE)
void midiGattsEvents(esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param) {
  if (event == ESP_GATTS_REG_EVT || event == ESP_GATTS_CONNECT_EVT)
    midiGattsIf = gatts_if;
  if (event == ESP_GATTS_CONNECT_EVT)
    midiConnId = param->connect.conn_id;
}
#endif

// What a computer or phone writes to the characteristic (MIDI to the CYD, e.g. clock) is stored in it; a
// read must still return no data. (Writes and reads both run on the BLE stack's task, one at a time.)
class MIDICharacteristicCallbacks: public BLECharacteristicCallbacks {
  public:
    void onRead(BLECharacteristic* characteristic) {
      characteristic->setValue((uint8_t*)"", 0);
    }
#if defined(CYD_FREENOVE)
    void onSubscribe(BLECharacteristic* characteristic, ble_gap_conn_desc* desc, uint16_t subValue) override {
      if (characteristic != pCharacteristic || !desc || !deviceConnected.load()) return;
      // Wrapper subValue bit0 is actual per-connection notification state;
      // BLE2902::getNotifications() in this backend reports a property only.
      if (subValue & 1U) bleNotifyConnection.store(desc->conn_handle);
      else {
        uint16_t previous = desc->conn_handle;
        (void)bleNotifyConnection.compare_exchange_strong(previous, BLE_HS_CONN_HANDLE_NONE);
      }
    }
#endif
};

void setup() {
  Serial.begin(115200);
#if defined(CYD_FREENOVE)
  Serial.setTxTimeoutMs(0);
  if (!cydBoardBegin()) {
    Serial.println("ERR display/touch/PSRAM initialization failed");
    while (true) delay(1000);
  }
  Serial.printf("CYD MIDI Controller %s\n", CYD_PLATFORM_VERSION);
#else
  
  // Touch setup
  mySpi.begin(XPT2046_CLK, XPT2046_MISO, XPT2046_MOSI, XPT2046_CS);
  ts.begin(mySpi);
  ts.setRotation(1);
  
  // Display setup
  tft.init();
  tft.setRotation(1);
  pinMode(21, OUTPUT);
  digitalWrite(21, HIGH);
#endif
  
  // BLE MIDI Setup
  Serial.println("Initializing BLE MIDI...");
  BLEDevice::init("CYD MIDI");
#if defined(CYD_FREENOVE)
  BLESecurity::setForceAuthentication(false); // unencrypted, nonbonding MIDI session
#endif
#if !defined(CYD_FREENOVE)
  BLEDevice::setCustomGattsHandler(midiGattsEvents);
#endif
  Serial.println("BLE Device initialized");
  
  BLEServer *server = BLEDevice::createServer();
  server->setCallbacks(new MIDICallbacks());
  Serial.println("BLE Server created");
  
  BLEService *service = server->createService(BLEUUID(SERVICE_UUID));
  Serial.println("BLE Service created");
  
  pCharacteristic = service->createCharacteristic(
    BLEUUID(CHARACTERISTIC_UUID),
    BLECharacteristic::PROPERTY_READ |
    BLECharacteristic::PROPERTY_WRITE |
    BLECharacteristic::PROPERTY_WRITE_NR |   // BLE MIDI spec: write without response (Windows requires it)
    BLECharacteristic::PROPERTY_NOTIFY
  );

#if !defined(CYD_FREENOVE)
  midiCccd = new BLE2902();
  pCharacteristic->addDescriptor(midiCccd);
#endif
  pCharacteristic->setCallbacks(new MIDICharacteristicCallbacks());
  service->start();
  Serial.println("BLE Service started");

  // Advertising: flags and the MIDI service UUID in the advertisement, the name in the scan response.
  // Windows ignores devices without the flags. Flags + 128-bit UUID + name would fill the 31-byte packet
  // exactly, so the name goes in the scan response, leaving room in both.
  // (Thanks to yvesdomlaurent-netizen for finding this: PR #4, issue #2.)
  BLEAdvertising *advertising = server->getAdvertising();
  BLEAdvertisementData adData;
  adData.setFlags(0x06);                 // LE General Discoverable, BR/EDR not supported
  adData.setCompleteServices(BLEUUID(SERVICE_UUID));
  BLEAdvertisementData scanData;
  scanData.setName("CYD MIDI");
  advertising->setAdvertisementData(adData);
  advertising->setScanResponseData(scanData);
  advertising->setScanResponse(true);
  advertising->start();
  Serial.println("BLE Advertising started - Device discoverable as 'CYD MIDI'");
#if defined(CYD_FREENOVE)
  if (!cydmidiusb::begin()) Serial.println("USB MIDI host unavailable; Bluetooth remains available");
#endif
  
  // Initialize mode systems
  initializeKeyboardMode();
  initializeSequencerMode();
  initializeBouncingBallMode();
  initializeRandomGeneratorMode();
  initializeXYPadMode();
  initializeArpeggiatorMode();
  initializeGridPianoMode();
  initializeAutoChordMode();
  initializeLFOMode();
  
  drawMenu();
  updateStatus();
  Serial.println("MIDI Controller ready!");
#if defined(CYD_FREENOVE)
  cydPresent();
#endif
}

void loop() {
#if defined(CYD_FREENOVE)
  pollCydConsole();
  cydmidiusb::poll();
  static unsigned lastLinks = 0;
  const unsigned links = (deviceConnected.load() ? 1U : 0U) | (cydmidiusb::connected() ? 2U : 0U);
  if ((bleUiChanged.exchange(false) || links != lastLinks) && currentMode == MENU) drawMenu();
  lastLinks = links;
#endif
  updateTouch();
  
  switch (currentMode) {
    case MENU:
      if (touch.justPressed) handleMenuTouch();
      break;
    case KEYBOARD:
      handleKeyboardMode();
      break;
    case SEQUENCER:
      handleSequencerMode();
      break;
    case BOUNCING_BALL:
      handleBouncingBallMode();
      break;
    case PHYSICS_DROP:
      handlePhysicsDropMode();
      break;
    case RANDOM_GENERATOR:
      handleRandomGeneratorMode();
      break;
    case XY_PAD:
      handleXYPadMode();
      break;
    case ARPEGGIATOR:
      handleArpeggiatorMode();
      break;
    case GRID_PIANO:
      handleGridPianoMode();
      break;
    case AUTO_CHORD:
      handleAutoChordMode();
      break;
    case LFO:
      handleLFOMode();
      break;
  }
  
#if defined(CYD_FREENOVE)
  cydPresent();
  const uint32_t pauseStarted = millis();
  while (millis() - pauseStarted < 20) { cydmidiusb::poll(); delay(1); }
#else
  delay(20);
#endif
}

void drawMenu() {
  tft.fillScreen(THEME_BG);
  
#if defined(CYD_FREENOVE)
  // Keep navigation in one compact strip; the MIDI modes own the main area.
  tft.fillRect(0, 0, 320, cydmenu::HeaderHeight, THEME_SURFACE);
  tft.drawFastHLine(0, cydmenu::HeaderHeight, 320, THEME_PRIMARY);
  tft.setTextColor(THEME_PRIMARY, THEME_SURFACE);
  tft.drawString("MIDI CONTROLLER", 8, 10, 2);
  const auto home = cydmenu::Launcher;
  drawRoundButton(home.x, home.y, home.w, home.h, "Launcher", THEME_PRIMARY);
  tft.setTextColor(midiIsConnected() ? THEME_SUCCESS : THEME_TEXT_DIM, THEME_BG);
  tft.drawCentreString(midiConnectionLabel(), 160, cydmenu::StatusY, 1);
  const int iconSize = cydmenu::IconSize;
#else
  // Original CYD presentation and geometry are retained.
  tft.fillRect(0, 0, 320, 50, THEME_SURFACE);
  tft.drawFastHLine(0, 50, 320, THEME_PRIMARY);
  tft.setTextColor(THEME_PRIMARY, THEME_SURFACE);
  tft.drawCentreString("MIDI CONTROLLER", 160, 12, 4);
  tft.setTextColor(THEME_TEXT_DIM, THEME_SURFACE);
  tft.drawCentreString("Cheap Yellow Display", 160, 32, 2);
  tft.drawString("v0.1", 280, 37, 1);
  int iconSize = 40;
  int spacing = 8;
  int cols = 5;
  int startX = (320 - (cols * iconSize + (cols-1) * spacing)) / 2;
  int startY = 65;
  if (!deviceConnected) {
    tft.setTextColor(THEME_ERROR, THEME_BG);
    tft.drawCentreString("BLE WAITING...", 160, 210, 2);
  } else {
    tft.fillRect(100, 200, 120, 20, THEME_BG);
  }
  tft.setTextColor(deviceConnected ? THEME_SUCCESS : THEME_ERROR, THEME_BG);
  tft.drawString(deviceConnected ? "●" : "○", 290, 55, 2);
#endif

  for (int i = 0; i < numApps; i++) {
#if defined(CYD_FREENOVE)
    const auto bounds = cydmenu::icon(i);
    const int x = bounds.x, y = bounds.y;
#else
    int col = i % cols;
    int row = i / cols;
    int x = startX + col * (iconSize + spacing);
    int y = startY + row * (iconSize + spacing + 15);
#endif
    
    // App icon background
    uint16_t iconColor = apps[i].color;
    
    tft.fillRoundRect(x, y, iconSize, iconSize, 8, iconColor);
    tft.drawRoundRect(x, y, iconSize, iconSize, 8, THEME_TEXT);
    
    // Draw app-specific graphics
    drawAppGraphics(apps[i].mode, x, y, iconSize);
    
    // Icon symbol
    tft.setTextColor(THEME_BG, iconColor);
    tft.drawCentreString(apps[i].symbol, x + iconSize/2, y + iconSize/2 - 8, 2);
    
    // App name
    tft.setTextColor(THEME_TEXT, THEME_BG);
#if defined(CYD_FREENOVE)
    tft.drawCentreString(apps[i].name, x + iconSize/2,
                         y + iconSize + cydmenu::LabelGap, cydmenu::LabelFont);
#else
    tft.drawCentreString(apps[i].name, x + iconSize/2, y + iconSize + 5, 1);
#endif
  }
}

void drawAppGraphics(AppMode mode, int x, int y, int iconSize) {
  switch (mode) {
    case KEYBOARD: // KEYS - piano keys
      {
        int keyWidth = 4;
        int totalWidth = 5 * keyWidth + 4 * 1; // 5 keys + 4 gaps
        int startX = x + (iconSize - totalWidth) / 2;
        for (int i = 0; i < 5; i++) {
          tft.fillRect(startX + i*5, y + iconSize/2 - 6, keyWidth, 12, THEME_BG);
        }
      }
      break;
    case SEQUENCER: // BEATS - grid pattern
      {
        int gridW = 4, gridH = 4, gapX = 2, gapY = 2;
        int totalW = 4 * gridW + 3 * gapX;
        int totalH = 3 * gridH + 2 * gapY;
        int startX = x + (iconSize - totalW) / 2;
        int startY = y + (iconSize - totalH) / 2;
        for (int r = 0; r < 3; r++) {
          for (int c = 0; c < 4; c++) {
            tft.fillRect(startX + c*(gridW+gapX), startY + r*(gridH+gapY), gridW, gridH, THEME_BG);
          }
        }
      }
      break;
    case BOUNCING_BALL: // ZEN - circle with dots
      {
        int centerX = x + iconSize/2;
        int centerY = y + iconSize/2;
        tft.drawCircle(centerX, centerY, 12, THEME_BG);
        tft.fillCircle(centerX - 6, centerY - 4, 2, THEME_BG);
        tft.fillCircle(centerX + 5, centerY + 2, 2, THEME_BG);
        tft.fillCircle(centerX - 2, centerY + 6, 2, THEME_BG);
      }
      break;
    case PHYSICS_DROP: // DROP - balls falling on platforms
      {
        int centerX = x + iconSize/2;
        int centerY = y + iconSize/2;
        // Draw platforms
        tft.fillRect(centerX - 10, centerY + 8, 8, 2, THEME_BG);
        tft.fillRect(centerX + 4, centerY + 4, 6, 2, THEME_BG);
        // Draw falling balls
        tft.fillCircle(centerX - 6, centerY - 8, 2, THEME_BG);
        tft.fillCircle(centerX + 2, centerY - 4, 2, THEME_BG);
        tft.fillCircle(centerX + 8, centerY, 2, THEME_BG);
      }
      break;
    case RANDOM_GENERATOR: // RNG - random dots
      {
        int centerX = x + iconSize/2;
        int centerY = y + iconSize/2;
        tft.fillCircle(centerX - 8, centerY - 6, 2, THEME_BG);
        tft.fillCircle(centerX - 1, centerY - 3, 2, THEME_BG);
        tft.fillCircle(centerX + 7, centerY + 1, 2, THEME_BG);
        tft.fillCircle(centerX - 4, centerY + 6, 2, THEME_BG);
      }
      break;
    case XY_PAD: // XY PAD - crosshairs
      {
        int centerX = x + iconSize/2;
        int centerY = y + iconSize/2;
        int crossSize = 14;
        tft.drawFastHLine(centerX - crossSize/2, centerY, crossSize, THEME_BG);
        tft.drawFastVLine(centerX, centerY - crossSize/2, crossSize, THEME_BG);
        tft.fillCircle(centerX, centerY, 3, THEME_BG);
      }
      break;
    case ARPEGGIATOR: // ARP - ascending notes
      {
        int centerX = x + iconSize/2;
        int centerY = y + iconSize/2;
        for (int i = 0; i < 4; i++) {
          tft.fillCircle(centerX - 7 + i*5, centerY + 5 - i*3, 2, THEME_BG);
        }
      }
      break;
    case GRID_PIANO: // GRID - grid pattern
      {
        int cellW = 5, cellH = 4, gapX = 1, gapY = 2;
        int totalW = 4 * cellW + 3 * gapX;
        int totalH = 3 * cellH + 2 * gapY;
        int startX = x + (iconSize - totalW) / 2;
        int startY = y + (iconSize - totalH) / 2;
        for (int r = 0; r < 3; r++) {
          for (int c = 0; c < 4; c++) {
            tft.drawRect(startX + c*(cellW+gapX), startY + r*(cellH+gapY), cellW, cellH, THEME_BG);
          }
        }
      }
      break;
    case AUTO_CHORD: // CHORD - stacked notes
      {
        int centerX = x + iconSize/2;
        int centerY = y + iconSize/2;
        int lineWidth = 14;
        tft.fillRect(centerX - lineWidth/2, centerY + 4, lineWidth, 2, THEME_BG);
        tft.fillRect(centerX - lineWidth/2, centerY, lineWidth, 2, THEME_BG);
        tft.fillRect(centerX - lineWidth/2, centerY - 4, lineWidth, 2, THEME_BG);
      }
      break;
    case LFO: // LFO - simple sine wave line
      {
        int centerX = x + iconSize/2;
        int centerY = y + iconSize/2;
        
        // Draw sine wave as connected line segments
        int lastX = centerX - 15;
        int lastY = centerY;
        
        for (int i = 1; i <= 15; i++) {
          int px = centerX - 15 + i * 2;
          float angle = (i * 3.14159) / 4.0; // One and a half cycles
          int py = centerY + (int)(6 * sin(angle));
          
          // Draw line from last point to current point
          tft.drawLine(lastX, lastY, px, py, THEME_BG);
          
          lastX = px;
          lastY = py;
        }
      }
      break;
  }
}

void handleMenuTouch() {
#if defined(CYD_FREENOVE)
  if (cydmenu::Launcher.contains(touch.x, touch.y)) {
    if (!cydReturnToLauncher()) {
      tft.setTextColor(THEME_ERROR, THEME_BG);
      tft.fillRect(0, cydmenu::StatusTop, 320, 240 - cydmenu::StatusTop, THEME_BG);
      tft.drawCentreString("Return unavailable. Try again.", 160, cydmenu::StatusY, 1);
    }
    return;
  }
  const int index = cydmenu::modeAt(touch.x, touch.y, numApps);
  if (index >= 0) enterMode(apps[index].mode);
#else
  int iconSize = 40;
  int spacing = 8;  // Matching the drawMenu spacing
  int cols = 5;     // Always 5 icons per row
  int startX = (320 - (cols * iconSize + (cols-1) * spacing)) / 2;
  int startY = 65;
  
  for (int i = 0; i < numApps; i++) {
    int col = i % cols;
    int row = i / cols;
    int x = startX + col * (iconSize + spacing);
    int y = startY + row * (iconSize + spacing + 15);
    
    if (isButtonPressed(x, y, iconSize, iconSize)) {
      enterMode(apps[i].mode);
      return;
    }
  }
#endif
}

void enterMode(AppMode mode) {
  currentMode = mode;
  switch (mode) {
    case KEYBOARD:
      drawKeyboardMode();
      break;
    case SEQUENCER:
      drawSequencerMode();
      break;
    case BOUNCING_BALL:
      drawBouncingBallMode();
      break;
    case PHYSICS_DROP:
      drawPhysicsDropMode();
      break;
    case RANDOM_GENERATOR:
      drawRandomGeneratorMode();
      break;
    case XY_PAD:
      drawXYPadMode();
      break;
    case ARPEGGIATOR:
      drawArpeggiatorMode();
      break;
    case GRID_PIANO:
      drawGridPianoMode();
      break;
    case AUTO_CHORD:
      drawAutoChordMode();
      break;
    case LFO:
      drawLFOMode();
      break;
  }
  updateStatus();
}

void exitToMenu() {
  currentMode = MENU;
  stopAllModes();
  delay(50);
  drawMenu();
  updateStatus();
}
