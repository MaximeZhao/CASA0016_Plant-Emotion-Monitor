# Hardware and wiring

| Component | Connection | Purpose |
|---|---|---|
| ESP32-S3 | Controller | Processing, Wi-Fi AP, sleep |
| SSD1306 OLED | I2C 0x3C/0x3D | Expressions and readings |
| Soil probe (seesaw) | I2C 0x36 | Relative soil moisture and probe temperature |
| BH1750 | I2C 0x23/0x5C | Illuminance in lux |
| Servo | GPIO6 | Physical gauge |
| Buzzer | GPIO7 | Audio feedback |
| Foil leaf | GPIO8 | Capacitive touch |
| 8 NeoPixels | GPIO9 | History and live status |
| 800 mAh battery and boost module | Power supply | Portable operation |

I2C SDA = GPIO4; SCL = GPIO5. All modules require a common ground. Confirm module supply ratings and logic levels before wiring; the exact boost converter and servo models are not documented. Do not power a servo from a GPIO pin. Keep touch wiring away from switching power and servo wiring.

A measured circuit schematic and exact part numbers should be added when available. This pin table is derived from the firmware, not a verified electrical schematic.
