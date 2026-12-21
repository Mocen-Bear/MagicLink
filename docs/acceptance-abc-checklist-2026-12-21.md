# A–F 真机验收脚本/预期清单（只列清单，不执行）

设备：ESP32-S3（MagicLink 固件，4bd1522 + 三项构建修补）；目标：STM32F407（C 板）。
基路径：`http://<设备地址>/api/v1`；WS：`ws://<设备地址>/api/v1/stream`。AP 默认地址 `192.168.4.1`。
所有写 HTTP 需带 `X-MagicLink-Connection: <controller connection_id>`。

通用前置：
- 确认设备启动、`GET /status` 返回 `backend_available=true`、`controller=none`、`target_state=disconnected`；记录 `boot_id`、`target_epoch`。
- 脚本在 repo `scripts/` 下执行；每个用例保存请求/响应原文和 WS 事件原文到报告目录。

## A 组：只读观察者（新增，低风险，优先）

| ID | 步骤/脚本 | 预期 |
| --- | --- | --- |
| A1 | 浏览器/WS 建 1 个控制者（hello `role: control` 或省略），再开 1、2、3 个观察者（`role: observer`）；用 `scripts/api-stream.mjs` 或等效 WS 客户端记录 hello 响应与事件 | 控制者收到 `hello role:"control"`；3 个观察者各收到 `hello role:"observer"` 和各自独立 16 位十六进制 `connection_id`；`GET /status` 显示 `controller` 和观察者计数符合预期 |
| A2 | 在已有 1 控制者 + 3 观察者时，再发起第 4 个 `role: observer` hello；另起一个 `role: control` hello | 第 4 个观察者返回 `{"op":"error","error":{"code":"connection_busy"}}` 并断线；控制申请也返回 `connection_busy`；网页端此时自动回退为观察者（Playwright mock 已覆盖，真机需截图/日志） |
| A3 | 观察者调用 `GET /status`、`GET /capabilities`、`GET /channels`；观察者订阅已有流（RTT/UART/内存采样）；观察者发送所有写 HTTP：`POST /target/connect`、`POST /target/disconnect`、`POST /target/halt`、`POST /target/resume`、`POST /target/reset`、烧录/OTA/采样配置请求 | 读接口正常；写接口设备端返回 `409 control_required`，无半执行、无状态变化 |
| A4 | 观察者主动断开 WebSocket；再重新申请 observer; 控制者关闭连接 | 观察者席位回收可重新加入；控制者关闭后 `GET /status` 显示 `controller=none`；观察者保持只读、不自动升级；真实 WS 收到 `control.changed`（带 `connection_id`）、`stream.ended`、`sampler.state` 事件 |
| A5 | 控制者持有（WebSocket 或 GDB）时启动观察者；GDB 连接 TCP 3333 并做断点/暂停/继续；观察者同时保留 | GDB 占用控制席位时观察者仍可加入；观察者在场时 GDB 正常连接/调试，互斥不回归 |

## B 组：真实网页 429 与防连点（新增行为，低风险）

| ID | 步骤 | 预期 |
| --- | --- | --- |
| B1 | 用浏览器/自动化页在 60 秒内连续触发 8 个不同 mutation 请求填满去重槽（或等效触发 `429`）；记录第 9 个请求的响应与 UI 文案 | 返回 `429 request_cache_full`；页面显示“请稍后再试”类提示，按钮处于禁用/`actionBusy` 状态，不出现重复下发 |
| B2 | 等待约 60 秒（或断开重连清窗口）后重试 | 请求恢复成功，无需硬刷新 |
| B3 | 对同一按钮快速双击/连点 | 第二次点击在 `actionBusy` 期间被忽略；只下发一次请求 |

## C 组：OTA 与维护窗口（高风险，需用户同意、设备旁有人）

