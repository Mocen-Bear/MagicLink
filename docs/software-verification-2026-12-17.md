# 软件回归记录（2026-12-17）

本记录只覆盖**主机上的纯软件检查**：网页单元测试、类型检查、生产构建，以及服务层、调试适配层和 OTA 组件的 C/Python 主机测试。它不是硬件验收记录，不表示 SWD 时序、STM32 烧录、RTT/UART 实收、Wi-Fi OTA 或浏览器端到端流程已重新验证。

## 起点与环境

- 以交接包的源码建立工作副本；最初的干净快照为 `9b61fed`（仅包含交接源码和从完整工程包补回的两个 DWARF 夹具）。
- 交接包的 `source/` 未包含 `web/node_modules`、`managed_components`。本次从原完整工程包 `extracted/magiclink/magiclink/` 复用对应目录；二者都属于构建依赖且已被 `.gitignore` 忽略，不进入提交。
- 主机：Windows；GCC 16.2.0（MinGW-w64）；Python 3.9.5；Node v24.22.3。
- 完整工程包解压目录只作为依赖来源，未修改其中文件。

## 检查结果

| 检查 | 结果 |
| --- | --- |
| 网页单元测试（Vitest） | 9 个文件、23 个测试全部通过 |
| Svelte/TypeScript 检查（`svelte-check`） | 0 errors、0 warnings |
| 生产构建（Vite + svelteesp32） | 通过；重新生成 `components/magiclink_web/svelteesp32.h` |
| C 主机测试：`protocol_test`、`dedup_test`、`raw_journal_test` | 编译并运行成功（退出码 0；后两者打印对应 tests passed） |
| 调试适配层 C 测试：`rtt_validation`、`rtt_poll`、`rtt_backend` | `run_tests.ps1` 三项编译、运行成功（退出码 0） |
| RTT/主动断开策略：`detach_policy_test.py` | `F407 detach policy test passed` |
| 服务层：`exclusive_hello_test.py` | `Exclusive hello: first owner, busy, release/reacquire, GDB, flash and version validation passed` |
| 服务层：`mutation_wrapper_test.py` | `production mutation wrapper tests passed` |
| 服务层：`rtt_lifecycle_test.py` | `production RTT lifecycle tests passed` |
| OTA 组件：`boot_test.py` | `Boot verification: 5 confirmation/rollback scenarios passed` |
| OTA 组件：`maintenance_test.py` | `Maintenance admission, drain, exclusive flash and disconnect tests passed` |
| OTA 组件：`worker_test.py` | `OTA worker: 15 success/fault scenarios passed` |

## 本次修复与整理

1. **交接包测试不能直接编译**
   - `components/magiclink_services/tests/exclusive_hello_test.py` 缺少生产 `hello()` 新调用的 `broadcast_control_changed()` 桩，`-Werror` 下隐式声明导致编译失败。已增加与生产签名一致的测试桩。
   - `mutation_wrapper_test.py`、`rtt_lifecycle_test.py` 写死 `cc`；本机只有 `gcc`。现在按 `CC` 环境变量、`cc`、`gcc`、最终的 `cc` 的顺序选择；`boot_test.py` 等也已在本次环境通过。
   - 从完整工程包补回 `web/test/fixtures/dwarf4.elf`、`dwarf5.elf` 两个测试夹具（交接包的源码压缩时漏了它们）。
2. **硬件/测试文档与当前源码对齐**（只改文档和测试，不改固件业务逻辑）
   - README 更正网页测试数量说法，补充主机检查对 `node_modules` / `managed_components` 的依赖、编译器选择及逐条测试命令。
   - README 的硬件现状从单个 factory 分区更新为两个 4 MiB OTA 分区（`ota_0` / `ota_1`）加 `otadata`；SWD 说明更新为 `sdkconfig.defaults` 当前启用的实验性 GPIO12/11 配置，并提醒换板先复核。
   - README 资源上限处补充：多观察者**尚未实现**，当前是单一独占 WebSocket 会话，已有控制者（含 GDB）时新连接返回 `connection_busy`。
