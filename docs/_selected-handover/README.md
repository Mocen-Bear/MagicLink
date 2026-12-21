# MagicLink 工程交接包（2026-12-20）

> 给前辈／后续维护者的工程交付。  
> 本包汇总最新源码、固件、验证与真机验收证据，以及下一阶段要做的专项验收。  
> 状态截止：**2026-12-19 12:52:03（Asia/Shanghai）的最后一份只读报告**；整理时间 2026-12-20。

## 0. 先看结论

- **最新源码**：`master` = `4bd1522f0f14af90a9b837c274d1d41a2ec954fb`，工作树干净。
- **最新固件**：由该提交构建的 `magiclink.bin`（app version `4bd1522`，ESP-IDF v6.1），已真实烧录到用户的 ESP32-S3 并启动成功。
- **已通过**：软件侧主机回归、前端检查／单测、模拟浏览器回归；真机侧的**基础链路**已验收：网页控制会话、ESP32 通过 SWD 找到并附着 STM32F407、观察目标 in running／halted、暂停／继续、断开目标、断开控制会话。
- **结论边界**：基础链路通过 ≠ 全部功能通过。多人只读观察者、自然 429、维护窗口／真实 OTA、故障恢复、GDB／烧录／UART／RTT／采样／网络写入等专项，仍待后续真机验收。详见第 4、7 节和 `04-next-steps/`。
- 给零基础读者的讲解材料是另一份交付（`MagicLink-技术路线长卷`），不是本工程交接包。

## 1. 30 秒上手

1. 读本文件第 0、4、7 节，知道最新状态和未验证边界。
2. 要读代码或交接仓库：解压 `01-code/MagicLink-4bd1522-source.zip`，或按第 5 节从 `MagicLink-4bd1522.bundle` 克隆；`COMMITS.txt` 是提交清单，`.patch` 是相对基线的累计差异。
3. 要核对固件：直接看 `02-firmware/` 和 `03-evidence/reports/烧录记录-COM8-2026-12-19.md`。**不需要**为了理解进度重新烧录。
4. 要接手下一步：看 `04-next-steps/专项真机验收计划-2026-12-19.md`。里面的 A–F 是有顺序和风险边界的待执行计划，不是已通过结果。
5. 核对完整性：用任意 SHA-256 工具对照顶层 `SHA256SUMS.txt`；清单覆盖包内除自身外的全部文件，路径为相对路径。

## 2. 这个包是什么、不是什么

**是**：

- 可直接继续开发的源码快照与 Git bundle；
- 已烧录、已做过基础真机验收的新固件及配套构建文件；
- 分层的验证记录：主机测试、前端检查、浏览器模拟、交叉编译日志、烧录日志、真机只读报告；
- 下一阶段专项验收计划、工具和严格标注为 **mock 非真机** 的模拟证据。

**不是**：

- 不是“全功能全部真机通过”的验收证明；
- 不是把旧文档里的过时句子当最新结论。此前有些交付写于烧录／验收前，例如 `BUILD-AND-FLASH.md` 里“还没有烧到真实 ESP32 上验证”是 2026-12-19 11:56 构建时的状态；12:17 已实际烧录。**本包 README 为最新口径**；历史文档保留是为了追溯，不作为当前边界。
- 不是让第一次上手的人直接在真机上点烧录／OTA／复位／改网络的教程。

## 3. 交付物结构

| 路径 | 内容 |
|---|---|
| `README.md`、`SHA256SUMS.txt` | 本说明；全包 SHA-256 清单 |
| `01-code/MagicLink-4bd1522-source.zip` | 提交 `4bd1522` 的干净源码快照（585 个文件，已排除 `.git`、`build`、`node_modules`、`.svelte-kit` 等产物；解压根目录 `MagicLink-4bd1522/`） |
| `01-code/MagicLink-4bd1522.bundle` | 完整 Git 历史（从导入基线 `9b61fed` 到 `4bd1522`），含 `master`，可直接 `git clone` |
| `01-code/MagicLink-9b61fed-to-4bd1522.patch` | 基线到最新提交的累计 binary-safe diff，供审阅和对照；不是唯一恢复手段 |
| `01-code/COMMITS.txt` | 五个提交的完整哈希、日期、标题 |
| `02-firmware/` | 最新固件镜像、烧录参数及 ESP-IDF 构建日志 |
| `03-evidence/logs/` | 主机回归、前端检查、模拟浏览器回归、烧录与启动日志 |
| `03-evidence/reports/` | 各阶段验证／交付／烧录说明 |
| `03-evidence/real-device-reports/` | 真机只读报告：15 份原始报告（json＋txt）、时间线、校验清单、第二轮新固件首测回执 |
| `04-next-steps/` | 专项真机验收计划、A 组多观察者工具、mock 模拟证据（目录名已写明 `NOT-REAL`） |

