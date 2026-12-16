# Power management
The firmware uses a 10-minute background sampling interval and hourly logging. During deep sleep the ESP32 is intended to wake briefly, sample and return to sleep without starting the interactive display. Touch wake is checked again before display activation. The latest revision attempts a timer-only fallback if normal wake configuration fails; this may temporarily prevent touch wake. USB debugging can keep the device active.

Normal interaction: 4 s expression, 60 s readings, 1.5 s sleep animation. Background sampling should not play animations. Cold power-on and USB debugging differ from battery sleep behaviour.

The prototype uses an 800 mAh battery and boost converter. Actual runtime has not been established by a controlled discharge test. Previous brownout behaviour and unwanted wakeups motivate further testing. Measure battery-side active and sleep current, and check supply voltage during servo movement. Do not disable brownout protection.
