# PlantWeek

The dashboard opens with the supplied PlantGuage.pdf artwork and its live needle. Soil condition, root temperature, and light are shown below it. Open **Show readings and sensor details** to see the raw soil measurement or browse the saved history. PlantWeek uses the on-device web server approach from [CASA0014 L3 Web LED](https://workshops.cetools.org/codelabs/CASA0014-2-Web-LED/index.html).

## Start the live view

1. Open [PlantWeekDisplay.ino](PlantWeekDisplay.ino) in Arduino IDE. Select your ESP32-S3 and USB port. Use **USB CDC On Boot = Enabled** and **Erase All Flash Before Sketch Upload = Disabled** so the upload preserves your calibration and saved readings.
2. Touch the foil leaf to wake the device. On your phone or computer, join **PlantWeek** Wi-Fi with the password **PlantWeek2026**. Stay connected if it shows a message about internet access.
3. Open [the PlantWeek dashboard](http://192.168.4.1/). The browser sets the ESP32 clock if needed. Live readings refresh independently of storage. The servo points to GOOD, NEED MORE CARE, or BAD based on the calibrated soil reading and the configured root temperature range. Enter that range under Plant preferences. Touch the leaf to demonstrate the OLED and view the driest completed day.
4. Click **Download readings (CSV)** to save a copy of the history. The ESP32 saves one valid reading per hour while awake or asleep. With no synced clock, CSV lists the session and time since power-on. Syncing the clock preserves the sampling schedule. The rolling archive retains the current day and the previous seven days. Older entries saved at the 15-minute interval remain available until they age out. The `DATA` serial command exports the same history.

If the dashboard says the soil level needs setup, open the Arduino serial monitor at **115200 / New Line**. Use `1` with the probe in the dry reference and `2` with it in the moist reference. The moisture percentage in Details is relative to those references. To test the full hardware, send `PROJECT TEST`, then `APP` and `LIVE` to resume measurement. `DEMO` lets you show a simulated week and pauses archive writes.

## Set up the health dial

Align the centre with the yellow NEED MORE CARE tick, the left with green GOOD, and the right with red BAD. Centre the servo before mounting the pointer using **SERVO CENTER**. Move to each tick with **SERVO US**, mark each with **SERVO LEFT**, **SERVO MID**, and **SERVO RIGHT**, and save with **SERVO SAVE**.

**GAUGE 85**, **GAUGE 55**, and **GAUGE 20** test the three positions. **GAUGE AUTO** resumes automatic operation. If a required sample is unavailable the web page shows No reading and the physical pointer holds its last position. Apply the plant's root temperature target on the web page. This changes the assessment thresholds. With no temperature target, the dial uses soil moisture alone.

## Automatic sleep and foil wake

- The OLED displays sleep icon at reduced contrast. While connected to a computer over native USB, the firmware keeps the programming port available. On battery power, the initial window for joining Wi-Fi lasts 45 seconds. At the end of a touch scene the normal display sequence returns to sleep automatically.
- During deep sleep the ESP32 wakes each hour to read the sensors and write to flash. It keeps the same sleep icon, leaves NeoPixels and servo PWM off, and powers the BH1750 back down after sampling.
- Touch the foil leaf on GPIO8 to wake the OLED, resume the dial and LEDs, and restart the PlantWeek Wi-Fi. An already open dashboard retries its connection. Rejoin the PlantWeek network if your device switched to another network.
- The optional serial sleep icon command starts the same automatic hourly-logging mode immediately. **BAT TEST**, **BAT LED**, and **BAT SERVO** still schedule a test for the next boot.
- Servo PWM stops at its last position with no park move. The unpowered control signal does not provide holding torque. Existing hardware keeps the OLED and peripherals on the supply rails. The firmware sends black to the LED strip and turns off drive signals. Full removal of peripheral supply current requires power switching hardware.

## Recover a missing USB port

With the USB data cable connected, hold **BOOT**, press and release **RESET/EN**, then release **BOOT**. Select the newly listed USB serial port in Arduino IDE, set **USB Mode** to **Hardware CDC and JTAG** and **USB CDC On Boot** to **Enabled**, and upload. Press RESET/EN once after uploading if the board remains in download mode.