## 4. 验证状态总表（证据分层）

| 层级 | 结果 | 原始证据 |
|---|---|---|
| 主机回归（Python 脚本调用生产 C 源码片段 + 主机 GCC + mock） | **7/7 脚本通过**；覆盖角色准入／观察者生命周期／写操作包装／RTT 状态机／启动确认与回滚 5 个场景／维护准入、排空、独占烧录与断开／OTA worker 15 个成功或故障场景等。`host_tests_failed=0` | `03-evidence/logs/host-tests.log` |
| 前端单元测试（Vitest） | **23/23 通过，9 个测试文件** | `03-evidence/logs/frontend-checks.log`、`reports/目标操作防连点-软件验证-2026-12-19.md` |
| Svelte 检查／静态检查 | **0 errors，0 warnings** | 同上 |
| 前端生产构建 | 成功；生成新的内嵌头文件 | 同上 |
| 浏览器自动回归（Chrome + Playwright + 模拟设备，非真机） | **13/13 通过**；另一次模拟 429 单飞验证通过 | `03-evidence/logs/browser-e2e-playwright.log`、`browser-mock-regression.log` |
| ESP-IDF v6.1 交叉编译（ESP32-S3） | **成功**，产出可烧录镜像；镜像校验通过 | `02-firmware/idf-build.log`、`idf-build.stderr.log`（构建日志保留在此目录） |
| 真机烧录 ESP32-S3 | **成功**：仅向 app 分区 `0x10000` 写入 `magiclink.bin`，esptool 哈希校验通过并自动复位 | `03-evidence/logs/esptool-write-flash.log`、`esp32-boot-log-after-flash.txt`、`reports/烧录记录-COM8-2026-12-19.md` |
| 真机启动 | 串口启动日志显示 `App version: 4bd1522`，AP `MagicLink-F7840C` 启动，HTTP/WS 80 与 GDB TCP 3333 在监听 | `03-evidence/logs/esp32-boot-log-after-flash.txt` |
| **真机基础链路验收** | **通过**（旧固件 2 份报告作历史对照；新固件 13 份只读报告覆盖状态变化，最终 12:52:03 干净断开） | `03-evidence/real-device-reports/` |

> 说明：主机回归是“抽取生产 C 源码片段在主机编译 + mock”，不是 ESP-IDF 目标编译或真实外设测试。前端与浏览器测试也不是真机上的结论；真机结论仅来自下表的只读报告与实机操作过程。

### 真机验收时间线（新固件 4bd1522，2026-12-19）

| 时间 | 观察 |
|---|---|
| 12:26:47 | controller=websocket，target_state=connected，target_execution=running，epoch=3 |
| 12:27:01 | controller=websocket，connected，**halted**，epoch=3（连接目标后先暂停，符合当前固件设计） |
| 12:27:16 | controller=websocket，connected，running，epoch=3（“继续”后恢复） |
| 12:27:31 | controller=disconnected，target_state=disconnected，epoch=4 |
| 12:44:25 | controller=websocket，connected，halted，epoch=5 |
| 12:44:49 | controller=none，target_state=connected，target_execution=unknown，epoch=5（浏览器会话断开，但目标仍附着） |
| 12:46:35 | controller=none，目标仍 connected，epoch=5 |
| 12:47:53 | controller=websocket，connected，running，epoch=5 |
| 12:50:12 | controller=websocket，connected，halted，epoch=7（epoch 5→7，不能仅凭报告断定原因） |
| 12:50:56 | controller=websocket，connected，halted，epoch=7 |
| 12:51:10 | controller=websocket，connected，running，epoch=7 |
| 12:51:33 | controller=disconnected，target_state=disconnected，epoch=8 |
| 12:52:03 | controller=none，target_state=disconnected，target_execution=disconnected，epoch=8（最终干净状态） |

**读数解释**：

