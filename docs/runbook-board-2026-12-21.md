# 真机接通后执行单（2026-12-21）

依据：`acceptance-abc-checklist-2026-12-21.md`、`HANDOFF-队友验收审核-2026-12-21.md`。本文件只做“设备接到这台电脑后按顺序怎么做”，不是已完成证据。

## 0. 接通动作（用户操作）

1. 把 ESP32-S3 用 USB 数据线接到当前电脑并上电。
2. 确认出现串口（预期 CP210x `COM5` 或 USB-JTAG `COM6`）或热点 `MagicLink-F7840C` 可见。
3. 我的检查：`[System.IO.Ports.SerialPort]::GetPortNames()` 出现 COM5/COM6；`Test-Connection 192.168.4.1` 通；或 `netsh wlan show networks` 出现 MagicLink。
4. 若只有串口、没有热点：可先用 `idf.py -p COM? monitor` 看启动日志确认固件，再连热点。

## 1. 只读基线（不改任何状态）

目标：确认设备在线且干净，记录 `boot_id`、`target_epoch`。

```powershell
# base 用 192.168.4.1 或实际地址
node scripts/board-smoke.mjs http://192.168.4.1
```

记录：`GET /api/v1/capabilities`（应含 max_connections=4、max_controllers=1、max_observers=3、observer_role=true）、`GET /api/v1/status`（`controller=none`、`target_state=disconnected`、`backend_available=true`）、`GET /` 返回网页。

## 2. A 组：只读观察者（低风险，先做）

需要：仅 ESP32 + 自建 AP，不需要 F407。

- 1 控制者 + 3 观察者可加入；第 5 个 WS 被拒（`connection_busy`）。
- 观察者写操作返回 `409 control_required`（选无副作用操作）。
- 断开观察者/控制者后席位回收，观察者不自动升级为控制者。
- 真实 WS 能收到 `control.changed`、`stream.ended`、`sampler.state`。
- GDB 占控制权时观察者仍可加入（GDB 用 TCP 3333）。

可用脚本：`node scripts/api-stream.mjs http://192.168.4.1 <source>` 看订阅；页面用浏览器开多标签。

## 3. B 组：真实网页 429/防连点（低风险）

需要：仅 ESP32 + 自建 AP。

- 真实网页自然触发 `429 request_cache_full`：记录页面文案（约 60 秒提示）、按钮是否 `actionBusy` 禁用、不会因连点刷满 8 槽。
- 等约 60 秒或断开重连清窗口后，确认恢复。
- 记录真实响应原文（`X-MagicLink-Replayed`、409/429 区分）和按钮状态。

## 4. C 组：OTA 与维护窗口（高风险）

需要：ESP32 在线 + 用户明确同意 + 设备旁有人 + USB 重烧兜底。镜像可直接用 `build\magiclink.bin`（已构建，SHA256 见 `build\local-checks\reverify-2026-12-21.txt`）。

执行：
```powershell
node scripts/board-ota.mjs http://192.168.4.1 normal build/magiclink.bin
```

验证：收到 `maintenance.state active:true`，维护期间 RTT 轮询/内存采样暂停、UART 仍然接收，结束后 `active:false`；失败/校验失败回滚、重启后按 `/status` 的 `maintenance` 和 OTA 状态判断；升级复位可能断线，重连后以 `/status` 为准。

## 5. D 组：F407 目标烧录 ELF（高风险）

需要：STM32F407 + SWD 接线 + 安全测试 ELF + 原程序备份/恢复方案 + 用户同意覆盖目标。当前仓库没有现成 F407 测试 ELF（只有网页单测的 dwarf 夹具），需提供或编译。

执行（脚本期待 `build/target-validation/test.elf`）：
```powershell
node scripts/board-flash.mjs http://192.168.4.1 build/target-validation/test.elf
```

脚本约定：测试 ELF 只有 1 个段，地址 `0x08000000`，数据 ≤16 KiB；烧录后读 RAM 至少确认数据初始化和运行。验证 `job.progress`、`target_epoch` 递增、`target_execution`（烧录后需显式 resume 才 running）、失败不自动运行、断线停止烧录且不能续烧。

## 6. E 组：网络

- 默认只测自建 AP（`MagicLink-设备ID`/密码 `magiclink`/`192.168.4.1`）：上下电后能连、页面可开、`/status` 正常；**不需要真实路由器**。
- 仅当用户明确“本版要 ESP32 连现有 Wi-Fi”时，才做 STA/AP+STA（用 `scripts/board-network.mjs`，需路由器 SSID/密码和现场网络）。

## 7. F 组：UART/RTT/内存采样/GDB

需要：F407 + 接线（F407 TX→ESP32 RX）+ 确认电平/波特率 + 目标测试固件 + RTT 控制块/变量符号。

- UART：`node scripts/api-stream.mjs http://192.168.4.1 uart/0/rx --seconds 10`（确认无乱码丢帧）。
- RTT：`node scripts/api-stream.mjs ... rtt/up/0 --rtt-search 0x20000000:131072` 或 `--rtt-fixed`。
- 内存采样：`--address 0x20000000 --period 10000 --type u32`，看失效重建与旧地址不自动启用。
- GDB：TCP 3333 连接、断点/暂停/继续、显式 `detach` 与网页断开两条路径。
- `scripts/board-smoke.mjs` 里也含只读 RAM 读取和 RTT 基础检查（需目标在线）。

## 8. P1 可靠性（最后）

长稳/吞吐、约 30 秒异常断线、反复重连、升级失败回退、物理断电恢复；最终把每组命令、原始 HTTP/WS 响应、截图、日志填进 `acceptance-abc-checklist-2026-12-21.md` 对应项。

## 9. 禁止/注意

- 同一块 ESP32 同时只能一个控制会话/GDB/烧录；与队友错开。
- 未获同意不点“复位运行/开始烧录/OTA 上传并更新/网络保存并应用/UART/RTT 配置/创建采样/GDB”。
- 模拟证据（`build/ui-validation` 之外的 mock、Playwright）不能当本真机证据。
- 连接目标后是 `connected + halted`，调 `POST /target/resume` 后才 `running`。