| ID | 步骤 | 预期 |
| --- | --- | --- |
| C1 | 通过网页或 `POST /ota/upload` 上传合法固件，开始升级 | 返回 job/进度；真实 WS 收到 `maintenance.state active:true`；维护期间 RTT 轮询/内存采样暂停、UART 接收继续（若已启用 UART） |
| C2 | 升级成功但未最终复位前，检查维护结束事件与状态 | 收到 `maintenance.state active:false`（未复位情形）；RTT/内存采样按原配置恢复 |
| C3 | 升级最终复位 ESP32 | 按设计连接断开，可能收不到 `active:false`；重连后以 `GET /status` 的 `maintenance` 和 OTA 查询为准，页面重连状态正确 |
| C4 | 上传失败/校验失败/中途断线场景 | 设备返回相应错误，不走到半写状态；支持回滚验证（失败后旧固件仍可启动） |

## D 组：目标烧录 ELF（已有功能，本轮未复验）

| ID | 步骤 | 预期 |
| --- | --- | --- |
| D1 | 准备真实 F407 ELF（含 DWARF），网页/`POST /flash` 上传烧录 | 烧录成功，`job.progress` 推进；结束后目标自动复位，`target_epoch` 递增 |
| D2 | 烧录后检查执行态 | 优先以 `target_execution === 'running'` 判断（若烧录后设计为保持暂停，则需明确点 Resume 后才 running） |
| D3 | 烧录失败/断线 | 不自动运行；断线停止烧录且不支持续烧；失败不破坏可恢复状态 |
| D4 | 烧录期间 RTT/内存采样/UART | 烧录期间 RTT 轮询和内存采样暂停，UART 接收继续（若已启用） |

## E 组：AP/STA 网络（已有功能，本轮未复验；需确认是否仍纳入本版验收）

说明：之前 `03-我们这边现在能做的` 和交接摘要把“真实路由器 SSID/密码”列为 E 组条件，容易误导。已有 README 入口提到热点配网，但第一版交付说明 `docs/first-version-2026-12-18.md` 把 STA/AP+STA 列为 P1 可选缺口，并未承诺本版必须支持；是否真的需要路由器请先确认。若产品定位是“设备自建 AP、用手机/电脑直连”，则不需要真实路由器；若还需要“ESP32 连到现有 Wi-Fi”，才需要路由器 SSID/密码和现场网络。

| ID | 步骤 | 预期 |
| --- | --- | --- |
| E1 | 仅用设备自建 AP（手机或电脑直连 `192.168.4.1`）访问 `/status`、网页、WS | 不依赖外部路由器可用；此路径应作为默认验收 |
| E2 | （仅当确认需要 STA 时）配置 STA 连接真实路由器（SSID/密码），验证设备联网可达 | 连接成功；`/status`/网络接口显示 STA 已连；若要求 AP+STA 同时工作才检查共存 |
| E3 | （仅当需要时）AP/STA 模式切换、热点切换、NVS 保存、重启后保留、断电/复电保留 | 设置持久化；失败时回退可用；不会卡死成不可达；不需要 STA 时跳过 |

## F 组：UART / RTT / 内存采样 / GDB 专项（已有功能，本轮未复验）

| ID | 步骤 | 预期 |
| --- | --- | --- |
| F1 | F407 TX 接 ESP32 RX（确认电平与波特率），启用 UART 日志/数据接收 | UART 端到端数据到达网页/WS，无乱码/丢帧；烧录期间 UART 继续接收（若适用） |
| F2 | RTT 自动搜索/固定控制块、双通道日志/CSV；采样器同时运行 | RTT 与 10ms RAM 采样共存，无缺口（沿用此前 120s/20s 记录作为参考，本轮再跑短时确认） |
| F3 | 按地址/类型采样、按 ELF 变量名采样、采样器失效/重建、烧录/复位后地址不自动恢复 | 采样数据正确；失效后按设计重建；复位/烧录后旧地址不自动启用，需重新创建 |
| F4 | GDB TCP 3333 连接、断点、暂停/继续、显式 `detach` 与网页主动断开 | 两条路径行为与 README 表格一致：detach 继续运行并关闭连接；网页断开清理断点并保留目标当前运行/暂停态 |

## 每组记录要求

- 保存：命令/脚本、原始 HTTP/WS 响应、截图（如适用）、最终 `/status` 快照。
- 失败时记录：错误码、设备串口日志、目标当前 `/status` 与 `target_execution`、是否可恢复。
- 未经许可不执行 C 组高风险操作、不改网络、不做烧录/复位压测。