- 旧固件（`1010803-dirty`）的两份报告是 `00-20-02`、`00-22-15`；新固件报告从 `12-26-47` 起共 13 份。验收记录目录里**不要**把旧固件报告算成新固件验收。
- `target_attach` 会调用 `target_halt_request`／`target_halt_poll`，所以新固件“连接目标”后是 `connected + halted`；点“继续”后才变为 `running`。旧说明中“连接后直接 running”的推断已被源码和真机推翻。
- 断开网页会话不会自动断开目标：`target_state` 可仍为 `connected`，控制者为空时 `target_execution` 保守显示 `unknown`。要“收尾”必须先在目标控制里断开目标，再断开网页会话。
- 只读报告只能证明这些时间点的状态，**不能**证明每一次按钮点击、失败原文或 429 都有专门记录；相关边界按“未充分验证”处理。

## 5. 源码、提交和复现

### 提交链（master）

```
9b61fed29806c47bdd7f7025827bf4dfc78cbdc4  baseline: handoff-package-2026-12-17 source as delivered
f98a7db958a54f03bcb77980e6402d9be35d43a8  fix: make host checks reproducible and align status docs
735aef22893ec9b017ff6eb85c1ba358714deac2  feat: add read-only observers and trusted target status
303f8b04eecf6a80eb947a25b87ca4c07119e71e  fix: prevent duplicate target actions from flooding dedup cache
4bd1522f0f14af90a9b837c274d1d41a2ec954fb  test: cover target action single-flight and observer fallback
```

- `9b61fed` 是把交接包源码原样导入本地 Git 的基线；它和后续提交组成可回退、可审计的新历史，不等同于更早期上游工作区的原始历史。工作区原本缺少的提交对象没有被伪造。
- `9b61fed..4bd1522`：**25 个文件变更，+1272／−423 行**（其中 `svelteesp32.h` 是构建产物变更）。
- `4bd1522` 包含 `303f8b0` 的页面修补、这次防连点回归测试，以及新增 `observer_lifecycle_test.py` 等。`4bd1522` 与 `303f8b0` 的产品行为一致；`4bd1522` 是最终交付点。

### 从 bundle 取源码（推荐，带历史）

```powershell
git clone .\MagicLink-4bd1522.bundle MagicLink-4bd1522
cd .\MagicLink-4bd1522
git log --oneline
git status --short --branch
```

bundle 含完整历史和 master；`git bundle verify` 应报 bundle 正常。若只用 zip：解压 `MagicLink-4bd1522-source.zip` 得到 `MagicLink-4bd1522/`；它不包含 `.git` 和构建产物。

### 原验证环境（供复跑时对照）

- Windows；GCC 16.2.0 MinGW-w64；Python 3.9.5；Node v24.22.3；Chrome + Playwright。
- ESP-IDF v6.1 原机路径：`D:\Espressif\esp-idf-v6.1`；工具：`D:\Espressif\tools`；IDF Python：`D:\Espressif\tools\python_env\idf6.1_py3.12_env`。项目构建入口：`work\MagicLink\scripts\build.ps1`（参数 `-IdfPath`、`-ToolsPath`、`-PythonEnvPath`）。换机需改成本机路径。
- **可复现性提醒**：`components/magiclink_web/svelteesp32.h` 内嵌的 Vite/SvelteKit 哈希 chunk 名会随重建变化，重建后的头文件不能保证逐字节相同；原验证已恢复为提交内产物。不要因此误判源码损坏；审阅其他源码变更前，先 `git restore` 该生成文件或单独处理它。

### 4bd1522 相对基线的主要变化

