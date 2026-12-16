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
| 预设 | 默认 Basil（罗勒），另有 Snake plant（虎尾兰）和 Indoor foliage（室内观叶植物）。默认浇水参考值 45%、20%、50%，均为校准后的相对刻度。可在 Custom targets 覆盖单项。 |
| 灯条 | 先发 `LED TEST` 检查 8 颗灯。历史灯按日期由旧到新排列，使用当天有效的土壤与温度平均得分和累计达标光照。第八颗显示当前评分。绿、黄、红对应 Good、Need more care、Bad，正常运行不使用蓝灯，无有效评分则熄灭。 |
| 舵机 | 如果没有保存过机械标定，先用 `SERVO CENTER` 找中位，再通过 `SERVO US <微秒>` 小步移动。指针分别对准纸面上 Good、Need more care、Bad 三个刻度，在每个刻度发送对应的 `SERVO LEFT`、`SERVO MID`、`SERVO RIGHT`，最后发送 `SERVO SAVE`。`VIEW` 回到正常展示。没有可评级状态时停止更新指针目标。 |
| 休眠和历史 | USB 连电脑时用于调试。拔掉 USB、用电池启动后，等展示结束或从串口发 `BAT APP` 后重启测试。休眠时定时后台采样，每 10 分钟一个光照样本，每满一小时保存一次。OLED、灯条和舵机不会被定时采样唤醒。持续触摸锡纸约 300ms 以确认唤醒；正常展示为 4 秒表情、60 秒数据及 1.5 秒休眠动画。打开 CSV，可看到小时光照均值、有效采样数和按当前亮度目标估算的分钟数。 |

网页上的 Temperature 是外露探头附近的温度。光照用 lux 估算达标时长，日间可根据实时样本提醒偏暗，完整日评级按下文的采样规则计算。降温或升温提醒要连续两个 10 分钟采样落在同一侧才触发。网页、舵机及当前 LED 使用同一状态，历史 LED 采用每天的汇总。


## 评分与历史

- 权重依次为土壤、光照、室温。Basil 45/35/20，Snake plant 50/25/25，Indoor foliage 50/30/20。这些是原型的养护权重。
- 部分指标缺失时按有效指标重新加权，临时评分最高 69；全部指标无效时不显示分数。网页和舵机按同一个连续分数走，建议用 `GAUGE 55` 和 `GAUGE 65` 验证能对准两个不同位置。
- 日间光照默认使用 08:00–20:00 的英国当地时间，可在 Custom targets 改。已经达到当日光照目标时记满分。日间连续三次低于亮度目标时提醒偏暗，否则至少有 3 个有效样本、覆盖已过时段的 75% 后，按当前累计进度打分。全天未达标时，需有 75% 的日间采样覆盖才做判断。默认持续偏湿提醒为 24 小时，虎尾兰为 12 小时。
- Download CSV 仅导出有日期的历史。Download undated readings 单独导出未同步日期的数据。先打开网页同步设备时间，让设备运行过一个小时记录边界后开始出现新的每小时条目。新记录区分 0 分钟达标和无有效光照采样。
