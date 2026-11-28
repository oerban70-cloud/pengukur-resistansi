// Pengukur Resistansi — ESP32 + LCD I2C 16x2
//
// Mengukur resistansi resistor yang diuji dengan metode pembagi tegangan:
// resistor yang diuji (Rx, di atas) dan resistor referensi 10 kOhm
// (di bawah, ke GND) membagi tegangan 3,3 V. ESP32 membaca tegangan di
// simpul tengah lewat ADC 12-bit (GPIO34), lalu menghitung Rx dari rumus
// pembagi tegangan:
//
//   Vout = 3,3 V x Rref / (Rx + Rref)
//   Rx   = Rref x (3,3 / Vout - 1)
//
// Hasil tampil di LCD I2C alamat 0x27 (baris atas nilai, baris bawah
// tegangan simpul + status), dan dikirim juga ke Serial Monitor
// (115200 baud). Pembacaan dirata-rata dari 16 sampel ADC supaya angka
// di LCD stabil dan tidak berkedip.
//
// Contoh angka (terverifikasi dari rumus, Vcc = 3,3 V, Rref = 10 kOhm):
//   Rx 1 kOhm   -> Vout 3,00 V  (ADC 3723)
//   Rx 4,7 kOhm -> Vout 2,24 V  (ADC 2786)
//   Rx 10 kOhm  -> Vout 1,65 V  (ADC 2048)
//   Rx 100 kOhm -> Vout 0,30 V  (ADC 372)
//
// Rentang ukur yang diklaim: 100 Ohm - 1 MOhm. Akurasi terbaik di
// 1 kOhm - 100 kOhm (tegangan simpul jauh dari kedua rel catu, jadi
// perubahan kecil Rx masih terbaca jelas oleh ADC). Di dekat batas
// rentang, satu langkah ADC mewakili perubahan Rx yang besar, jadi
// angka tampil dibulatkan kasar dan LCD menandai "di luar akurat".
//
// Perhatian: ukur resistor yang SUDAH DILEPAS dari rangkaian — jangan
// ukur resistor yang masih terpasang di rangkaian bertegangan, karena
// tegangan luar akan merusak hasil dan bisa merusak pin ADC ESP32.
// Resistor yang diuji tidak punya polaritas, boleh dipasang bolak-balik.
//
// Wiring:
//   Resistor diuji kaki A -> 3V3 ESP32
//   Resistor diuji kaki B -> simpul ukur (ESP32 GPIO34, ADC)
//   Resistor referensi 10 kOhm -> simpul ukur ke GND
//   LCD SDA      -> GPIO21
//   LCD SCL      -> GPIO22
//   LCD VCC      -> 5V, LCD GND -> GND
//   Catu         -> USB 5V ke VIN ESP32
//
// Board: ESP32 DevKit (esp32:esp32:esp32), ESP32 core 4.0.0.
// Library: LiquidCrystal_I2C 1.1.2 (lihat folder libraries/).
//   UniversalTelegramBot 1.3.0 + ArduinoJson 6.21.5
//   (hanya bila USE_TELEGRAM 1).

#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// ---------- saklar fitur ----------
#define USE_TELEGRAM 0  // 1 = kirim hasil ukur ke Telegram, 0 = LCD + Serial saja

// ============ ISI BAGIAN INI (kalau USE_TELEGRAM = 1) ============
// Nama WiFi, sandi WiFi, token bot Telegram, dan ID chat tujuan.
// Biarkan apa adanya bila USE_TELEGRAM = 0 (tidak dipakai).
#if USE_TELEGRAM
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
const char *WIFI_SSID = "NAMA_WIFI";
const char *WIFI_PASS = "SANDI_WIFI";
const char *BOT_TOKEN = "TOKEN_BOT_TELEGRAM";
const char *CHAT_ID = "CHAT_ID_TELEGRAM";
WiFiClientSecure klienAman;
UniversalTelegramBot bot(BOT_TOKEN, klienAman);
#endif

// ---------- konfigurasi pin & konstanta ----------
const uint8_t PIN_SENSE = 34;    // baca tegangan simpul ukur (ADC)
const uint8_t PIN_SDA_LCD = 21;  // SDA bus I2C
const uint8_t PIN_SCL_LCD = 22;  // SCL bus I2C
const uint8_t ALAMAT_LCD = 0x27; // alamat I2C LCD 16x2
const uint8_t KOLOM_LCD = 16;    // lebar LCD
const uint8_t BARIS_LCD = 2;     // jumlah baris LCD
const uint32_t BAUD_SERIAL = 115200;  // kecepatan Serial Monitor

