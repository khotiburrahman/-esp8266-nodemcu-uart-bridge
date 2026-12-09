/*
 * ============================================================
 *  B860H UART DIAGNOSTIC BRIDGE untuk NodeMCU (ESP8266)
 * ============================================================
 *
 *  Wiring ke B860H:
 *    NodeMCU GND -> B860H GND
 *    NodeMCU D5  -> B860H TX   (RX NodeMCU, GPIO14)
 *    NodeMCU D6  -> B860H RX   (TX NodeMCU, GPIO12)
 *
 *  JANGAN hubungkan 3.3V/VIN ke B860H.
 *
 *  CATATAN PENTING:
 *    - CPU harus 160MHz agar SoftwareSerial stabil di 115200.
 *      Di proyek ini, 160MHz diatur lewat FQBN build:
 *        esp8266:esp8266:nodemcuv2:xtal=160
 *      JANGAN panggil system_update_cpu_freq() secara manual,
 *      karena fungsi itu tidak tersedia di core 3.x tanpa
 *      header user_interface.h.
 *
 *    - SoftwareSerial di ESP8266 TIDAK RELIABEL di atas 115200.
 *      Kalau B860H output di 921600/1500000, kode ini tidak
 *      akan bisa membacanya. Butuh USB-TTL adapter eksternal
 *      (CP2102/FT232).
 *
 *  Perintah Serial Monitor (ketik lalu Enter):
 *    mark    - tandai posisi di log
 *    pause   - hentikan tampilan
 *    resume  - lanjutkan tampilan
 *    status  - tampilkan statistik
 *    baud    - tampilkan baud aktif
 *    <lain>  - dikirim apa adanya ke B860H
 */

#include <SoftwareSerial.h>

// ---------- KONFIGURASI ----------
static const uint8_t TARGET_RX_PIN = D5;  // GPIO14 -> B860H TX
static const uint8_t TARGET_TX_PIN = D6;  // GPIO12 -> B860H RX

static const long PC_BAUD     = 115200;
static const long TARGET_BAUD = 115200;

static const unsigned long IDLE_SEPARATOR_MS = 400;
static const size_t MAX_LINE_LEN = 512;

// ---------- OBJEK ----------
SoftwareSerial targetSerial(TARGET_RX_PIN, TARGET_TX_PIN);

// ---------- STATE ----------
bool atLineStart       = true;
bool needIdleSeparator = false;
bool pauseDisplay      = false;
unsigned long lastTargetByteMs = 0;
unsigned long lineCount        = 0;
unsigned long flagCount        = 0;
String currentLine = "";

// ---------- UTIL ----------
void printBanner(const char* title) {
  Serial.println();
  Serial.printf("=== %s ===\n", title);
  atLineStart = true;
}

bool isImportantLine(const String& line) {
  String lower = line;
  lower.toLowerCase();
  return (lower.indexOf("error")   >= 0 ||
          lower.indexOf("fail")    >= 0 ||
          lower.indexOf("panic")   >= 0 ||
          lower.indexOf("autoboot")>= 0 ||
          lower.indexOf("u-boot")  >= 0 ||
          lower.indexOf("mmc")     >= 0 ||
          lower.indexOf("bad crc") >= 0);
}

void handlePcCommand(const String& rawCmd) {
  String cmd = rawCmd;
  cmd.trim();
  if (cmd.length() == 0) return;

  String lower = cmd;
  lower.toLowerCase();

  if (lower == "pause") {
    pauseDisplay = true;
    printBanner("DISPLAY PAUSED (ketik 'resume' untuk lanjut)");
  }
  else if (lower == "resume") {
    pauseDisplay = false;
    needIdleSeparator = false;
    printBanner("DISPLAY RESUMED");
  }
  else if (lower == "mark") {
    printBanner("MANUAL MARKER");
  }
  else if (lower == "status") {
    Serial.printf("\n[STATUS] Uptime=%lu ms | Lines=%lu | Flags=%lu | Paused=%s | Baud=%ld\n",
                  millis(), lineCount, flagCount,
                  pauseDisplay ? "YES" : "NO", TARGET_BAUD);
    atLineStart = true;
  }
  else if (lower == "baud") {
    Serial.printf("\n[BAUD] Target=%ld | PC=%ld\n", TARGET_BAUD, PC_BAUD);
    atLineStart = true;
  }
  else {
    // Kirim perintah ASLI (case-sensitive) ke B860H
    targetSerial.println(cmd);
    Serial.printf("\n[SENT] %s\n", cmd.c_str());
    atLineStart = true;
  }
}

// ---------- SETUP ----------
void setup() {
  // CPU 160MHz sudah di-set lewat FQBN (xtal=160).
  // JANGAN panggil system_update_cpu_freq() di sini.

  Serial.begin(PC_BAUD);
  targetSerial.begin(TARGET_BAUD);

  delay(200);
  printBanner("B860H UART DIAGNOSTIC BRIDGE READY");
  Serial.printf("Target baud : %ld\n", TARGET_BAUD);
  Serial.printf("F_CPU       : %u Hz\n", (unsigned)F_CPU);
  Serial.println("Perintah    : mark | pause | resume | status | baud | <lain>");
  Serial.println();
}

// ---------- LOOP ----------
void loop() {
  unsigned long nowMs = millis();

  // --- 1. Baca perintah dari PC ---
  static String pcBuf = "";
  while (Serial.available() > 0) {
    char c = static_cast<char>(Serial.read());
    if (c == '\n') {
      handlePcCommand(pcBuf);
      pcBuf = "";
    } else if (c != '\r') {
      if (pcBuf.length() < 128) pcBuf += c;
    }
  }

  // --- 2. Pemisah blok saat B860H idle ---
  if (!pauseDisplay && needIdleSeparator &&
      (nowMs - lastTargetByteMs >= IDLE_SEPARATOR_MS)) {
    Serial.println();
    Serial.println("----------------------------------------");
    atLineStart = true;
    needIdleSeparator = false;
  }

  // --- 3. Baca data dari B860H ---
  while (targetSerial.available() > 0) {
    uint8_t raw = static_cast<uint8_t>(targetSerial.read());
    lastTargetByteMs = millis();
    needIdleSeparator = true;

    if (pauseDisplay) continue;

    if (raw == '\n') {
      if (currentLine.length() > 0) {
        lineCount++;
        if (isImportantLine(currentLine)) {
          flagCount++;
          Serial.printf(" [FLAG #%lu]", flagCount);
        }
      }
      currentLine = "";
      Serial.write('\n');
      atLineStart = true;
    }
    else if (raw == '\r') {
      // Abaikan CR
    }
    else {
      char outChar = (raw >= 32 && raw <= 126) || raw == '\t'
                       ? static_cast<char>(raw)
                       : '.';
      if (atLineStart) {
        Serial.printf("[%lu.%03lu] ",
                      millis() / 1000UL,
                      millis() % 1000UL);
        atLineStart = false;
      }
      Serial.write(outChar);

      if (currentLine.length() < MAX_LINE_LEN) {
        currentLine += outChar;
      }
    }
  }
}