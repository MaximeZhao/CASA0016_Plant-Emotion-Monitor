# User guide
1. Upload the sketch with flash erase disabled. Use serial monitor at 115200 baud, New Line.
2. Touch the foil leaf and connect to the PlantWeek Wi-Fi access point. Use the password configured in the sketch; open http://192.168.4.1.
3. Select a plant preset or customise targets. The browser can synchronise the device clock.
4. Calibrate soil using the same pot and probe depth: capture dry soil, then moist soil after watering and drainage. Set a relative watering threshold.
5. Read the gauge, screen and LEDs; export dated or undated CSV from the webpage.

Useful serial commands: `HELP`, `I2C SCAN`, `DATA`, `OLED TEST`, `LED TEST`, `HEALTH STATUS`, `HEALTH TEST 85`, `HEALTH AUTO`, `VIEW`. For mechanical calibration use `SERVO CENTER`, small `SERVO US` steps, then `SERVO LEFT`, `SERVO MID`, `SERVO RIGHT` and `SERVO SAVE` at the respective physical marks. Avoid forcing the pointer beyond its mechanical limits.

For battery testing disconnect USB and observe at least three background sample intervals. Keep existing calibration unless a new calibration is necessary.