3. **网页显示更准确**
   - `web/src/memory.ts` 新增 `scalarHex()`，用原始字节反转显示小端位模式；替代 `value >>> 0`，避免 32 位位运算把带符号整数、浮点或更宽类型显示成错误/截断的十六进制。新增对应测试。
   - 读内存结果、变量页说明改用“原始位模式”措辞。`target_state=connected` 只表示目标已连接并被调试器附加，状态页和烧录后的提示不再声称“已运行”；内部原有状态枚举保持不变，避免扩大改动面。
   - 已重新运行生产构建，`components/magiclink_web/svelteesp32.h` 随之更新。

## 复现方式

以下命令在 `work/MagicLink` 下执行。先准备两个被忽略的依赖目录：安装 `web/node_modules`，并提供 `managed_components`（例如 ESP-IDF 获取组件，或临时使用完整工程包中的依赖目录）。

```powershell
# 网页单元测试与静态检查
Set-Location web
node node_modules/vitest/vitest.mjs run
node node_modules/@sveltejs/kit/svelte-kit.js sync
node node_modules/svelte-check/bin/svelte-check --tsconfig ./tsconfig.json --output human
node node_modules/vite/bin/vite.js build
node node_modules/svelteesp32/bin/index.js -e espidf -s dist -o ../components/magiclink_web/svelteesp32.h --etag=always
Set-Location ..

# C 主机测试
gcc -std=c11 -Wall -Wextra -Werror -I components/magiclink_services/include components/magiclink_services/tests/protocol_test.c -o build/protocol_test.exe
.\build\protocol_test.exe
gcc -std=c11 -Wall -Wextra -Werror -I components/magiclink_services/include components/magiclink_services/magiclink_dedup.c components/magiclink_services/tests/dedup_test.c -o build/dedup_test.exe
.\build\dedup_test.exe
gcc -std=c11 -Wall -Wextra -Werror -I components/magiclink_services/include components/magiclink_services/tests/raw_journal_test.c -o build/raw_journal_test.exe
.\build\raw_journal_test.exe
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\components\magiclink_debug\tests\run_tests.ps1

# Python 主机测试（会临时调用本机编译器）
python components/magiclink_debug/tests/detach_policy_test.py
python components/magiclink_services/tests/exclusive_hello_test.py
python components/magiclink_services/tests/mutation_wrapper_test.py
python components/magiclink_services/tests/rtt_lifecycle_test.py
python components/magiclink_ota/tests/boot_test.py
python components/magiclink_ota/tests/maintenance_test.py
python components/magiclink_ota/tests/worker_test.py
```

若 `node` 不在 PATH，可使用本机 Node 的完整路径；本次环境使用了随 DSH 提供的 Node 可执行文件。若 PowerShell 禁止执行本地脚本，可像上面一样用 `powershell.exe -NoProfile -ExecutionPolicy Bypass -File ...` 仅对本次进程绕过，不修改系统策略。

## 未验证/未完成

- 本机没有可用的 ESP-IDF 构建环境，未重新编译 ESP32-S3 应用或 bootloader，未烧写任何设备。重新生成的 `svelteesp32.h` 只是网页资产的源码产物，仍需在有 ESP-IDF 的机器上随固件重新编译后才能进入设备。
- 未执行真实硬件的 SWD、STM32 烧录/GDB、RTT/UART、Wi-Fi OTA、掉电回滚或长时间稳定性测试；`docs/verification-2026-12-16.md` 等交接记录是此前验证，不是本次回归结果。
- 未运行浏览器 Playwright 端到端测试，也未进行人工逐页视觉验收；本次只覆盖单元测试、静态检查、构建与主机逻辑测试。
- 多观察者模式、`docs/handoff-2026-12-17.md` 与源码中列出的其他“未完成/未验证”项仍保持原状，本次没有声称或实现它们。