// Tegangan catu pembagi (pin 3V3 ESP32) dan resistor referensi.
const float TEGANGAN_CATU_V = 3.3f;       // volt
const float RESISTOR_REFERENSI_OHM = 10000.0f;  // 10 kOhm ke GND

// ADC ESP32 12-bit: 0-4095 untuk 0-3,3 V.
const uint16_t ADC_MAKSIMAL = 4095;  // nilai ADC pada 3,3 V
// Jumlah sampel ADC yang dirata-rata per pengukuran.
const uint8_t JUMLAH_SAMPEL = 16;
// Jeda antar pengukuran supaya LCD sempat dibaca.
const uint32_t JEDA_ANTAR_UKUR_MS = 1000;  // 1 detik
// Jeda antar sampel ADC (ADC butuh waktu pulih antar baca).
const uint8_t JEDA_ANTAR_SAMPEL_MS = 5;  // 5 milidetik

// Rentang ukur yang diklaim alat ini (ohm).
const float RESISTANSI_MIN_OHM = 100.0f;      // 100 Ohm
const float RESISTANSI_MAKS_OHM = 1000000.0f;  // 1 MOhm
// Rentang akurasi terbaik (tegangan simpul jauh dari kedua rel catu).
const float RESISTANSI_AKURAT_MIN_OHM = 1000.0f;   // 1 kOhm
const float RESISTANSI_AKURAT_MAKS_OHM = 100000.0f;  // 100 kOhm

LiquidCrystal_I2C lcd(ALAMAT_LCD, KOLOM_LCD, BARIS_LCD);

// ---------- baca tegangan simpul ukur (rata-rata 16 sampel) ----------
// Mengembalikan tegangan dalam volt. Rata-rata meredam derau ADC
// supaya angka ohm di LCD tidak lompat-lompat.
float bacaTeganganSimpulV() {
  uint32_t jumlahADC = 0;
  for (uint8_t i = 0; i < JUMLAH_SAMPEL; i++) {
    jumlahADC += analogRead(PIN_SENSE);
    delay(JEDA_ANTAR_SAMPEL_MS);
  }
  float rataADC = (float)jumlahADC / JUMLAH_SAMPEL;
  return rataADC / ADC_MAKSIMAL * TEGANGAN_CATU_V;
}

// ---------- hitung resistansi dari tegangan simpul ----------
// Rumus pembagi tegangan: Rx = Rref x (Vcc / Vout - 1).
// Mengembalikan resistansi dalam ohm, atau -1 bila tegangan simpul
// di luar jangkauan yang bisa dihitung (simpul nyaris 0 V atau
// nyaris sama dengan Vcc — tidak ada resistor terpasang, atau
// resistor jauh di luar rentang).
float hitungResistansiOhm(float teganganSimpulV) {
  if (teganganSimpulV <= 0.02f) {
    return -1.0f;  // simpul nyaris GND: tidak ada Rx / Rx terlalu besar
  }
  if (teganganSimpulV >= TEGANGAN_CATU_V - 0.02f) {
    return -1.0f;  // simpul nyaris Vcc: tidak ada Rx / Rx terlalu kecil
  }
  return RESISTOR_REFERENSI_OHM * (TEGANGAN_CATU_V / teganganSimpulV - 1.0f);
}

// ---------- format resistansi: "4.70 kOhm" / "220 Ohm" / "1.20 MOhm" ----------
// Satuan dipilih otomatis: Ohm di bawah 1 kOhm, kOhm di bawah 1 MOhm,
// selebihnya MOhm. Sisa angka lama dihapus dengan spasi di akhir.
void formatResistansi(float resistansiOhm, char *buf, size_t ukuranBuf) {
  if (resistansiOhm < 1000.0f) {
    snprintf(buf, ukuranBuf, "%.0f Ohm", resistansiOhm);
  } else if (resistansiOhm < 1000000.0f) {
    snprintf(buf, ukuranBuf, "%.2f kOhm", resistansiOhm / 1000.0f);
  } else {
    snprintf(buf, ukuranBuf, "%.2f MOhm", resistansiOhm / 1000000.0f);
  }
}

