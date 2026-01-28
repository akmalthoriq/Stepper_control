#include <EEPROM.h>
#include <TM1637Display.h>

// --- Pin TM1637 ---
#define CLK 2
#define DIO 4
TM1637Display display(CLK, DIO);

// --- Pin Tombol ---
#define BTN_PLUS 6
#define BTN_MINUS 8
#define BTN_DIR 10    // Fungsi Baru: Tombol Arah (Direction)
#define BUTTON_PIN 5  // Start/Stop
#define LIMIT_SW 11

// --- Pin Output ---
#define PULSE_PIN 3
#define DIR_PIN 12
#define RELAY_PIN 9
#define LED_BTN 7
#define ENA_PIN 13

// --- Konfigurasi Frekuensi ---
const long minFreq = 10;     
const long maxFreq = 3000;   

// --- Struktur EEPROM ---
struct Settings {
  int magic_number;
  int percent;        
  bool dirState;      // Menyimpan status arah terakhir
};

Settings settings;

// --- Variabel Internal ---
volatile bool isPulseActive = false;
int currentPercent = 0; 
int lastButtonState = HIGH;
unsigned long lastDebounceTime = 0;
unsigned long debounceDelay = 50;

// Variabel untuk Auto-Save
unsigned long lastChangeTime = 0;
bool needSave = false;

const int prescaler = 8;
const long timer_clock_frequency = 16000000 / prescaler;

void loadSettings() {
  EEPROM.get(0, settings);
  if (settings.magic_number != 12345) {
    settings.magic_number = 12345;
    settings.percent = 10; 
    settings.dirState = HIGH;
    EEPROM.put(0, settings);
  }
  currentPercent = settings.percent;
}

void updateSpeedFromPercent(int pct) {
  long freq = map(pct, 0, 100, minFreq, maxFreq);
  if (freq < 1) freq = 1;
  long timer_period_ticks = timer_clock_frequency / (2 * freq);
  
  noInterrupts();
  OCR1A = (timer_period_ticks > 0) ? (timer_period_ticks - 1) : 0xFFFF;
  interrupts();
}

void setup() {
  Serial.begin(9600);
  
  pinMode(PULSE_PIN, OUTPUT);
  pinMode(DIR_PIN, OUTPUT);
  pinMode(RELAY_PIN, OUTPUT);
  pinMode(LED_BTN, OUTPUT);
  pinMode(ENA_PIN, OUTPUT);
  
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(BTN_PLUS, INPUT_PULLUP);
  pinMode(BTN_MINUS, INPUT_PULLUP);
  pinMode(BTN_DIR, INPUT_PULLUP);
  pinMode(LIMIT_SW, INPUT_PULLUP);

  digitalWrite(ENA_PIN, HIGH); 
  
  loadSettings();
  digitalWrite(DIR_PIN, settings.dirState); // Set arah dari memori
  
  display.setBrightness(0x0f);
  display.showNumberDec(currentPercent);

  noInterrupts();
  TCCR1A = 0;
  TCCR1B = 0;
  TCCR1B |= (1 << WGM12); 
  TCCR1B |= (1 << CS11);  
  TIMSK1 |= (1 << OCIE1A);
  interrupts();

  updateSpeedFromPercent(currentPercent);
}

void loop() {
  handleStartStop();
  handleSpeedButtons();
  handleDirectionButton();
  handleAutoSave(); // Fungsi penyimpan otomatis

  if(digitalRead(LIMIT_SW) == LOW){
    digitalWrite(LED_BTN, LOW);
    digitalWrite(ENA_PIN, HIGH);
    digitalWrite(RELAY_PIN, LOW);
    digitalWrite(PULSE_PIN, LOW);
  }

  if (isPulseActive) {
    digitalWrite(LED_BTN, HIGH);
    digitalWrite(ENA_PIN, LOW);
    digitalWrite(RELAY_PIN, HIGH);
  } else {
    digitalWrite(LED_BTN, LOW);
    digitalWrite(ENA_PIN, HIGH);
    digitalWrite(RELAY_PIN, LOW);
    digitalWrite(PULSE_PIN, LOW);
  }
}

// --- Fungsi Tombol Balik Arah ---
void handleDirectionButton() {
  if (digitalRead(BTN_DIR) == LOW) {
    settings.dirState = !settings.dirState; // Balik status (HIGH jadi LOW, dst)
    digitalWrite(DIR_PIN, settings.dirState);
    
    Serial.print("Arah Motor diubah ke: ");
    Serial.println(settings.dirState ? "CW (Kanan)" : "CCW (Kiri)");
    
    needSave = true;       // Tandai untuk disimpan ke EEPROM
    lastChangeTime = millis();
    delay(300);            // Debounce manual untuk tombol klik
  }
}

void handleSpeedButtons() {
  if (digitalRead(BTN_PLUS) == LOW) {
    if (currentPercent < 100) {
      currentPercent++; 
      display.showNumberDec(currentPercent);
      updateSpeedFromPercent(currentPercent);
      needSave = true;
      lastChangeTime = millis();
    }
    delay(80); 
  }

  if (digitalRead(BTN_MINUS) == LOW) {
    if (currentPercent > 0) {
      currentPercent--;
      display.showNumberDec(currentPercent);
      updateSpeedFromPercent(currentPercent);
      needSave = true;
      lastChangeTime = millis();
    }
    delay(80);
  }
}

// Menyimpan data otomatis setelah 2 detik tidak ada tombol yang ditekan
void handleAutoSave() {
  if (needSave && (millis() - lastChangeTime > 2000)) {
    settings.percent = currentPercent;
    EEPROM.put(0, settings);
    Serial.println("Pengaturan (Kecepatan & Arah) otomatis disimpan!");
    needSave = false;
  }
}

void handleStartStop() {
  int reading = digitalRead(BUTTON_PIN);
  if (reading != lastButtonState) {
    lastDebounceTime = millis();
  }

  if ((millis() - lastDebounceTime) > debounceDelay) {
    if (reading == LOW && !isPulseActive) {
      isPulseActive = true;
      delay(250); 
    } else if (reading == LOW && isPulseActive) {
      isPulseActive = false;
      delay(250);
    }
  }
  lastButtonState = reading;
}

ISR(TIMER1_COMPA_vect) {
  if (isPulseActive) {
    digitalWrite(PULSE_PIN, !digitalRead(PULSE_PIN));
  }
}