1. **多只读观察者**：1 个控制者 + 最多 3 个只读观察者（第 5 个会被拒绝）；观察者可看状态和数据，但不能执行目标写操作、烧录、OTA、改网络或改配置；控制者离开不会让观察者自动转正，要重新申请。该能力已通过主机／模拟回归，真机多观察者专项还在 A 组待验收。
2. **可信目标运行态 `target_execution`**：`running` / `halted` / `unknown` / `disconnected`（以实际接口为准；旧固件无此字段）。只有当前是 WebSocket 控制者、目标确实连通、且不处于维护／烧录等可能改变目标的状态时才报告 running／halted；其余保守 unknown。
3. **维护窗口事件**：OTA 开始和结束会广播 `maintenance.state` 事件，维护期间 RTT 轮询、内存采样暂停，UART 接收照常；维护结束再恢复。通知机制已在软件回归覆盖，真实 OTA 维护与失败恢复仍未真机验收。
4. **前端目标操作单飞与 429 说明**：目标按钮操作进行时五个按钮禁用，成功后引导看状态；同一操作只发一次请求。`429 request_cache_full`（设备为本连接保留 8 个去重槽、60 秒窗口，满了拒绝新请求且不执行）被翻译成“短时间操作太频繁……请等待约 60 秒，再只点一次按钮”。该体验只在模拟环境验证过；**自然 429 在新固件的真机表现未专门实测**。
5. **补测试和文档**：新增观察者生命周期／target_execution 门控、单飞与回退回归、README/API 更新；修正页面状态文案与 64 位内存值十六进制显示等问题。
6. **固件内嵌网页资源**：`svelteesp32.h` 由新 `web/dist` 重新生成，然后 ESP-IDF 构建。

## 6. 固件说明（02-firmware）

| 文件 | 用途／偏移（完整烧录时） | SHA-256 |
|---|---|---|
| `magiclink.bin` | ESP32-S3 app，1,331,680 bytes；应用分区 4 MiB，余 2,715,168 bytes（约 68% 空闲）；烧录偏移 `0x10000` | `98c5950cc267d00ec4839a0f0368691220c2ffb0ce5ce35403a176e28fbbe938` |
| `bootloader.bin` | ESP32-S3 bootloader；`0x0` | `6a1fb57a20068b9abb46ce3f1d29c2360f24aae009b950748c22d5e0029698db` |
| `partition-table.bin` | 分区表；`0x8000` | `7807405f97717360773b5273ead08560447d5f6aab0a20a712b5b42b2949033b` |
| `ota_data_initial.bin` | 初始 OTA 数据；`0x810000` | `7d2c7ac4888bfd75cd5f56e8d61f69595121183afc81556c876732fd3782c62f` |
| `flasher_args.json` | ESP-IDF 生成的烧录参数（不烧录） | 见顶层清单 |
| `idf-build.log`、`idf-build.stderr.log` | 本次 ESP-IDF v6.1 构建原始输出（退出码 0；stderr 有上游 CMake 警告，无编译错误） | 见顶层清单 |

**本次实际写入**：仅将 `magiclink.bin` 写到 ESP32-S3 的 `ota_0` 所在 `0x10000`，没有整片擦除，没有写 bootloader、分区表、OTA 初始数据或 NVS。烧录成功、哈希校验通过、设备复位并启动；设备 AP 为 `MagicLink-F7840C`，IP `http://192.168.4.1`（ESP32-S3 rev v0.2，MAC `90:70:69:f7:84:0c`，设备 ID `F7840C`）。具体命令、COM8 日志见 `03-evidence/logs/` 与 `reports/烧录记录-COM8-2026-12-19.md`。

> `bootloader.bin`、`partition-table.bin`、`ota_data_initial.bin` 是同次构建的配套文件，已随包保留以便需要时完整恢复；本次验收证据只证明 app-only 升级路径。任何整片／完整重写前请先读原构建记录并确认旧固件回退路径。原始手头旧固件仍在最初的前辈交付包 `handoff-package-2026-12-17` 中。固件旧说明 `BUILD-AND-FLASH.md`（在原始 deliverables 目录）写于烧录前，其中“未烧录”已过时。

## 7. 明确尚未真机验收／不能据此下结论的部分

- **A 组、B 组等专项**：多只读观察者并发、第五个拒绝、观察者写操作被拒；目标按钮防连点、真实自然 429 与约 60 秒恢复——真实网页端到端仍待做。注意：A 组工具只在本地模拟环境（mock）通过过，`04-next-steps/mock-evidence-NOT-REAL/` 只是模拟证据，不是真机通过。工作区 `work/special-acceptance/mock-evidence` 的 JSON 写着 `base_url` 为本地／模拟地址，不可作为真机证据提交。
- **C 组**：真实 OTA 上传／升级／维护窗口（RTT、采样暂停与恢复）、失败回滚与重启重连。设备真实 OTA 是高风险操作，计划中列为待评估。
- **D 组**：通过 MagicLink 给 STM32 目标烧录 ELF（目标烧录）及其失败恢复，高风险，尚未执行。
- **E 组**：网络 AP／STA 设置、切换热点／联网等，高风险，未执行；本次只读报告显示 STA 未启用，设备仍在原 AP。
- **F 组**：真实 UART 配置／数据、RTT 抽取、内存／变量采样、GDB 使用与断开清理等专项组合。
- 真实硬件的长时间稳定性、吞吐、反复断线重连、旧固件到新固件回退、断电恢复等，未专门测试。
- 页面第一版／修补的模拟验证发生在旧固件报告之后、新固件只读报告之前；最终提交 `4bd1522` 的说明已写清模拟与真机的层级。**浏览器模拟结果不能替代真机测试。**