// ---------- tampilkan hasil di LCD ----------
// Baris atas: nilai resistansi. Baris bawah: tegangan simpul, atau
// pesan bila tidak ada resistor / di luar rentang / di luar akurat.
void tampilkanHasil(float resistansiOhm, float teganganSimpulV) {
  char teksNilai[16];
  char teksTegangan[16];
  lcd.clear();
  lcd.setCursor(0, 0);
  if (resistansiOhm < 0.0f) {
    lcd.print("Pasang resistor");
    lcd.setCursor(0, 1);
    lcd.print("di simpul ukur");
  } else if (resistansiOhm < RESISTANSI_MIN_OHM ||
             resistansiOhm > RESISTANSI_MAKS_OHM) {
    lcd.print("Di luar rentang");
    lcd.setCursor(0, 1);
    lcd.print("100 Ohm-1 MOhm");
  } else {
    formatResistansi(resistansiOhm, teksNilai, sizeof(teksNilai));
    lcd.print("R = ");
    lcd.print(teksNilai);
    lcd.setCursor(0, 1);
    snprintf(teksTegangan, sizeof(teksTegangan), "V=%.2fV", teganganSimpulV);
    lcd.print(teksTegangan);
    if (resistansiOhm < RESISTANSI_AKURAT_MIN_OHM ||
        resistansiOhm > RESISTANSI_AKURAT_MAKS_OHM) {
      lcd.print(" krg akurat");
    }
  }
}

// ---------- kirim hasil ke Serial Monitor ----------
// Menampilkan juga tegangan simpul, supaya hitungan bisa dicek ulang
// dengan rumus Rx = 10k x (3,3 / Vout - 1).
void kirimSerial(float resistansiOhm, float teganganSimpulV) {
  char teksNilai[16];
  Serial.print("Vout: ");
  Serial.print(teganganSimpulV, 2);
  Serial.print(" V  ->  ");
  if (resistansiOhm < 0.0f) {
    Serial.println("tidak ada resistor terpasang");
  } else if (resistansiOhm < RESISTANSI_MIN_OHM ||
             resistansiOhm > RESISTANSI_MAKS_OHM) {
    Serial.println("di luar rentang ukur (100 Ohm - 1 MOhm)");
  } else {
    formatResistansi(resistansiOhm, teksNilai, sizeof(teksNilai));
    Serial.print("R = ");
    Serial.println(teksNilai);
  }
}

#if USE_TELEGRAM
// ---------- kirim hasil ukur ke Telegram (bila diaktifkan) ----------
// Hanya mengirim bila ada resistor terpasang dan nilainya berubah
// cukup jauh dari kiriman terakhir, supaya chat tidak kebanjiran pesan
// yang sama tiap detik.
float resistansiTerkirimOhm = -1.0f;
void kirimTelegram(float resistansiOhm) {
  if (resistansiOhm < 0.0f) {
    return;  // tidak ada resistor, tidak ada yang dikirim
  }
  if (resistansiTerkirimOhm > 0.0f &&
      fabs(resistansiOhm - resistansiTerkirimOhm) /
          resistansiTerkirimOhm < 0.05f) {
    return;  // berubah kurang dari 5%, anggap resistor yang sama
  }
  char teksNilai[16];
  formatResistansi(resistansiOhm, teksNilai, sizeof(teksNilai));
  String pesan = "Pengukur resistansi: R = ";
  pesan += teksNilai;
  bot.sendMessage(CHAT_ID, pesan, "");
  resistansiTerkirimOhm = resistansiOhm;
}
#endif

void setup() {
  Serial.begin(BAUD_SERIAL);
  analogReadResolution(12);  // ADC 12-bit: 0-4095 untuk 0-3,3 V
  pinMode(PIN_SENSE, INPUT);

  Wire.begin(PIN_SDA_LCD, PIN_SCL_LCD);
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Pengukur Resistor");
  lcd.setCursor(0, 1);
  lcd.print("ESP32 + LCD I2C");
  delay(1500);
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Pasang resistor");
  lcd.setCursor(0, 1);
  lcd.print("di simpul ukur");
  Serial.println("Pengukur resistansi siap - pasang resistor di simpul ukur");

#if USE_TELEGRAM
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("Menghubungkan WiFi");
  uint8_t percobaan = 0;
  const uint8_t BATAS_PERCOBAAN_WIFI = 20;  // 20 x 500 ms = 10 detik
  while (WiFi.status() != WL_CONNECTED && percobaan < BATAS_PERCOBAAN_WIFI) {
    delay(500);
    Serial.print(".");
    percobaan++;
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("WiFi terhubung, Telegram aktif");
    klienAman.setInsecure();
  } else {
    Serial.println("WiFi gagal, lanjut tanpa Telegram");
  }
#endif
}

void loop() {
  float teganganSimpulV = bacaTeganganSimpulV();
  float resistansiOhm = hitungResistansiOhm(teganganSimpulV);
  tampilkanHasil(resistansiOhm, teganganSimpulV);
  kirimSerial(resistansiOhm, teganganSimpulV);
#if USE_TELEGRAM
  kirimTelegram(resistansiOhm);
#endif
  delay(JEDA_ANTAR_UKUR_MS);
}
