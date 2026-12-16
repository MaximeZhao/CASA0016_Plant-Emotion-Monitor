# Health scoring
The score is a rule-based weighted average of available component scores, from 0 to 100.

| Preset | Temperature °C | Water below | Minimum lux | Light goal | Soil/light/temp weights |
|---|---|---|---|---|---|
| Basil | 18–28 | 45% | 10000 | 6 h | 45/35/20 |
| Snake plant | 16–28 | 20% | 500 | 6 h | 50/25/25 |
| Indoor foliage | 18–24 | 50% | 2500 | 6 h | 50/30/20 |

Soil moisture is estimated relative to dry and moist reference readings from the same pot, not absolute volumetric water content. Soil score is 100 at or above the watering threshold, otherwise proportional to moisture divided by the threshold. Persistent wetness can reduce soil score. Temperature score is 100 within range and decreases by 15 points per degree outside it, bounded to 0–100. Light scoring uses accumulated on-target time and sampling coverage; low light can trigger a warning. Default daylight window is 08:00–20:00 local UK time.

Available component weights are renormalised when readings are missing; incomplete evidence or the issue flag caps the score at 69. No valid components means no score. Green: 70–100; yellow: 40–69; red: 0–39; unscored: off. Historical scores use stored daily readings and current targets, so changing targets can change historical colours.

These weights are prototype design choices, not experimentally validated horticultural thresholds.
