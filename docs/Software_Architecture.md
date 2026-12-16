# Software architecture
```mermaid
flowchart TD
 A[Soil probe and BH1750] --> B[ESP32 sensor sampling]
 B --> C[Rule-based health assessment]
 D[Plant presets and custom targets] --> C
 B --> E[Persistent history]
 C --> F[OLED and servo gauge]
 C --> G[Live LED]
 E --> H[Seven-day LEDs]
 E --> I[Local web server and CSV]
 C --> I
 I --> D
```
The Arduino sketch manages sensor acquisition, scoring, display, touch, sleep, persistent settings and HTTP endpoints. PlantWebPage.h embeds the HTML, CSS and JavaScript. The ESP32 creates its own Wi-Fi access point. The browser polls `/api/live`, posts preferences to `/api/preferences`, calibrates via `/api/soil` and synchronises the clock via `/api/clock`. History is available at `/history.csv`; undated records are exported separately. Preferences storage retains calibration and history across normal resets. No external backend is needed.
