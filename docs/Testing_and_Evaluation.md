# Testing and evaluation

| Test | Acceptance criterion | Status |
|---|---|---|
| OLED and touch | Wake on deliberate touch, display readings | Prototype demonstrated; latest revision retest pending |
| Soil calibration | Dry and moist references saved; relative value responds | Prototype demonstrated |
| Gauge | Scores 85, 55, 20 map to correct regions | Latest revision retest pending |
| LED strip | RGB test works; normal scores use red/yellow/green | Earlier RGB test reported successful |
| Web preferences | Save preset and targets; displays agree | Synchronisation retest pending |
| Silent sampling | No spontaneous display over at least 30 min on battery | Pending |
| History | Dated and undated exports; missing days dark | Partial prototype evidence |
| Battery | Measure current and runtime under defined use | Pending |

Known limitations: occasional display disagreement, clock loss after power interruption, false wakeups and previous brownout reports. The latest firmware attempts to address wake behaviour, but no independent compile or hardware test was performed for this package. Record actual measurements and dates before claiming fixes are verified.
