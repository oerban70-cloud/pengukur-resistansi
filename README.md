# Pengukur Resistansi — ESP32 + LCD I2C

Resistor di laci nilainya sudah pudar, berapa ohm sebenarnya? Alat kecil
ini membaca resistansi langsung, tanpa multimeter: pasang resistor, nilainya
tampil di LCD 16x2 dalam Ohm, kOhm, atau MOhm — otomatis. Rentang ukur
100 Ohm sampai 1 MOhm, cocok buat memilah resistor bekas, mengecek resistor
yang dicurigai putus atau berubah nilai, atau sekadar tahu nilai resistor
tanpa label di laci komponenmu.

Video penjelasan (60 detik):
https://www.youtube.com/shorts/Pv2efoT56SA

## Komponen

| Bagian | Keterangan |
|---|---|
| ESP32 DevKit | Otak alat, membaca ADC dan menghitung R |
| LCD 16x2 I2C (0x27) | Tampil nilai resistansi + tegangan simpul |
| Resistor referensi 10 kOhm | Pembagi tegangan, ke GND |
| Resistor yang diuji | 100 Ohm - 1 MOhm |
| Adaptor USB 5V 2A | Catu daya |

## Wiring

| Dari | Ke |
|---|---|
| Resistor diuji kaki A | 3V3 ESP32 |
| Resistor diuji kaki B | Simpul ukur (ESP32 GPIO34, ADC) |
| Resistor referensi 10 kOhm | Simpul ukur ke GND |
| LCD SDA | ESP32 GPIO21 |
| LCD SCL | ESP32 GPIO22 |
| LCD VCC | 5V |
| LCD GND | GND |
| Adaptor USB 5V | ESP32 VIN |
| Semua GND | Digabung |

Skema lengkap: [schematic.png](schematic.png)

## Cara kerja

Resistor yang diuji (Rx, di atas) dan resistor referensi 10 kOhm (di bawah,
ke GND) membagi tegangan 3,3 V. ESP32 membaca tegangan di simpul tengah
lewat ADC 12-bit, lalu menghitung Rx dari rumus pembagi tegangan. Pembacaan
dirata-rata dari 16 sampel ADC supaya angka di LCD stabil.

```
Vout = 3,3 V x 10k / (Rx + 10k)
Rx   = 10k x (3,3 / Vout - 1)
```

Contoh angka: Rx 1 kOhm menghasilkan Vout 3,0 V (ADC 3723); Rx 4,7 kOhm
menghasilkan 2,24 V (ADC 2786); Rx 10 kOhm menghasilkan 1,65 V (ADC 2048);
Rx 100 kOhm menghasilkan 0,3 V (ADC 372). Hasil tampil di LCD dan dikirim
juga ke Serial Monitor (115200 baud), lengkap dengan tegangan simpulnya
supaya hitungan bisa dicek ulang.

## Batas ukur

| Hal | Nilai |
|---|---|
| Rentang | 100 Ohm - 1 MOhm |
| Akurasi terbaik | 1 kOhm - 100 kOhm |
| Tampil Ohm | Di bawah 1 kOhm |
| Tampil kOhm | 1 kOhm - 1 MOhm |
| Tampil MOhm | Di atas 1 MOhm |
| Pin baca | GPIO34 (ADC 12-bit) |
| Rata-rata sampel | 16 sampel ADC |

Di dekat batas rentang, satu langkah ADC mewakili perubahan Rx yang besar,
jadi LCD menandai hasil di luar 1 kOhm - 100 kOhm sebagai kurang akurat.

Perhatian: ukur resistor yang SUDAH DILEPAS dari rangkaian — jangan ukur
resistor yang masih terpasang di rangkaian bertegangan, karena tegangan
luar akan merusak hasil dan bisa merusak pin ADC ESP32. Resistor yang
diuji tidak punya polaritas, boleh dipasang bolak-balik.

## Konfigurasi di sketch

| Konstanta | Nilai bawaan | Arti |
|---|---|---|
| `PIN_SENSE` | 34 | Baca tegangan simpul ukur (ADC) |
| `PIN_SDA_LCD` | 21 | SDA bus I2C |
| `PIN_SCL_LCD` | 22 | SCL bus I2C |
| `ALAMAT_LCD` | 0x27 | Alamat I2C LCD 16x2 |
| `TEGANGAN_CATU_V` | 3.3 | Tegangan catu pembagi (volt) |
| `RESISTOR_REFERENSI_OHM` | 10000 | Resistor referensi (ohm) |
| `JUMLAH_SAMPEL` | 16 | Sampel ADC yang dirata-rata |
| `JEDA_ANTAR_UKUR_MS` | 1000 | Jeda antar pengukuran |
| `USE_TELEGRAM` | 0 | 1 = kirim hasil ke Telegram |
| `BAUD_SERIAL` | 115200 | Kecepatan Serial Monitor |

## Compile (terverifikasi)

- Board: ESP32 DevKit (esp32:esp32:esp32), ESP32 core 4.0.0, arduino-cli 1.6.0
- Sketch: 325.237 byte (24%) dari 1.310.720 byte flash
- RAM: 24.704 byte (7%) dari 327.680 byte
- Library: LiquidCrystal_I2C 1.1.2 (lihat folder `libraries/`)
