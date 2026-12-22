#include "stm32c0xx_hal.h"
#include <Wire.h>

#define GAS_PIN     A0     // PA0 (ADC1_IN0)
#define DHT_PIN     D3
#define LED_RED     D4     // Red LED = ALERT
#define BUZZER_PIN  D5     // Buzzer  = ALERT
#define LCD_ADDR    0x27

// Alert thresholds with Hysteresis (temp/hum scaled x10)
const int TEMP_ON   = 350;  // 35.0 C -> Turn alert ON
const int TEMP_OFF  = 330;  // 33.0 C -> Turn alert OFF
const int HUM_ON    = 800;  // 80.0 %
const int HUM_OFF   = 750;  // 75.0 %
const int GAS_ON    = 2200; // 12-bit ADC (0-4095)
const int GAS_OFF   = 1900;

bool alertActive = false;
unsigned long lastUpdate = 0;
const unsigned long INTERVAL_MS = 2000;

// --- Minimal I2C 16x2 LCD Driver (PCF8574) ---
void lcdWriteByte(uint8_t val) {
  Wire.beginTransmission(LCD_ADDR);
  Wire.write(val | 0x08);
  Wire.endTransmission();
}

void lcdSendNibble(uint8_t nibble, uint8_t rs) {
  uint8_t data = (nibble & 0xF0) | rs;
  lcdWriteByte(data | 0x04);
  delayMicroseconds(5);
  lcdWriteByte(data);
  delayMicroseconds(50);
}

void lcdSend(uint8_t val, uint8_t rs) {
  lcdSendNibble(val & 0xF0, rs);
  lcdSendNibble((val << 4) & 0xF0, rs);
}

void lcdCmd(uint8_t cmd)  { lcdSend(cmd, 0); }
void lcdData(uint8_t ch)  { lcdSend(ch, 1); }

void lcdInit() {
  delay(50);
  lcdSendNibble(0x30, 0); delay(5);
  lcdSendNibble(0x30, 0); delayMicroseconds(150);
  lcdSendNibble(0x30, 0);
  lcdSendNibble(0x20, 0);
  lcdCmd(0x28);
  lcdCmd(0x0C);
  lcdCmd(0x06);
  lcdCmd(0x01);
  delay(2);
}

void lcdSetCursor(uint8_t col, uint8_t row) {
  lcdCmd((row == 0 ? 0x80 : 0xC0) + col);
}

void lcdPrint(const char *s) {
  while (*s) lcdData((uint8_t)*s++);
}

void lcdPrintInt(int val) {
  char buf[8];
  int i = 0;
  if (val < 0) { lcdData('-'); val = -val; }
  if (val == 0) { lcdData('0'); return; }
  while (val > 0) { buf[i++] = '0' + (val % 10); val /= 10; }
  while (i > 0) lcdData(buf[--i]);
}

// --- Robust Integer-Only DHT22 Driver (no float!) ---
uint32_t expectPulse(uint8_t state) {
  uint32_t count = 0;
  while (digitalRead(DHT_PIN) == state) {
    if (count++ >= 2000) return 0;
  }
  return count;
}

bool readDHT22(int *temp10, int *hum10) {
  uint8_t d[5] = {0};

  pinMode(DHT_PIN, INPUT_PULLUP);
  delay(1);
  pinMode(DHT_PIN, OUTPUT);
  digitalWrite(DHT_PIN, LOW);
  delay(2);

  noInterrupts();
  pinMode(DHT_PIN, INPUT_PULLUP);
  delayMicroseconds(30);

  if (expectPulse(LOW) == 0)  { interrupts(); return false; }
  if (expectPulse(HIGH) == 0) { interrupts(); return false; }

  uint32_t cycles[80];
  for (int i = 0; i < 80; i += 2) {
    cycles[i]     = expectPulse(LOW);
    cycles[i + 1] = expectPulse(HIGH);
  }
  interrupts();

  for (int i = 0; i < 40; i++) {
    if (cycles[2 * i] == 0 || cycles[2 * i + 1] == 0) return false;
    d[i / 8] <<= 1;
    if (cycles[2 * i + 1] > cycles[2 * i]) d[i / 8] |= 1;
  }

  if (((d[0] + d[1] + d[2] + d[3]) & 0xFF) != d[4]) return false;

  *hum10  = (d[0] << 8) | d[1];
  *temp10 = ((d[2] & 0x7F) << 8) | d[3];
  if (d[2] & 0x80) *temp10 = -*temp10;
  return true;
}

// --- Hysteresis Alert Logic ---
void updateAlerts(int temp10, int hum10, int gasRaw) {
  bool trigger = (temp10 >= TEMP_ON) || (hum10 >= HUM_ON) || (gasRaw >= GAS_ON);
  bool clear   = (temp10 <= TEMP_OFF) && (hum10 <= HUM_OFF) && (gasRaw <= GAS_OFF);

  if (trigger)    alertActive = true;
  else if (clear) alertActive = false;

  // Green LED (D2 / PA10) ON when NORMAL
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_10, alertActive ? GPIO_PIN_RESET : GPIO_PIN_SET);
  // Red LED (D4) & Buzzer (D5) ON when ALERT
  digitalWrite(LED_RED, alertActive ? HIGH : LOW);
  digitalWrite(BUZZER_PIN, alertActive ? HIGH : LOW);
}

void setup() {
  Serial.begin(115200);
  analogReadResolution(12);

  pinMode(LED_RED, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);

  Wire.begin();
  lcdInit();
  lcdSetCursor(0, 0);
  lcdPrint("STM32 EnvMon v1");
  lcdSetCursor(0, 1);
  lcdPrint("System Ready...");
  delay(1500);
  lcdCmd(0x01);
  delay(2);

  // HAL GPIO setup for Green LED on D2 (PA10)
  __HAL_RCC_GPIOA_CLK_ENABLE();
  GPIO_InitTypeDef gpio = {0};
  gpio.Pin   = GPIO_PIN_10;
  gpio.Mode  = GPIO_MODE_OUTPUT_PP;
  gpio.Pull  = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &gpio);
}

void loop() {
  if (millis() - lastUpdate < INTERVAL_MS) return;
  lastUpdate = millis();

  long sum = 0;
  for (int i = 0; i < 10; i++) {
    sum += analogRead(GAS_PIN);
    delay(2);
  }
  int gasRaw = sum / 10;

  int temp10 = 0, hum10 = 0;
  if (!readDHT22(&temp10, &hum10)) {
    lcdSetCursor(0, 0);
    lcdPrint("DHT22 Read Error");
    return;
  }

  updateAlerts(temp10, hum10, gasRaw);

  // Row 0: T:26.3C H:51%
  lcdSetCursor(0, 0);
  lcdPrint("T:");
  lcdPrintInt(temp10 / 10);
  lcdData('.');
  lcdPrintInt((temp10 < 0 ? -temp10 : temp10) % 10);
  lcdPrint("C H:");
  lcdPrintInt(hum10 / 10);
  lcdPrint("%   ");

  // Row 1: AQ:3628  ALERT!
  lcdSetCursor(0, 1);
  lcdPrint("AQ:");
  lcdPrintInt(gasRaw);
  lcdPrint(alertActive ? "  ALERT! " : "  NORMAL ");

  Serial.print("T:");
  Serial.print(temp10 / 10);
  Serial.print('.');
  Serial.print((temp10 < 0 ? -temp10 : temp10) % 10);
  Serial.print("C | H:");
  Serial.print(hum10 / 10);
  Serial.print("% | AQ:");
  Serial.print(gasRaw);
  Serial.println(alertActive ? " | ALERT" : " | NORMAL");
}
