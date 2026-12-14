# PlantWeek

本文件夹是完整 Arduino 工程。网页和 OLED 均使用英文。

## 上传与连接

1. 在 Arduino IDE 打开 `PlantWeekDisplay.ino`，选 **ESP32S3 Dev Module**。
2. **USB Mode** 选 **Hardware CDC and JTAG**，**USB CDC On Boot** 选 **Enabled**，**Erase All Flash Before Sketch Upload** 选 **Disabled**，保留设备已存的历史和配置。
3. 串口监视器设 **115200 baud**、换行 **New Line**。手机连接 **PlantWeek** Wi-Fi，密码是 `PlantWeek2026`，打开 `http://192.168.4.1`。网页第一次连接会同步设备时钟，历史按英国当地时间分组。

沿用现有接线：SDA GPIO4、SCL GPIO5、舵机 GPIO6、蜂鸣器 GPIO7、触摸 GPIO8、NeoPixel 数据 GPIO9。OLED 探测 0x3C/0x3D，土壤探头为 0x36，光照探测 0x23/0x5C。

## 首次验收

| 项目 | 操作和预期结果 |
|---|---|
| OLED | 串口发 `OLED TEST`。正常启动或摸锡纸后，先显示表情，再显示英文的 Soil、Temperature 和 Light。睡前短暂显示睡觉图标，然后熄屏。 |
| 土壤 | 有原始读数但未校准时显示 `Raw 612` 这一类读数和 `Not calibrated`，无有效数据时显示破折号和 `No reading`。旧测试参考值不会被当作已校准。网页 **Soil calibration** 中，用同盆同深度先后保存 dry、moist 两个参考值。两点差距至少 20 个原始单位才接受。 |
| 预设 | 选植物即可使用预设。浇水起始值为 Indoor foliage 35%、Pothos 35%、Snake plant 20%、Fern 50%、Basil 45%。Basil 同时预设 18–28 °C、每天约 6 小时达到 10,000 lx，作为室内试验起点。它们是此项目相对湿度刻度上的可调起始值。**Custom targets** 可只填某一项，保存后面板收起。清空覆盖值会用回预设。 |
| 灯条 | 先发 `LED TEST`，确认 RGB 和 8 颗灯逐一亮起。默认是 RGB。如果实物是 RGBW，用 `LED RGBW` 切换并保存格式。正常展示时前七颗为最近七个完整日，按旧到新排列。第八颗是当前状态。绿为 Good，黄为 Need more care，红为 Bad，蓝表示暂时无法评级。无对应历史的日期保持熄灭。 |
| 舵机 | 如果没有保存过机械标定，先用 `SERVO CENTER` 找中位，再通过 `SERVO US <微秒>` 小步移动。指针分别对准纸面上 Good、Need more care、Bad 三个刻度，在每个刻度发送对应的 `SERVO LEFT`、`SERVO MID`、`SERVO RIGHT`，最后发送 `SERVO SAVE`。`VIEW` 回到正常展示。没有可评级状态时停止更新指针目标。 |
| 休眠和历史 | USB 连电脑时用于调试。拔掉 USB、用电池启动后，等展示结束或从串口发 `BAT APP` 后重启测试。休眠时定时后台采样，每 10 分钟一个光照样本，每满一小时保存一次。OLED、灯条和舵机不会被定时采样唤醒。摸锡纸直接回展示页。打开 CSV，可看到小时光照均值、有效采样数和按当前亮度目标估算的分钟数。 |

网页上的 Temperature 是外露探头附近的温度。光照用 lux 估算达标时长，低光提醒只在上一天有至少 75% 的有效样本时参与评级。降温或升温提醒要连续两个 10 分钟采样落在同一侧才触发。网页、舵机及当前 LED 使用同一状态，历史 LED 采用每天的汇总。
