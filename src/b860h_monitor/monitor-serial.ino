#include <SoftwareSerial.h>

// D5 = GPIO14 (RX dari B860H TX)
// D6 = GPIO12 (TX ke B860H RX)
static const uint8_t TARGET_RX_PIN = D5; // GPIO14
static const uint8_t TARGET_TX_PIN = D6; // GPIO12

static const long PC_BAUD     = 115200;
static const long TARGET_BAUD = 115200;

static const unsigned long IDLE_SEPARATOR_MS = 400;

SoftwareSerial targetSerial(TARGET_RX_PIN, TARGET_TX_PIN);

bool atLineStart = true;
bool needIdleSeparator = false;
bool pauseDisplay = false;
unsigned long lastTargetByteMs = 0;
unsigned long lineCount = 0;
String currentLine = "";

void printTimestamp() {
  unsigned long nowMs = millis();
  Serial.printf("[%lu.%03lu] ", nowMs / 1000UL, nowMs % 1000UL);
}

void printBanner(const char* title) {
  Serial.println();
  Serial.printf("=== %s ===\n", title);
  atLineStart = true;
}

bool isImportantLine(const String& line) {
  String lower = line;
  lower.toLowerCase();
  return (lower.indexOf("error") >= 0 ||
          lower.indexOf("fail") >= 0 ||
          lower.indexOf("panic") >= 0 ||
          lower.indexOf("autoboot") >= 0 ||
          lower.indexOf("u-boot") >= 0 ||
          lower.indexOf("mmc") >= 0 ||
          lower.indexOf("bad crc") >= 0);
}

void flushLine(const String& line) {
  if (line.length() == 0) return;
  lineCount++;
  if (isImportantLine(line)) {
    Serial.printf(" [FLAG #%lu] ", lineCount);
  }
}

void handlePcCommand(String cmd) {
  cmd.trim();
  cmd.toLowerCase();
  if (cmd == "pause") {
    pauseDisplay = true;
    printBanner("DISPLAY PAUSED (ketik 'resume' untuk lanjut)");
  } else if (cmd == "resume") {
    pauseDisplay = false;
    needIdleSeparator = false;
    printBanner("DISPLAY RESUMED");
  } else if (cmd == "mark") {
    printBanner("MANUAL MARKER");
  } else if (cmd == "status") {
    Serial.printf("\n[STATUS] Uptime=%lu ms | Lines=%lu | Paused=%s\n",
                  millis(), lineCount, pauseDisplay ? "YES" : "NO");
    atLineStart = true;
  } else if (cmd.length() > 0) {
    // Kirim perintah ke B860H
    targetSerial.println(cmd);
    printBanner("SENT TO B860H");
  }
}

void setup() {
  Serial.begin(PC_BAUD);
  targetSerial.begin(TARGET_BAUD);

  delay(100);
  printBanner("B860H UART DIAGNOSTIC BRIDGE READY");
  Serial.println("Perintah Serial Monitor: mark | pause | resume | status | <perintah lain>");
  Serial.println();
}

void loop() {
  unsigned long nowMs = millis();

  // Baca input dari PC (baris penuh untuk perintah bridge, atau langsung jika tanpa newline)
  static String pcBuf = "";
  while (Serial.available() > 0) {
    char c = static_cast<char>(Serial.read());
    if (c == '\n') {
      handlePcCommand(pcBuf);
      pcBuf = "";
    } else if (c != '\r') {
      pcBuf += c;
    }
  }

  // Pemisah blok saat ada jeda aliran data dari B860H
  if (!pauseDisplay && needIdleSeparator && (nowMs - lastTargetByteMs >= IDLE_SEPARATOR_MS)) {
    Serial.println();
    Serial.println("----------------------------------------");
    atLineStart = true;
    needIdleSeparator = false;
  }

  // Baca data dari B860H
  while (targetSerial.available() > 0) {
    uint8_t raw = static_cast<uint8_t>(targetSerial.read());
    lastTargetByteMs = millis();
    needIdleSeparator = true;

    if (pauseDisplay) {
      continue;
    }

    if (raw == '\n') {
      flushLine(currentLine);
      currentLine = "";
      Serial.write('\n');
      atLineStart = true;
    } else if (raw == '\r') {
      // Abaikan CR agar tampilan baris konsisten
    } else {
      char outChar = (raw >= 32 && raw <= 126 || raw == '\t') ? static_cast<char>(raw) : '.';
      if (atLineStart) {
        printTimestamp();
        atLineStart = false;
      }
      Serial.write(outChar);
      currentLine += outChar;
    }
  }
}