具体测试目的、前置条件、安全红线和数据解释见 `04-next-steps/专项真机验收计划-2026-12-19.md`；若后续继续做真机测试，应先取得用户同意并确认设备旁有人，不能擅自复位、烧录、OTA、改网络、改 UART/RTT、启动 GDB 或采样。

## 8. 真机证据索引与读法

- `03-evidence/real-device-reports/第二轮新固件-首测回执-2026-12-19.md`：最权威的真机验收汇总与边界（2026-12-19 12:58 更新）。先读它。
- `03-evidence/real-device-reports/验收记录/`：
  - 15 份原始报告的时间后缀：旧固件 `00-20-02`、`00-22-15`；新固件 `12-26-47`、`12-27-01`、`12-27-16`、`12-27-31`、`12-44-25`、`12-44-49`、`12-46-35`、`12-47-53`、`12-50-12`、`12-50-56`、`12-51-10`、`12-51-33`、`12-52-03`。
  - `00-报告时间线.txt`：各时点摘要；原始 `.json`/`.txt` 同名成对。
  - `SHA256SUMS-全部15份证据.txt`：与原始 15 份报告（含旧 2）的校验对应；仅包含 15 份原始证据，不包含后加的时间线／回执／本包新写的说明（这些由顶层 `SHA256SUMS.txt` 覆盖）。
  - 未复制 `最新.json/txt`：它们只是 `12-52-03` 的重复副本，避免计数混淆。
- `03-evidence/reports/`：保留第一版验证、防连点验证、烧录记录、全流程和说明的原始文本；其中“未烧录／未上板／仅软件”等句子按对应文档日期理解，最新边界以本 README 和第 8 节首份回执为准。
- `03-evidence/logs/`：原始主机回归、前端、浏览器模拟、烧录、启动日志。`frontend-checks.log` 是 2026-12-18 首次 `735aef2` 阶段；`目标操作防连点-软件验证-2026-12-19.md` 记录了 2026-12-19 修补后的复跑数字（23/9、0/0、13/13）。

## 9. 后续建议（给接手者）

1. **先复核本包**：验证 `SHA256SUMS.txt`；用 bundle log 对照提交；读回执与原始 15 份报告。确认当前边界：基础验收过，专项未过。
2. **优先做低风险专项**：先执行 A 组多观察者／只读权限，再做 B 组真实交互 429。A 组运行脚本前确认目标基线 `disconnected`（脚本仅在 disconnected 基线才会做一次观察者暂停请求的 409 权限拒绝测试；不会连接目标、烧录、OTA、改网络、改 UART/RTT、采样或 GDB；详见脚本头注释）；即使脚本 PASS，也只能证明它的自动断言通过，界面颜色等仍需人工看。
3. **中高风险专项**（C–F）逐项做方案、评估回退、在用户确认后再执行；OTA／目标烧录／改网络可能导致不可用，不能当普通自动测试直接跑。
4. 真机结果继续保存为时间戳报告并更新最终回执；不要用 mock 或先前固件结果填充未做项。

## 10. 包完整性

- 顶层 `SHA256SUMS.txt` 覆盖本目录内除它自身外所有文件（UTF-8，格式为 `<sha256>  <相对路径>`）；`MagicLink-handover-2026-12-20.zip` 解压后应得到同名根目录。
- 如需重算单个文件：`Get-FileHash .\02-firmware\magiclink.bin -Algorithm SHA256`（PowerShell），与清单比对。
- 本包由 `deliverables\MagicLink-handover-2026-12-20\` 目录压缩生成；若修改包内任何文件，请同步更新 `SHA256SUMS.txt` 并重新打包。

---

MagicLink 第一版工程交接 · 整理日期 2026-12-20 · 交接对象：前辈／后续维护者
