Connection state note: after a target connect, the target is reported as `connected + halted` because `cortexm_attach()` halts the CPU. To run the code, call POST /target/resume (the web UI 'Resume' button); only then does `target_execution` report `running`. Do not assume 'connected' means 'running'.

# MagicLink

基于 ESP32-S3 的远程多功能调试器。通过 Wi-Fi 将目标设备的烧录、GDB 调试、日志和实时数据观测提供给浏览器及命令行工具，首个适配目标为 STM32F407。

> 当前处于初版实现阶段。已有 ESP-IDF 应用、AP / STA 配网、HTTP / WebSocket 服务及 Svelte 网页。默认配置及启用 BMP 的整机配置已通过 ESP-IDF 6.1 编译和链接，网页单元测试及后端/服务层主机测试通过，已完成首轮 ESP32 启动、双核归属和网络 API 上板验证，F407 连接、RAM 读取、双通道 RTT、保活和重复断开通过（见 [验证记录](docs/board-validation-2026-11-15.md)）。新增 `job.progress`、`target.state`、`control.changed` 事件、[API 使用说明](docs/api.md) 及订阅 / 烧录脚本已在真实设备上验证（见 [端到端验证](docs/verification-2026-12-16.md)）。2026-12-18 第一版补上只读观察者、`maintenance.state` 事件及经硬件调试状态查询的运行态字段，见 [第一版交付说明](docs/first-version-2026-12-18.md)；这批新增项只完成主机回归、Svelte 检查与生产前端构建，尚未上板实测。下文需求和验收项不代表所有功能已经验证可用；上一轮纯软件可复现检查见 [软件回归记录](docs/software-verification-2026-12-17.md)。

当前实现边界：网页已实现 ELF 加载段和 DWARF 4 / 5 固定地址变量解析、JustFloat / CSV、本地缓冲和导出；固件已有控制连接、UART / RTT 透传、内存采样、流式烧录及请求去重。第一版起网页和固件区分控制者与只读观察者：多名观察者可查看状态并订阅已经配置的数据，但不能修改设备、烧录或升级。`/status` 与 `target.state` 的 `target_execution` 只在 WebSocket 控制者持有后端、目标已连接且没有烧录或维护时查询硬件暂停状态，返回 `running` / `halted`，其余情况为 `unknown`；状态 `connected` 本身不再被网页当作“正在运行”。F407 主动目标断开复用 BMP 清理逻辑并保留运行/暂停状态。RTT 复用上游 `poll_rtt`，不为采集暂停/继续目标。BMP 后端需显式启用并配置引脚，未启用时明确报不可用。已完成 F407 的 HTTP 流式烧录及真实 Cortex-Debug 适配器联调，详见 [目标烧录及调试验证](docs/target-flash-cortex-debug-2026-11-15.md)；完整图形界面验收及长时间稳定性仍未完成。当前 DWARF 不支持位置列表、位域、压缩调试节或 DWARF64，遇到这些情况明确提示。

BMP 整机编译检查使用临时配置和假设引脚，仅用于检查实际驱动链接，该假设引脚配置未烧录硬件；后续单独使用用户确认的 GPIO12/11 配置上板，不能把检查配置当作接线建议。已在 ELF 中核对 `stm32f4_probe`、`swdptap_init`、`gdb_net_task` 及内存 / Flash 适配入口，避免仅编译未链接的检查失真。当前网页 Flash 适配仅开放 BMP 识别的 F40x（part ID `0x413`）。

MagicLink 自身固件支持网页上传 OTA、双应用分区和启动失败回滚；升级期间与调试服务互斥。首次从 factory 布局迁移需 USB 更新分区表及 bootloader，参见 [OTA 使用与迁移](docs/ota.md)。已通过 USB 迁移、STA 接口 OTA、启动自检失败回滚及 Wi-Fi 配置保留验证，见 [OTA 上板记录](docs/ota-board-validation-2026-11-15.md)；网页按钮验收暂缓，AP/物理断电测试未执行。

## 双核任务分工

ESP32-S3 固定使用双核配置：CPU0 承担 HTTP / WebSocket、网页资源和数据服务任务；CPU1 承担 BMP / SWD、GDB 以及目标访问。网页控制、烧录、RTT 和内存采样通过容量为 4 的同步请求队列调用 CPU1 上的 BMP 执行任务，等待完成期间调用方缓冲保持有效。位于 CPU1 的调用直接执行，BMP 原有互斥锁继续串行化 GDB 与服务请求。完成信号量使用调用栈上的静态存储，不缓存目标数据。

GDB 监听和连接处理任务均固定 CPU1；HTTP 服务和 UART、RTT 调度、采样、烧录上传及保活任务固定 CPU0。RTT 的 SWD 读取实际在 CPU1 执行，数据发送回到 CPU0。Wi-Fi / lwIP 等 ESP-IDF 系统任务沿用框架配置；绑核不表示独占核心。单核构建明确拒绝。调度延迟和吞吐仍需硬件验证。

当前板卡已接入 Magician，网页地址为 **http://192.168.2.139**，GDB 地址为 **192.168.2.139:3333**；AP 仍可使用。地址由 DHCP 分配，后续可能变化。VS Code 可选择 `.vscode/launch.json` 中的 MagicLink 配置并输入目标 ELF；Attach 不烧录，Flash and Debug 会烧录。已验证配置使用 Cortex-Debug 原生 BMP 模式。

## 首版需求

| 项目 | 已确定的范围 |
| --- | --- |
| 硬件平台 | 现成 ESP32-S3 开发板 |
| 目标芯片 | 先覆盖 STM32F407，面向后续通用化扩展 |
| 网络 | Wi-Fi AP 与 STA 同时工作 |
| 配网与保存 | 网页配网，NVS 保存 AP / STA 配置；AP 使用可在网页修改的固定初始密码 |
| 固件烧录 | 浏览器上传、命令行烧录、GDB `load` 三种入口 |
| 烧录输入格式 | 首版仅支持适配 STM32 的 ARM ELF32 小端可执行文件，不支持 BIN / HEX |
| 在线调试 | GDB，兼容 VS Code Cortex-Debug |
| 访问方式 | HTTP / WS，无网页或 API 认证；GDB 直接通过 TCP 连接，无临时开放步骤 |
| 日志 | RTT 与 UART 日志 |
| 波形 | RTT / UART 原样透传，客户端首版支持 JustFloat 和 CSV 解析及绘图 |
| 变量观测 | 目标运行中读取内存变量，同时支持地址 + 类型配置及上传 ELF 后按变量名选择 |
| 使用入口 | 浏览器页面、命令行 |
| 控制权 | 客户端控制连接直接占用，单控制者互斥，无租约或续租；另有最多 3 个只读观察者 |
| 软件参数保存 | 客户端当前会话保留，设备仅保留运行时配置 |
| 周期内存采样 | 每个目标一个共享采样器，由控制者配置，控制者和观察者都可订阅，首版仅开放可读取 RAM |
| 采样恢复 | 烧录或复位后不自动恢复旧地址采样，客户端确认固件匹配后重新创建 |

“远程”首版按 Wi-Fi 直连或局域网访问设计；跨互联网访问方案尚未确定。

## 使用场景

1. 将 MagicLink 连接到 F407 的调试接口及所需串口。
2. 电脑连接 MagicLink 热点，或通过 MagicLink 加入的局域网访问设备。
3. 浏览器完成网络配置、固件烧录、日志查看及波形观测。
4. GDB 或 VS Code Cortex-Debug 通过网络连接调试服务，执行断点、单步、继续、暂停及寄存器和内存查看。
5. 终端通过 GDB、现有 HTTP / WebSocket 工具或用户脚本访问设备，不安装专用 MagicLink 命令行客户端。

这些流程是首版验收方向，实际地址、端口及命令将在实现后补充。

## 调试与数据观测

### 烧录和 GDB

以 SWD 连接 STM32F407，由 MagicLink 在 ESP32-S3 上提供网络 GDB 服务。优先复用已经移植到 ESP32 的 BMP：当前集成 Farpatch 的 ESP32-S3 平台适配和其 Black Magic 核心，保留原有调试实现，只补 MagicLink 接口及必要的行为调整。具体来源和固定提交见 `third_party/README.md`，集成不等于已完成硬件验证。

- 支持连接、断开、目标识别、复位和固件烧录。
- 同时支持浏览器上传固件、命令行烧录及 GDB `load`；三种入口均纳入首版。
- 支持 GDB 的基本运行控制、断点、寄存器和内存访问。
- 兼容 Cortex-Debug 的外部 GDB Server 接入方式；实际兼容性需通过联调验证。
- 网页/API 的主动目标断开会清理断点、观察点及已保存的调试配置，保留当前运行/暂停状态，然后清理目标引用并更新代次；目标已断开时重复操作不重新访问硬件。烧录期间拒绝断开，传输或清理失败时保留引用并使旧观测配置失效。GDB 显式 `detach` 仍继续运行目标并关闭该控制连接，两种路径分别处理。
- 首版仅支持适配 STM32 的 ARM ELF32 小端可执行文件；BIN / HEX 留待后续有实际需求时扩展。
- 浏览器本地解析 ELF，按加载信息提取烧录地址和数据段，再将地址清单及原始字节上传到 ESP32；ESP32 校验目标 Flash 范围、段长度和重叠情况并执行烧录，不解析 ELF。
- 正确区分 RAM 运行地址和初始化数据的 Flash 加载地址，不将 BSS 或调试信息作为烧录内容；无法确定合法 Flash 加载地址时明确拒绝。
- 烧录不强制要求符号及 DWARF；按变量名观测需要文件中保留相应符号和调试信息。同一 ELF 可用于浏览器烧录、变量观测及电脑上的 GDB `load`。
- 仅擦除涉及的 Flash 扇区，不保留这些扇区内未被新固件覆盖的旧数据；写入后读回校验。
- 网页烧录成功后复位运行；GDB `load` 完成后保持暂停。
- 烧录失败不自动运行；客户端断线时完成当前已接收数据的安全写入后停止，不等待补传、不支持断点续烧。
- 网页仅提供“选择 ELF → 开始烧录 → 显示结果”，首版不提供额外烧录策略选项。先校验清单，再边传边烧，设备只使用小型有界缓冲，不在 RAM 或设备文件存储中暂存完整固件。
- 当前 F407 集成复用 BMP 的 1 KiB 写入单元：浏览器对齐并合并共享单元，空隙填 `0xFF`，不为大空洞生成上传数据；设备积满 4 KiB 或本段最后的整单元数据再写入，避免任意网络分块导致重复编程。清单摘要覆盖实际上传的对齐后字节，目标范围仍由设备校验。

### RTT / UART 日志与波形

RTT 与 UART 是独立的数据通道：RTT 通过调试接口访问目标 RAM 中的缓冲区；UART 通过目标串口收发字节。波形是对传输数据的解析和显示，不单独绑定某一种物理通道。

- RTT：读取目标固件输出的日志和波形数据，需要目标固件提供 RTT 控制块及缓冲区。
- UART：接收串口日志和波形数据；波特率等参数需要可配置。
- 浏览器提供日志及实时曲线入口，开放 API 供外部工具访问原始数据。
- ESP32 原样透传 RTT / UART 字节，不解析或转换目标侧波形协议。
- 每个通道只用于数据或日志，不在同一通道混传；不同通道可同时传输数据和日志。
- 客户端数据通道首版支持 JustFloat 和 CSV，可选择解析器并保留后续扩展能力；日志通道由客户端进行文本解码。
- 客户端解析器需要处理跨网络分块的帧或文本行，网络分块不等于目标数据帧边界。
- JustFloat 由用户设置每帧数值个数，每个数值对应一条曲线。
- CSV 每行一组采样，逗号分隔、无表头，每列对应一条曲线，兼容 LF / CRLF。
- 横轴默认使用采样序号，可填写采样频率换算为相对时间；该时间不作为目标真实时间戳。
- 支持暂停显示、清空、曲线显隐；客户端数据缓冲以每个数据通道 1 kHz、最近 10 分钟为容量目标，即 600,000 组采样，每组包含该通道所有数值字段。暂停显示不等于停止设备采集。
- 数据通道导出解析后的 CSV，日志通道导出文本；协议、列名及曲线配置由浏览器保存。
- 日志每通道保留最近 1 MiB 文本，超限淘汰最旧内容，支持导出当前缓冲。按 UTF-8 编码字节数计算容量，淘汰时不保留半个字符。
- 曲线和 CSV 导出以最近 10 分钟的保留数据为依据，超过容量淘汰最旧数据；绘图允许降采样以控制渲染开销，保留及导出数据不因绘图降采样而减少。
- 1 kHz 为客户端接收和保留能力目标，不代表 SWD 内存采样、RTT 或 UART 在所有配置下都保证达到该频率；实际吞吐和资源占用需验证。
- 首版不做协议自动识别、触发采集或历史回放。绘图实际显示点数及设备端缓冲容量待细化，不承诺无限历史记录。

### 运行中内存变量观测

目标保持运行，通过调试接口周期性读取指定内存位置，并将结果用于数值或波形显示。

- 不以周期性暂停目标作为默认采样方式。
- 同时支持手动填写内存地址与数据类型，以及上传 ELF 后按变量名选择。
- 首版支持全局变量及静态变量，并支持展开数组和结构体；局部变量支持暂缓。
- ELF 对应的目标固件版本需要匹配；无法解析或无法定位的变量应明确提示。
- 首版支持 DWARF 4 / 5，整数、浮点、枚举、数组和结构体；指针只显示地址，不自动追踪指向内容。具体 JS / TS 解析库需验证后选择，采样周期和变量数量上限仍需细化。
- 重名静态变量按文件区分；无法定位或已被优化掉的变量明确标为不可观测。
- 采样率和时序扰动必须实测；多变量读取不默认保证同一时刻的一致快照。
- MagicLink 的变量观测独立于 IDE 界面设计，不预先承诺 Cortex-Debug Live Watch 的兼容性。

GDB、RTT 和内存采样共享调试接口，由统一目标执行器管理目标状态与操作顺序。

首版采用以下并发规则：

- 同一时刻仅允许一个客户端控制调试（含 GDB），另支持最多 3 个只读观察者同时观测；观察者不因为控制者离开自动取得控制权。
- 烧录期间暂停 RTT 与内存采样，UART 日志继续接收。
- 无租约或续租机制，客户端控制连接直接占用控制权：网页 / API 使用 WebSocket 控制连接，GDB 使用 TCP 连接；另有 `role: "observer"` 的只读 WebSocket 会话（2026-12-18 第一版实现，尚未上板实测），不能抢占或修改设备。
- 每个目标仅运行一个共享内存采样器，由控制者配置，控制者和已经连接的观察者都可订阅；首版周期观测仅开放可读取 RAM。
- 烧录或复位后不自动恢复旧地址采样，客户端确认固件匹配后重新创建；RTT 按下方已确定的恢复策略处理，带宽分配与并发性能需验证。

## 网络与操作入口

### AP + STA 与配网（已确定）

- 设备短 ID 取设备 STA MAC 地址末 6 位十六进制字符（大写），AP 名称默认为 `MagicLink-设备短ID`，例如 `MagicLink-A1B2C3`。
- AP 固定初始密码为 `magiclink`，支持通过网页修改。
- 网页扫描附近网络，用户选择 SSID 并输入密码配置 STA，同时显示 AP 地址、STA 地址及连接状态。
- 设备 NVS 仅持久化 AP / STA 网络配置。用户显式点击“保存并应用”后校验、写入并应用，不在每次编辑时写 Flash。
- 开机自动开启 AP；已保存 STA 配置时自动连接，AP / STA 同时工作。
- STA 连接失败或断线时 AP 保持可用，STA 后台重连；切换网络及信道变化时的实际可用性仍需验证。
- 支持单独忘记 STA 网络，清除 STA 配置而不影响 AP 配置。
- 提供物理按键恢复网络默认值，包括 AP 固定初始密码；具体按键和触发时序等硬件确定后再定。
- 配网无需连接目标板；修改网络配置仍需客户端占用控制权，避免多客户端同时修改。
- 网络变更先返回受理结果，再执行可能断开当前连接的变更。网页提示重新连接，恢复后查询状态，不自动重复提交变更。
- AP / STA 共用无线资源，信道行为需遵循 ESP-IDF 的限制。
- AP + STA 不默认包含 NAT 或热点共享上网功能。

### 访问策略（已确定）

- 网页和开放 API 使用 HTTP / WS，首版不提供登录、Cookie 会话认证或 API Token，不启用 HTTPS / WSS。
- GDB TCP 服务可直接连接，不要求先在网页开放端口、不设置临时接入窗口或额外认证。
- HTTP / WS 共用端口 `80`，GDB TCP 使用端口 `3333`。
- 控制权仅管理并发操作，不作为身份认证。GDB 连接时申请同一个目标控制权，已有控制者时不抢占；忙碌时的 GDB 协议响应需结合后端验证。
- AP 的 Wi-Fi 密码与网页认证分开：AP 使用固定初始密码并可在网页修改，网页及 API 本身无需认证。

### 浏览器

首版页面覆盖设备及连接状态、Wi-Fi 配置、目标连接、固件烧录、RTT / UART 日志、实时波形和运行中内存变量观测。浏览器内源码单步调试界面暂未纳入已确定需求。

网页采用 Svelte + svelteesp32，将构建后的静态资源打包进固件，通过 ESP-IDF HTTP 服务提供，支持离线 AP 访问。具体版本及生成头文件的构建集成需验证。

客户端不引入 Rust。ELF / DWARF 解析仍在客户端完成，具体 JavaScript / TypeScript 解析库及能力范围待验证；不采用此前提议的 Rust / WASM 解析路线。

### 命令行

不开发或分发独立的 `magiclink` CLI。终端使用 GDB 进行调试，通过 curl 等现有工具或用户脚本调用 HTTP API；原始流可由支持 WebSocket 的工具或脚本订阅。项目提供接口文档和调用示例，不提供独立命令行客户端及其解析库。接口、事件与二进制帧格式见 [API 使用说明](docs/api.md)；可运行的订阅与烧录示例为 `scripts/api-stream.mjs` 和 `scripts/api-flash.mjs`。

### 软件参数与连接

- 网页参数仅保留在当前浏览器会话中，不提供本地预设、浏览器本地存储或 JSON 配置导入 / 导出；刷新页面后重新配置。日志与采样数据的文件导出继续保留。
- ESP32 仅在 RAM 中保留当前生效的调试参数，不为这些参数写入 NVS；设备重启后恢复固件默认值，不自动恢复目标连接或采样任务。
- 顶栏以单个按钮管理浏览器 WebSocket 连接：先以 `control` 申请控制权；若返回 `connection_busy`，前端自动回退一次并以 `observer` 加入只读席位。按钮显示“未连接 / 已连接 / 只读观察 / 已占用”等状态，观察者模式用蓝色圆点与横幅标识。观察者不能修改设备、烧录或升级，只能查看状态和订阅数据；控制者离开后观察者保持只读，需断开后重连申请控制权。连接中可取消，握手超过 8 秒明确报错，失败或异常断开后由用户重试，不自动恢复控制权或旧地址采样。
- 断开连接保留当前页面中的文件、配置和已接收数据，重连后需重新订阅通道。HTTP 状态刷新与 WebSocket 连接状态分别管理；HTTP 可访问不等于已建立独占会话。
- Wi-Fi 凭据由设备 NVS 保存，不受浏览器会话重建影响。

## 共用 API：v1 设计草案

本节中无租约的单控制者互斥、断线处理、RTT 恢复、单个共享 RAM 采样器及烧录或复位后手动重建采样已确定为首版需求；其余接口路径、字段和编码仍为待评审提案。需求确定不代表已经实现或接口已冻结。HTTP 基路径为 `/api/v1`，WebSocket 地址为 `/api/v1/stream`，GDB 使用独立 TCP 端口。浏览器和外部 API 客户端 使用相同的控制、订阅及二进制格式。

### 通用约定与控制权

- HTTP 控制请求和响应使用 JSON；文件上传及单次内存读取使用二进制正文。
- 地址使用十六进制字符串，例如 `"0x20001000"`；长度和周期为整数，单位分别为字节和微秒。
- JSON 中的 64 位计数及时间戳使用十进制字符串；二进制头部使用无符号整数、小端编码。目标内存载荷保持原始字节序。
- `GET /capabilities` 公布 API / 数据格式版本、后端能力、目标字节序、最大上传大小、读取长度、范围数、订阅数及最小可请求周期等限制；示例中的数值不构成性能承诺。
- `GET /status` 返回设备 `boot_id`、目标状态、`target_epoch`、控制者及采集状态。`target_epoch` 在目标重连、复位、烧录及检测到目标失效时变化，用于使旧读取配置失效。第一版还返回 `maintenance` 与 `target_execution`：后者提供硬件调试暂停状态 `running` / `halted`，仅在 WebSocket 控制者持有后端、目标已连接且非烧录/维护时可查询，其他情况为 `unknown`；它是粗粒度状态，不是应用级存活或正确性证明。
- 不提供租约 ID、TTL、续租接口或续租请求头。网页 / API 的 WebSocket 控制连接直接占用控制权，GDB 按 TCP 连接占用；单次 HTTP 请求不自动成为控制者。
- WebSocket 建立后以第一条 `hello` 申请控制权或只读观察席，格式见下方。省略 `role` 等价于 `"control"`，响应带 `role` 与本次连接的 `connection_id`；HTTP 修改请求只能携带当前控制者的 `X-MagicLink-Connection`，设备在受理和执行前确认该 ID 对应当前仍存活的控制连接。观察者的 `connection_id` 不通过任何修改接口的控制权检查。
- 控制连接断开后 ID 立即失效，重连分配新 ID；异常断线以设备检测到为准。`connection_id` 仅用于关联连接，不是认证令牌。
- 控制席位已占用（含 GDB）时，新 `control` hello 返回 `connection_busy`，不抢占、不降级；客户端可断开后重连为 `observer`。观察席最多 3 个，满员时新 `observer` hello 也返回 `connection_busy`。观察者可以查看 GET 接口和订阅数据，但不能修改目标、配置、烧录或升级；设备不提供就地升级角色的消息。
- 首版不做应用层身份认证。控制权已被占用时，HTTP 返回 `409 control_busy`，不隐式抢占。GDB 可直接连接，由服务端适配为同一个控制者，具体忙碌响应及断开流程需结合后端验证。
- 控制权释放后停止其内存采样，目标不自动复位或继续运行；烧录断线时完成当前已接收数据的安全写入后以失败终止，不继续请求后续数据。新控制者在任务到达安全终态前不能修改目标。
- 静态资源和 GET 状态查询不占用控制权，也不需要先连接 WebSocket；订阅必须通过已经 hello 成功的控制者或观察者 WebSocket，UART / RTT 配置仍只允许控制者提交。

### 断线处理与 RTT 时序

以下为首版可配置默认值，后续通过 Wi-Fi 实测调整：

| 参数 | 默认值 |
| --- | --- |
| RTT 暂时读取失败重试间隔 | 500 毫秒 |
| RTT 自动恢复窗口 | 10 秒 |
| 最后一个 RTT 订阅者离开后的采集保留时间 | 5 秒 |

- 网页 / API 控制连接断开并被设备检测到后释放控制权，停止其内存采样；已开始的烧录执行到安全终态后才释放目标独占。重连后先查询目标及控制状态。
- 只读观察者断开只释放自己的会话、订阅和观察席位，不影响控制者；控制者断开时设备广播 `control.changed`（`released`），观察者仍保持只读，需要主动断开后重新连接才能申请控制权。控制者断开时其共享采样器停止，观察者的内存采样订阅一并失效。
- GDB 的控制权绑定连接，不要求应用层续租。断点停留或没有 GDB 命令不能作为释放控制权的依据。
- 正常关闭控制连接时立即使连接 ID 失效并释放控制权；已开始的烧录仍遵循安全终态前保持独占的规则。
- 异常断线通过 WebSocket Ping/Pong、GDB TCP 保活检测，以约 30 秒检测窗口为首版目标；具体参数和网络条件下的检测时间需实测，不承诺精确截止时间。保活仅检测连接，不是租约或续租。

| 情况 | 已确定的处理 |
| --- | --- |
| WebSocket 控制连接断开 | 清理该连接的订阅和发送队列，释放控制权；其他观察者保持只读且不会自动成为控制者 |
| WebSocket 观察者连接断开 | 清理该连接的订阅并释放观察席位；不释放控制权 |
| 控制权释放 | 停止该控制者的内存采样，保持目标当前运行或暂停状态 |
| GDB 正常关闭连接 | 立即释放控制权，保持目标当前运行或暂停状态 |
| GDB 显式 detach | 继续运行目标并释放控制权，该连接不再接受控制操作，需重新连接后再次控制 |
| GDB 异常断线 | 检测后释放控制权，不自动复位或继续目标 |
| 烧录中控制者断线 | 完成当前已接收数据的安全写入后停止，未完成任务标记失败且不运行目标，安全终态前保持独占 |
| MagicLink 重启 | 控制连接、订阅和采样器全部失效，客户端重新查询并建立连接 |

排队但未开始的控制操作在控制权失效后取消；已开始的操作执行到安全边界。客户端重连后依次查询状态、确认控制权并重建订阅，不自动重发烧录或复位。内存采样还需遵循固件匹配及目标代次检查，不能仅因重连而自动恢复。

### 已确定：RTT 恢复策略

RTT 允许在受限范围内重新发现控制块，与不自动恢复旧地址的内存变量采样分开处理。仅对控制者已启用的 RTT 配置执行以下策略，订阅不隐式更改配置。

RTT 首次定位按以下已确定顺序执行：

1. 浏览器优先从 ELF 提取 `_SEGGER_RTT` 地址并提交设备，设备不解析 ELF。
2. ELF 无对应符号时，在当前芯片已知且可访问的 RAM 范围内进行有界搜索；未能确定合法范围时不搜索。
3. 保留手动指定控制块地址或搜索范围的入口。
4. 找到候选控制块后校验控制块及缓冲区范围，失败明确报错，不无限扫描。

烧录后原固定地址失效，浏览器可从新 ELF 提取地址，由控制者重新提交配置；这不等于设备自动复用旧地址。复位及烧录后的重试窗口和流切换继续遵循下表。

| 中断原因或目标状态 | RTT 处理 |
| --- | --- |
| 控制客户端断线 | 清理其订阅；采集的延迟关闭仍沿用 5 秒窗口；只读观察者的订阅不因此自动获得控制权 |
| 无订阅后重新订阅 | 已启用的配置可恢复按需轮询；若已停止则重新校验绑定并建立新流，不承诺保存无人订阅期间的数据 |
| 目标暂停 | 后端支持且不与调试操作冲突时继续读取已有缓冲区，不为采集自动继续目标 |
| 暂时读取失败 | 暂停流，每 500 毫秒重试，窗口为 10 秒；恢复时重新校验控制块，超时进入错误状态，等待控制者重试 |
| 普通复位 | 旧绑定失效，目标重新运行后在原配置的有界 RAM 搜索范围内自动发现，窗口为 10 秒 |
| 固件烧录 | 暂停 RTT 并废弃旧绑定；任务结束且目标运行后，在允许搜索范围内重新发现，窗口为 10 秒；旧固定控制块地址需控制者重新确认 |
| 烧录后保持暂停 | 等待目标继续运行后再开始恢复搜索，不在暂停等待期间消耗恢复窗口 |
| 目标断开或更换 | 不自动连接目标，等待控制者连接后再恢复 RTT |

- 复位后同样等待目标运行再开始恢复窗口；未配置搜索范围时不执行全 RAM 无界扫描，等待控制者配置或确认地址。
- 每次重新绑定分配新 `stream_id`，通知旧流结束及新流开始。客户端清空未完成的 JustFloat 帧、CSV 行和文本解码状态，并在图中标出中断。
- MagicLink 不清空目标 RTT 缓冲区，不承诺跨复位补齐数据。恢复事件和当前状态同时可查询，断线后以查询结果为准。

RTT 服务使用 `PUT /api/v1/rtt/config`（需控制连接和请求 ID），示例：

```json
{
  "request_id":"rtt-1",
  "enabled":true,
  "control_block_address":"0x20001000",
  "search":{"address":"0x20000000","length":131072},
  "poll_period_us":10000,
  "channels":[{"id":0,"usage":"log"},{"id":1,"usage":"data"}]
}
```

- `control_block_address` 可为 `null`，`search` 可省略，此时由 BMP 的 RAM 描述选择有界主 RAM；固定地址优先。只选择一个通道时，不消费另一个通道的目标缓冲区。
- 每次搜索最多读取 512 字节加边界重叠，搜索期间约每 20 ms 推进，不使用较长的数据轮询周期拖慢搜索；整个恢复窗口仍为 10 秒。数据轮询周期为调度目标，实际速率需实测。
- 校验完整签名、描述符范围、缓冲区范围及读写偏移；兼容单上行通道和未配置的第二通道，不写下行通道。描述符缓冲区地址/长度变化会在消费新数据前使绑定失效，随后生成新流。
- `GET /channels` 返回两路 `rtt/up/0`、`rtt/up/1` 的用途、流 ID、实际可用状态和 `searching / running / recovering / idle / paused / waiting_target / waiting_running / error / disabled` 状态。
- 订阅按来源保留，重绑定通过带 `source` 和新 `stream_id` 的 `stream.started` 通知。每个来源独立使用有界发送槽，慢通道不占用另一通道的槽；发送首个数据包前再次发送来源映射，避免错用旧解析器。
- 首次配置允许读取已暂停目标中的已有 RTT 数据；复位、烧录或目标更换后的自动恢复必须先确认目标运行。旧固定地址不自动复用，可通过新 ELF 或手动重新确认。

错误正文统一包含机器可读代码，客户端不依赖描述文本判断错误：

```json
{"error":{"code":"control_busy","message":"Target is controlled by another client","details":{}}}
```

建议状态码：`400` 请求格式错误、`404` 资源不存在、`409` 状态或控制权冲突、`413` 请求过大、`422` 参数超出能力范围、`503` 后端暂不可用。首版不定义登录或 Token 认证接口。

### HTTP 控制接口

以下路径均相对于 `/api/v1`。除查询外的目标控制、硬件配置及采样修改均需通过单控制者互斥检查。

| 方法与路径 | 作用与返回 |
| --- | --- |
| `GET /capabilities`、`GET /status` | 能力、限制及当前状态 |
| `GET /network`、`PUT /network` | 查询或修改 AP / STA 配置；查询不回显密码，配置变更可能断开连接 |
| `POST /target/connect`、`POST /target/disconnect` | 连接或断开目标 |
| `POST /target/halt`、`POST /target/resume`、`POST /target/reset` | 暂停、继续、复位；reset 明确指定结束后运行还是暂停 |
| `POST /flash/jobs` | 提交目标代次及各段地址、长度、SHA-256 清单，校验合法后创建独占流式烧录任务，返回 `202` 和 `job_id` |
| `PUT /flash/jobs/{id}/segments/{segment_id}` | 按清单顺序上传各段 `application/octet-stream` 原始字节，设备小缓冲接收并烧录，完成后校验长度、摘要及读回数据 |
| `GET /jobs/{id}` | 查询任务状态、进度、结果及错误 |
| `GET /channels` | 列出 RTT / UART 来源、当前配置、状态及统计 |
| `PUT /uart/{id}/config` | 配置波特率、数据位、校验位、停止位、启停及通道用途 |
| `PUT /rtt/config` | 配置启停、控制块地址或有界搜索范围、轮询周期及通道用途 |
| `POST /memory/read` | 单次地址读取，成功返回 `application/octet-stream` 原始字节 |
| `POST /samplers`、`GET /samplers/{id}`、`DELETE /samplers/{id}` | 创建、查询、停止周期采样 |

烧录任务返回 `202` 和任务资源，网络保存返回 `202` 表示已受理；当前目标连接、断开、运行控制等同步接口完成后返回 `200`。任务状态为 `queued / running / succeeded / failed`，不能把受理视为成功。

### 已实现：请求去重

- JSON 修改请求使用正文 `request_id` 或 `X-MagicLink-Request` 标头，1–64 字节，两处同时提供时必须一致。无请求体的 DELETE 使用标头；读取 RAM 的 `POST /memory/read` 不缓存，始终返回新读取的数据。WebSocket 的订阅请求 ID 仅用于关联响应。
- 在执行操作前，先验证当前控制连接，再按 `connection_id + request_id` 预留去重记录；SHA-256 覆盖带长度界限的方法、路径及**原始正文逐字节内容**。相同 ID/指纹重放缓存的 HTTP 状态及 JSON，响应带 `X-MagicLink-Replayed: true`，不再执行。改变路径、方法或正文（包括空白）返回 `409 request_id_conflict`；未完成的相同请求返回 `409 request_in_progress`。
- 缓存最多 8 条，每条回复最多 512 字节，完成后保留 60 秒；限制由 `/capabilities` 公布。记录未完成时不淘汰；缓存已满返回 `429 request_cache_full`，不执行新操作。断开清理该连接记录，进行中的记录等完成后释放。超长结果保留有界的“已执行，请查询状态”错误，不允许重试导致二次执行。
- 采样创建返回简要配置及 `config_url`，通过 `GET /samplers/{id}` 查询完整范围，避免把大配置放进回复缓存。
- 二进制烧录段使用 `X-MagicLink-Request`，在该烧录任务中保存最多 32 个请求 ID 的 SHA-256 指纹，不缓存正文或完整回复，也不占用 JSON 回复槽。写入前登记指纹，重复 ID、已完成段或乱序请求返回 `409`，不再次擦写；即使更换 ID，也不能重写已完成段。上传开始后失败会终止整个任务，必须创建新任务重烧。
- 二进制上传不重放、不续传；重复请求应查询 `/jobs/{id}`，不能盲目发送数据。设备重启、控制连接重建或 JSON 窗口过期后不保证原请求的重放，客户端先查询状态。浏览器为每个逻辑操作生成请求 ID，不自动重试硬件操作。

烧录请求不提供结束动作选项；网页路径固定为全部数据接收、校验及读回验证成功后复位运行。首版用户输入仅为 ARM ELF32 小端可执行文件，由浏览器解析，不上传完整 ELF。GDB 使用本地 ELF 通过 `load` 调用后端烧录，完成后保持暂停。

流式烧录采用已确定的流程：

1. 先提交清单：`target_epoch` 及每段唯一 ID、Flash 地址、长度和 SHA-256（覆盖该段原始字节）。设备先校验目标、控制权、合法范围、长度和段重叠，再建立任务。
2. 各段按清单中的地址顺序分别通过 HTTP 请求发送原始字节，不使用 Base64。设备以小型有界缓冲接收，边传边擦写目标；各涉及扇区在同一任务中只擦除一次，避免后续段破坏已写数据。
3. 按段累计摘要并读回校验，全部段验证通过才报告成功并执行结束动作。接收长度或摘要错误可能在目标已写入后才发现，此时任务失败、不自动运行，不提供回滚。

设备不保存完整固件副本，不提供 artifacts 暂存接口或断点续烧。上传中断、控制连接断开、等待数据超时或校验失败时，在当前硬件操作安全结束后停止任务；尽可能保持目标暂停，重新烧录必须创建新任务。任务结果仅在 RAM 中保留最近一次，重启清空。

流式烧录默认值已确定：

- 接收数据缓冲为 4 KiB，循环复用，不随固件大小增长。
- 等待后续数据超时为 30 秒，按无新数据的等待时间计；设备执行 Flash 擦除 / 写入期间不计网络等待时间。
- 同一时刻只接收一个数据段，按地址顺序烧录，不并行上传各段。
- 任务结束或失败后立即释放数据缓冲，仅保留最近一次结果。

RTT / UART 使用小型有界缓冲及时透传，内存采样读取后及时发送；缓冲大小由实测决定，首版不增加用户配置项。设备不保存观测历史，慢客户端丢失数据时明确报告。10 分钟波形和每通道 1 MiB 日志全部由浏览器保存。

单次内存读取示例：

```json
{"request_id":"read-1","target_epoch":3,"address":"0x20001000","length":16}
```

设备按目标内存映射校验地址溢出及访问范围。首版周期观测仅开放可读取 RAM，避免无意读取带副作用的外设寄存器；扩大范围另行讨论。单次读取失败返回 JSON 错误，不返回伪造的零值。

### 通道与 RTT / UART 透传

来源使用稳定名称，如 `uart/0/rx`、`rtt/up/0`。每个来源配置 `usage: "data" | "log"`，同一来源不同时承担两种用途。JustFloat / CSV 选择、CSV 列定义、变量名、数值类型和文本编码均为客户端配置，设备不根据用途修改字节。

首版此 API 定义设备到客户端的上行流。UART TX / RTT down 写入接口作为后续扩展，不在本草案中默认为已支持。

WebSocket 握手格式已确定。连接后第一条消息为：

```json
{"op":"hello","version":1}
{"op":"hello","version":1,"role":"observer"}
```

省略 `role` 等价于 `"role":"control"`，申请唯一控制权；`observer` 申请只读观察席。成功响应示例（控制者 / 观察者）：

```json
{"op":"hello","version":1,"connection_id":"…","role":"control"}
{"op":"hello","version":1,"connection_id":"…","role":"observer"}
```

- 握手成功后才接受订阅；控制者可以修改设备，观察者只读。每个已连接客户端都收到自己的 `connection_id`，但只有当前控制者的 ID 能通过 HTTP 修改请求的控制权检查。
- 控制席位被其他客户端或 GDB 占用时，`control` hello 返回 `connection_busy` 并关闭连接；`observer` hello 不占用控制席位，但最多 3 个观察者，满员时同样返回 `connection_busy`。设备不支持将已有观察者就地升级为控制者。
- 版本不支持或消息非法时返回错误并关闭连接。
- `connection_id` 每次连接重新生成，不跨设备重启或重连复用。

WebSocket 文本消息用于订阅、确认、错误及状态事件；二进制消息用于原始数据。客户端可在一个连接中订阅多个来源：

```json
{"op":"subscribe","request_id":"sub-1","sources":["uart/0/rx","rtt/up/0"]}
```

```json
{"op":"subscribed","request_id":"sub-1","streams":[{"source":"uart/0/rx","stream_id":12},{"source":"rtt/up/0","stream_id":13}]}
```

- `stream_id` 是设备本次启动内不复用的 u32；重新配置、目标代次变化或采样重建会生成新 ID，并通知客户端旧流结束。用 `boot_id + stream_id` 唯一定位一段流。
- 订阅只接收确认之后的新数据，不自动回放历史。服务端先发确认再发二进制数据；取消订阅使用 `unsubscribe`，携带来源列表。
- `GET /channels`、采样查询及订阅确认提供来源到流 ID 的映射、用途和配置。源未开启、搜索 RTT 失败等情况明确返回状态或错误；订阅不启用已禁用的源，已启用 RTT 的按需轮询遵循恢复策略。
- 网络消息边界只是传输分块；原始 RTT / UART 载荷不添加目标侧帧头、CRC 或分隔符。
- 客户端遇到断流或丢失必须清空未完成的 JustFloat 帧、CSV 行或文本解码状态，再恢复解析，不能拼接缺失前后的字节。

### WebSocket 二进制消息

一个 WebSocket 二进制消息承载一个头部和一段载荷，不跨消息拆分本头部。v1 固定头部为 40 字节：

| 偏移 | 字段 | 类型 | 含义 |
| --- | --- | --- | --- |
| 0 | magic | 2 bytes | 固定 ASCII `ML` |
| 2 | version | u8 | `1` |
| 3 | kind | u8 | `1` 原始 RTT/UART 字节，`2` 内存采样批次 |
| 4 | flags | u16 | bit 0：此数据前存在连续性中断；其余保留为 0 |
| 6 | header_length | u16 | v1 为 `40` |
| 8 | stream_id | u32 | 订阅确认中的流 ID |
| 12 | sequence | u32 | 每流每次产生数据递增，按模 2^32 回绕，分发前分配 |
| 16 | timestamp_us | u64 | MagicLink 启动后的单调时钟，含义由 kind 定义 |
| 24 | position | u64 | 原始流累计字节位置，或内存采样计划轮次 |
| 32 | payload_length | u32 | 载荷字节数 |
| 36 | reserved | u32 | 必须为 0 |

客户端校验版本、头部长度及消息总长度；不支持的格式明确报错。原始流的载荷就是收到的字节，`timestamp_us` 是设备采集该块时刻，不代表目标采样时间；`position` 是该块首字节相对于此流起点的偏移。

慢客户端仅丢弃自己的旧消息，后续通过序号或位置跳变发现缺失；服务端另发 `stream.gap` 文本事件说明原因和已知丢失量，未知数量用 `null`，不能捏造。UART 溢出、RTT 重建等上游异常也报告连续性中断。客户端级丢失不改变设备源序号，连接重建后重新查询并订阅，不承诺补传。

### 周期内存采样格式

客户端将 ELF 变量转换成地址范围。创建示例：

```json
{
  "request_id":"sample-1",
  "target_epoch":3,
  "period_us":10000,
  "ranges":[
    {"id":1,"address":"0x20001000","length":4},
    {"id":2,"address":"0x20001010","length":12}
  ]
}
```

成功返回 `201`，包含 `sampler_id`、`source`（例如 `memory/7`）、`stream_id`、目标代次、周期及完整配置查询地址 `config_url`。设备不接收变量名、类型、ELF 或 DWARF；范围 ID 为本配置内唯一 u32，仅用于关联客户端变量。超出预算时拒绝，不静默缩短长度或修改周期。此周期为调度目标，不承诺硬实时采样。

客户端再按相同 WebSocket 机制订阅 `memory/7`。采样配置创建后不可原地修改，调整时停止并重建，避免旧数据使用新布局解析。首版同一目标只运行一个共享采样器，由控制者配置，控制者和观察者都可订阅结果；观察者只能查看与订阅，不能创建、停止或重配采样器。控制者断开时采样器停止并清理内存采样订阅。

`kind=2` 每消息携带一轮采样；公共头部的时间戳为第一项读取开始时刻，`position` 为计划轮次。每轮载荷由 `record_count:u32` 加按请求顺序排列的记录组成：

| 记录字段 | 类型 | 含义 |
| --- | --- | --- |
| range_id | u32 | 请求中的范围 ID |
| status | u16 | `0` 成功、`1` 读取失败、`2` 目标不可用 |
| reserved | u16 | 0 |
| read_offset_us | u64 | 本项读取开始相对于公共时间戳的偏移 |
| duration_us | u64 | 本项读取耗时 |
| data_length | u32 | 成功时等于请求长度，失败时为 0 |
| data | bytes | 原始内存字节，不对齐填充、不转换浮点或整数 |

每轮包含所有范围的状态，不返回半段成功数据；失败范围不填零冒充成功。客户端根据配置校验范围 ID、数量和长度，再按本地类型信息解释。多范围依次读取，不保证原子快照；同一范围内读取也不承诺目标并发写入下的一致性。

调度超时时跳过已错过的轮次，不补采历史，计划轮次允许跳变；返回真实读取时间。烧录、复位、断开及目标代次变化使采样器停止或失效，通过 `sampler.state` 事件和查询接口报告原因。已确定首版烧录或复位后不自动恢复旧地址采样，由客户端确认固件匹配后重新创建。

### 状态事件与待评审边界

文本事件使用 `{"event":"事件名","data":{...}}`，至少包括 `target.state`、`control.changed`、`maintenance.state`、`job.progress`、`stream.started`、`stream.ended`、`stream.gap` 和 `sampler.state`。第一版在 `target.state` 中新增 `target_execution`，并新增 `maintenance.state`：`{"event":"maintenance.state","data":{"active":true|false}}`。升级维护开始后 RTT 轮询和内存采样循环暂停、UART 接收继续，维护结束后按原配置继续；升级导致设备重启时会直接断线。事件可能因断线遗漏，HTTP 查询是重连后恢复状态的依据，首版不提供事件历史重放。观察者不会从 `control.changed` 中收到控制者的 `connection_id`。

第一版实现：HTTP / WS 无应用层认证且 GDB 可直接连接、无租约的单控制者互斥（含 GDB）、hello v1 支持 `role: "control" | "observer"`（省略等价 `control`，观察者最多 3 个）、HTTP 请求只能通过当前控制者的 `X-MagicLink-Connection` 关联控制连接、正常关闭立即释放及异常断线约 30 秒检测目标、GDB 显式 detach 继续运行并释放控制权、RTT 恢复策略、由控制者配置的单个共享 RAM 采样器（观察者可订阅）、ELF 客户端解析及先清单后原始段的流式烧录，以及烧录或复位后由客户端确认固件匹配并重建采样。保活具体参数、错误码完整列表、RTT 搜索实现及设备缓冲大小仍需细化；除已注明实现和验证状态的能力外，具体接口路径和未确认的字段及编码保持草案状态。

## 整体架构

采用设备端独立调试服务：ESP32-S3 负责目标识别、烧录、GDB、RTT 和内存采样，浏览器直接访问设备；常规使用不依赖电脑运行 OpenOCD 或额外代理服务。

```mermaid
flowchart TB
    WEB[浏览器] --> API[HTTP 控制 API]
    TOOLS[外部工具 / 用户脚本] --> API
    WEB <-->|实时数据| WS[WebSocket 数据服务]
    TOOLS <-->|实时数据| WS
    IDE[GDB / Cortex-Debug] --> GDB[GDB TCP 服务]
    API --> SESSION[会话管理与控制权]
    GDB --> SESSION
    SESSION --> EXEC[统一目标执行器]
    RTT[RTT 采集] --> EXEC
    MEM[内存变量采样] --> EXEC
    EXEC --> BACKEND[目标调试后端]
    BACKEND --> SWD[SWD 驱动]
    SWD --> MCU[STM32F407]
    MCU --> UART[UART 接收]
    RTT --> DATA[原始数据分发]
    MEM --> DATA
    UART --> DATA
    DATA --> WS
    WS --> PARSE[客户端协议解析与绘图 / 日志解码]
```

### 模块职责与调度

| 模块 | 职责 |
| --- | --- |
| 网络与服务入口 | AP + STA、HTTP 控制及文件传输、WebSocket 实时数据、GDB TCP 连接 |
| 会话管理 | 统一管理浏览器、命令行及 GDB 的控制权，允许多个观测客户端 |
| 统一目标执行器 | 独占调试后端，串行执行目标操作，维护连接、运行、暂停、烧录及复位状态 |
| 后端适配层 | 封装连接、运行控制、寄存器及内存访问、烧录等能力，隔离第三方实现 |
| 设备端采集 | RTT 轮询、按地址和长度进行内存采样、UART 原始字节接收 |
| 数据分发 | 一次采集向多个客户端分发，通过有界队列处理慢客户端，记录丢失情况 |
| 客户端解析 | ELF / DWARF 解析、原始内存类型解释、JustFloat / CSV 解析、日志解码与绘图 |

- 浏览器、命令行及 GDB 的目标操作均经过统一调度，不直接各自访问 SWD。
- 正常调试期间，在控制请求之间安排有限时长的 RTT 与内存采集，避免采样持续占用调试接口。
- 烧录操作独占目标调试访问，按既定规则暂停 RTT 和内存采样；UART 接收独立运行。
- 网络发送与目标采集解耦，慢客户端不能阻塞目标执行器或其他客户端。
- 以上为逻辑模块划分，不要求每个模块单独创建一个 FreeRTOS 任务；任务数、队列容量及调度预算通过验证确定。

### 客户端 ELF 解析

- 浏览器在本地解析 ELF / DWARF，变量名、数据类型及数组和结构体布局保留在客户端。
- ESP32-S3 仅接收地址、读取长度及采样周期等读取参数，校验读取范围并返回原始内存字节；不解析 ELF / DWARF，不解释变量类型。
- 网页仍提供上传或选择 ELF 的入口；用于变量观测的完整 ELF 不要求上传并保存在 ESP32 上。
- GDB 使用电脑上的 ELF 完成自身符号调试；浏览器将变量转换为地址读取请求，并在客户端解释返回数据。
- 浏览器烧录成功后绑定本次 ELF；目标复位保留客户端 ELF，但需手动重新启动采样。更换固件后重新选择匹配的 ELF；不将客户端文件绑定视为设备固件身份已自动验证。
- ELF 用作烧录文件时由浏览器提取地址及数据段；变量观测则解析符号及类型，两种能力分别验证。
- DWARF 4 / 5 及上述变量类型为首版支持目标，具体解析库、固件匹配验证机制和客户端间共享描述的方式待定。

## SWD / GDB 后端选型

**确定路线：尽量复用他人已完成的 ESP32 BMP 移植，不自行重写 SWD / GDB 后端。当前采用 Farpatch 的平台及 Black Magic fork 进行集成；尚未完成硬件验证。**

| 候选路线 | GDB 服务位置 | 适配本项目的取舍 |
| --- | --- | --- |
| Black Magic Debug | ESP32-S3 | 首选验证路线，复用目标识别、运行控制和 Flash 能力，需要适配 ESP-IDF、网络及统一调度 |
| CMSIS-DAP TCP + 电脑 OpenOCD | 电脑 | 作为备选参考；需要电脑服务，设备独立烧录和观测仍需额外实现 |
| 自研 SWD、F407 驱动及 GDB | ESP32-S3 | 可控性高，但协议、Flash 算法、异常恢复与兼容性维护工作量大，暂不作为首选 |

MagicLink 自行负责会话、调度、网络、采集、网络传输封装及客户端协议解析和界面，通过薄适配层复用调试后端。第三方 ESP32 移植可作为参考，不直接将其构建或功能声明视为 MagicLink 已验证的能力。

优先验证项：

1. 选取当前 Black Magic Debug 上游版本，核对 ESP32 参考移植与 ESP-IDF 的接口差异及依赖许可证。
2. 在 ESP32-S3 上验证 SWD 连接 F407、目标识别、内存读写和运行控制。
3. 验证网络 GDB、Cortex-Debug 及 GDB `load` 烧录，确认浏览器和命令行可复用相同后端能力。
4. 检查 GDB 处理中的长时间阻塞、后端可重入性和运行中内存访问，验证统一执行器可以插入 RTT 与内存采集。
5. 验证多客户端分发、烧录独占及断线恢复，记录吞吐、延迟、目标时序影响与资源占用，再锁定后端版本。

### 开源许可方向

MagicLink 自有代码采用 GPL-3.0-or-later，许可证正文见 `LICENSE`。第三方代码保留各自许可证及版权声明，BMP / Farpatch 来源及固定提交见 `third_party/README.md`；源码中包含的其他许可文件按原样保留。

## 硬件与工程现状

当前工程使用 ESP-IDF，`sdkconfig.defaults` 配置为 ESP32-S3、16 MB Flash、八线 PSRAM、240 MHz CPU。`partitions.csv` 为两个 4 MiB OTA 应用分区（`ota_0` / `ota_1`）、`otadata` 及 NVS / PHY 分区，不添加固件暂存文件系统。具体开发板型号与 PSRAM 容量仍需确认，配置不代表任意 ESP32-S3 开发板均可直接使用。

建议连接资源包括 SWDIO、SWCLK、GND、目标复位信号，以及需要时的 UART TX / RX。GPIO 分配、电平适配、目标电压检测、供电方式及保护电路待定，目前没有可直接照接的引脚表。

```text
main/                 应用启动与组件集成
components/
  magiclink_debug/    BMP / Farpatch 适配及共享控制权
  magiclink_network/  AP / STA、配网、仅网络配置 NVS 保存
  magiclink_services/ HTTP / WS、原始流、采样及流式烧录服务
  magiclink_web/      svelteesp32 生成的静态资源及 HTTP 注册
web/                  SvelteKit SPA / TypeScript 网页和客户端解析测试
scripts/              构建脚本及 API 调用示例（api-stream.mjs / api-flash.mjs）
third_party/          来源、许可证及集成记录
CMakeLists.txt        工程入口
sdkconfig.defaults    默认硬件配置
```

### 构建与本地检查

先按本机安装方式导出 ESP-IDF 6.1 环境。构建网页并更新固件内静态资源：

```powershell
cd web
npm ci
npm run check
npm test
npm run build
cd ..
idf.py build
```

Windows 也可使用 `scripts/build.ps1`，通过 `-IdfPath`、`-ToolsPath`、`-PythonEnvPath` 指定本地工具目录，`-Web` 同时重建网页。`-SkipPythonConstraints` 仅用于已自行管理 Python 依赖、但缺少 IDF 约束文件的本地环境，不是通常构建的必需参数。

网页采用 SvelteKit SPA、Tailwind CSS 4 和 shadcn-svelte（Nova 样式）。仅有三个大页面：`/#/` 探针、`/#/terminal` 终端、`/#/device` 设备；各功能卡片在页面内纵向连续排列，原选项卡作为滚动定位导航；手动滚动时同步高亮。Hash 内的 `?tab=` 参数记录当前选项卡，例如 `/#/device?tab=network`。桌面侧栏与手机覆盖菜单均支持直接定位功能卡片；桌面端不再显示重复的页内导航条，手机底部保留卡片定位导航和三个大页面入口。点击大页面入口会恢复本次会话上次选中的选项卡；刷新深链接可恢复选项卡，但文件、连接和采集数据会重建。

探针选项卡为目标控制、固件与符号、变量采样；终端为显示配置、日志、绘图、通道配置；设备为概览、网络、固件更新。日志和绘图各自记住数据来源与显示配置，底层 WebSocket、采集缓冲、ELF 解析结果和表单状态由共享设备会话管理。波形按浏览器动画帧合并绘制，原始采样保留在有界缓冲中。

`adapter-static` 输出到 `web/dist/`，再由 `svelteesp32` 转为固件内嵌资源。Hash 路由片段不会发送给 ESP32，无需配置页面 fallback；HTTP / WebSocket API 仍由 ESP-IDF 提供。`npm run dev` 启动开发服务器，`npm run preview` 预览构建产物；设备 API 使用同源地址，独立本地预览不连接真实设备 API。HTTP 服务为 API、OTA 和静态分包预留 64 个 URI handler。

UI 组件源码位于 `web/src/lib/components/ui/`，从 [shadcn-svelte 官方 registry](https://www.shadcn-svelte.com/registry/styles/nova/button.json) 按需引入 Button、Badge、Card 和 Input，可直接维护；项目主题位于 `web/src/style.css`，registry 配置位于 `web/components.json`。

浏览器回归检查使用模拟 HTTP / WebSocket 设备，覆盖跨页连接与数据保留、ELF 变量、Hash 深链接及手机布局、控制权被占用时自动回退只读观察者，以及目标操作单飞与 `429 request_cache_full` 提示，不执行真实烧录或 OTA。首次运行先在 `web/` 执行 `npx playwright install chromium`，构建后执行 `npm run test:ui`；也可设置 `PLAYWRIGHT_CHANNEL=msedge` 使用本机 Edge。

新 SPA 界面已在实际 ESP32-S3 上验证静态资源一致性、四页导航、观察连接保活、ELF 本地解析和手机深链接刷新，见 [界面上板记录](docs/spa-ui-board-validation-2026-11-15.md)。可运行 `node scripts/board-web.mjs http://设备地址` 复现；该脚本不修改设备配置、不执行目标烧录或 OTA。

命令行 API 示例（Node.js ≥ 22）可直接订阅原始流或流式烧录 ELF，详见 [API 使用说明](docs/api.md)：

```powershell
node scripts/api-stream.mjs http://192.168.4.1 rtt/up/0 --rtt-search 0x20000000:131072 --log --seconds 5
node scripts/api-stream.mjs http://192.168.4.1 memory --address 0x2000F000 --period 10000 --type u32 --seconds 5
node scripts/api-flash.mjs http://192.168.4.1 path/to/firmware.elf --verbose
```

2026-12-16 的验证覆盖了 `job.progress`、`target.state`、`control.changed` 及上述脚本，记录见 [API 与脚本端到端验证](docs/verification-2026-12-16.md)。未验证项包括 UART 端到端、STA 联网及长时间稳定性。2026-12-18 第一版新增的只读观察者、`maintenance.state` 和 `target_execution` 没有上板记录，只做了主机回归与前端生产构建，见 [第一版交付说明](docs/first-version-2026-12-18.md)。

可移植协议测试（需本机 C 编译器）：

```powershell
gcc -std=c11 -Wall -Wextra -Werror -I components/magiclink_services/include components/magiclink_services/tests/protocol_test.c -o build/protocol_test.exe
.\build\protocol_test.exe
```

以下主机检查中，Python 脚本会从生产源码提取代码片段并编译运行；需要 `web/node_modules`（网页测试）及 `managed_components` 中的 `espressif__cjson`（exclusive hello、mutation wrapper 或 RTT lifecycle 等 C 片段会用到）。缺少依赖时先安装网页依赖，并让 ESP-IDF 获取组件，或解开随附完整工程包中的依赖目录。Python 测试按 `CC`、`cc`、`gcc` 顺序选择编译器，也可显式设置 `CC=gcc`。

```powershell
python components/magiclink_services/tests/exclusive_hello_test.py
python components/magiclink_services/tests/observer_lifecycle_test.py
python components/magiclink_services/tests/mutation_wrapper_test.py
python components/magiclink_services/tests/rtt_lifecycle_test.py
python components/magiclink_ota/tests/boot_test.py
python components/magiclink_ota/tests/maintenance_test.py
python components/magiclink_ota/tests/worker_test.py
```

RTT、主动断开及去重的主机检查：

```powershell
.\components\magiclink_debug\tests\run_tests.ps1
python components/magiclink_debug/tests/detach_policy_test.py
gcc -std=c11 -Wall -Wextra -Werror -I components/magiclink_services/include components/magiclink_services/magiclink_dedup.c components/magiclink_services/tests/dedup_test.c -o build/dedup_test.exe
.\build\dedup_test.exe
gcc -std=c11 -Wall -Wextra -Werror -I components/magiclink_services/include components/magiclink_services/tests/raw_journal_test.c -o build/raw_journal_test.exe
.\build\raw_journal_test.exe
python components/magiclink_services/tests/mutation_wrapper_test.py
python components/magiclink_services/tests/rtt_lifecycle_test.py
```

这些测试使用生产 RTT 轮询/适配器、断开函数、HTTP 去重包装器及 RTT 任务代码，配合模拟目标内存、HTTP、时钟或哈希接口；覆盖回绕、单/双通道、描述符变更、状态失效、保留运行状态及不重复执行。模拟测试不构成真实 SWD 时序、GDB TCP 或设备端到端验证。

`sdkconfig.defaults` 当前启用了实验性 SWD，并把 SWCLK 配到 GPIO12、SWDIO 配到 GPIO11（与 2026-11-15 的 DevKitC 台架接线一致）；Kconfig 的通用默认仍是禁用且不分配引脚。仅当开发板、接线与电平确实匹配该配置时才可使用目标接口，换板须先在 `idf.py menuconfig` 复核并修改 GPIO。本项目不会根据未确定的硬件型号自动选择 GPIO。不要把软件编译或测试通过视为目标固件烧录和调试已经验证。

## 验收方向

### 首版资源上限（已确定）

| 资源 | 上限 |
| --- | --- |
| 同时连接的目标 | 1 个 |
| UART | 1 路 |
| RTT 采集 | 2 个上行通道，各自用于数据或日志 |
| 客户端 | 1 个控制者及最多 3 个观察者；控制者可同时观测 |
| 内存采样器 | 1 个共享采样器 |
| 内存采样范围 | 最多 32 个地址范围，每轮合计不超过 1 KiB |

以上限制通过 `/capabilities` 公布，超过限制明确拒绝；控制者数量同时计入 GDB 连接。实际吞吐及采样率需实测，不保证上述最大配置同时达到 1 kHz。烧录接收缓冲固定为首版默认 4 KiB，其他设备缓冲大小通过实现验证后确定。

注意：上表是首版设计上限。2026-12-18 第一版已实现 1 个控制者（含 GDB 共用控制席位）及最多 3 个只读观察者的固件接纳与网页只读模式，但只有主机模拟测试和前端构建，尚未在真实设备上并发验证。控制席位已占用时 `role:"control"`（或省略 role）的 hello 返回 `connection_busy`，客户端可改用 `role:"observer"` 加入；观察者不能修改设备。不要把“已确定的资源上限”理解为全部已经上板验证。

以下为建议验收项，具体性能阈值在硬件和后端方案确定后补充。

- AP 与 STA 同时运行，两种连接路径均可访问设备。
- 验证网页扫描及配网、AP 密码修改、显式保存后断电保留网络配置，以及开机 AP 自动开启和 STA 自动连接。
- 验证 STA 失败时 AP 可用、单独忘记 STA 不影响 AP、物理操作恢复网络默认值，以及网络变更受理后断线与重连查询流程。
- 在明确型号的 F407 上，分别通过浏览器、命令行及 GDB `load` 完成固件烧录，并验证校验和复位运行流程。
- 验证仅擦除涉及扇区且每任务每扇区只擦一次、写后读回校验、网页成功后复位运行、GDB `load` 后暂停，以及失败不自动运行、断线安全停止且不支持续烧。
- 验证清单合法性、边传边烧、小型有界接收缓冲、长度 / SHA-256 和读回校验、失败后重新创建任务，以及仅保留最近一次任务结果。
- 验证 4 KiB 烧录缓冲循环复用、30 秒网络等待超时（不含 Flash 擦写时间）、单段顺序接收，以及任务结束或失败后的缓冲释放。
- 验证仅接受 ARM ELF32 小端可执行文件，以及 Flash 数据段提取、RAM 初始化数据加载地址处理、BSS 排除和非法地址拒绝；验证无调试信息的合法 ELF 仍可烧录。
- GDB 与 Cortex-Debug 均能完成基本在线调试流程。
- 浏览器及命令行可读取 RTT / UART 日志。
- 验证 RTT / UART 原始字节透传，以及客户端 JustFloat / CSV 解析和绘图，包括跨网络分块的数据。
- 验证 JustFloat 帧数值个数配置、无表头 CSV 的逗号分列与 LF / CRLF、序号及配置频率时间轴、暂停显示和曲线显隐，以及 CSV / 文本导出和浏览器配置保存。
- 验证每个数据通道在 1 kHz 下保留最近 10 分钟共 600,000 组采样、超限淘汰最旧数据，以及绘图降采样不减少缓冲和 CSV 导出中的原始采样。
- 验证各通道仅承担数据或日志一种用途，以及不同通道的数据和日志同时传输。
- 分别验证地址 + 类型配置和 ELF 变量名选择，在目标持续运行时采样，并记录实际采样率、数据丢失及目标时序影响。
- 验证全局及静态变量选择，以及数组和结构体展开。
- 验证 DWARF 4 / 5、整数 / 浮点 / 枚举、重名静态变量按文件区分、指针仅显示地址、不可定位变量提示，以及烧录和复位后的客户端 ELF 绑定行为。
- 验证日志每通道 1 MiB 上限、最旧内容淘汰及当前缓冲文本导出。
- 验证单客户端调试控制与多客户端观测，以及烧录期间 RTT / 内存采样暂停、UART 日志持续接收。
- 验证网页 / API 与 GDB 控制权互斥，单个 RAM 采样器由控制者配置且可被控制者与已连接的只读观察者订阅。
- 验证周期观测拒绝非允许 RAM 范围，烧录或复位后旧地址采样不会自动恢复，客户端确认固件匹配后可重新创建。
- 验证调试与观测同时使用，以及断网、目标复位和连接恢复时的行为。
- 验证无租约和续租机制时的控制权互斥、控制权失效后的排队操作取消及烧录断线后安全停止。
- 验证 GDB 长时间停在断点不丢失控制权，异常连接检测后释放控制权且不改变目标运行状态。
- 验证正常关闭立即释放、WebSocket / GDB 异常断线检测约 30 秒的目标，以及显式 detach 后目标继续运行、原连接不能再次控制。
- 验证 HTTP / WS 无需登录或 Token 即可访问，GDB 无需网页预先开放即可连接，同时仍遵守单控制者互斥。
- 验证 RTT 最后订阅者离开 5 秒后停采、500 毫秒失败重试及 10 秒恢复窗口，以及复位、烧录、固定地址确认和新流切换策略。
- 验证 RTT 优先使用客户端 ELF 符号地址、无符号时有界 RAM 搜索、手动地址及范围配置、控制块与缓冲区范围校验，以及烧录后从新 ELF 重新配置地址。
- 验证单通道与未配置第二通道、只选择指定通道、缓冲区回绕、地址/长度变化后的重绑定、每来源独立发送槽，以及复位/烧录后的运行状态门控。
- 验证主动断开不执行继续/复位动作、重复断开不访问已释放目标、失败保留引用并更新代次，以及原有 GDB 显式 detach 继续运行路径。
- 验证同 ID 同正文重放不再次执行、冲突及进行中拒绝、失去控制权不能重放、缓存满时不执行、连接清理，以及最多 32 段的上传指纹日志阻止重复擦写。
- 验证客户端本地保存软件参数、设备重启后恢复默认值，以及只有控制者能够向设备应用配置。
- 验证 AP 初始密码 `magiclink`、MAC 末 6 位短 ID、HTTP / WS 端口 80 及 GDB 端口 3333，以及按设备保存和 JSON 导入 / 导出的配置内容边界。
- 验证资源上限公布及超限拒绝，包括 2 个 RTT 上行通道、1 个控制者及 3 个观察者、32 个内存范围及每轮 1 KiB 限制。
- 验证 control / observe 连接模式、控制连接同时订阅数据、HTTP 连接 ID 检查、占用时拒绝其他控制连接，以及断开后旧 ID 失效。
- 验证 hello v1 首消息及响应、握手前拒绝订阅、版本或消息错误时关闭，以及观察连接 ID 不可用于控制。

## 待讨论

1. 首块 F407 目标板的完整型号、Flash 容量及测试固件；具体硬件型号后续确定。
2. ESP32-S3 开发板型号、接线与电气方案；具体硬件型号后续确定。
3. Black Magic Debug 验证结果、上游版本、移植方案及具体项目许可证。
4. 绘图实际显示点数，以及共用 API v1 草案的评审与冻结；数据保留目标已确定为每通道 1 kHz 下最近 10 分钟，日志为每通道 1 MiB。
5. 客户端 ELF / DWARF 解析库验证，以及固件匹配验证方式；DWARF 版本和变量类型范围已确定。
6. RTT / UART 等设备缓冲大小、实际采样率和日志吞吐量；烧录缓冲、首版通道数、客户端数、内存读取上限及客户端历史保留需求已确定。
7. 保活参数及 RTT 搜索吞吐实测、恢复网络按键时序及客户端会话配置边界；RTT 搜索和服务接入已实现，WebSocket hello 格式、RTT 定位顺序、STA MAC 短 ID、AP 默认值和服务端口已确定。
8. 外部工具调用示例及后续功能实现细节；流式烧录 4 KiB 缓冲、30 秒等待超时、单段顺序接收及结束后释放已确定。

## 下一阶段

现成 BMP / Farpatch 移植版已接入目标控制、内存访问、流式烧录、RTT 和主动断开。下一步在确定开发板及接线后，验证真实目标连接、运行控制、内存访问及 GDB 烧录路径，并进行完整网页和数据服务联调。首轮 ESP32 板级验证已完成，F407 连接、RAM 读取、RTT 和重复断开已通过；详见 [上板验证记录](docs/board-validation-2026-11-15.md)。

## 技术参考

- [Cortex-Debug 调试配置属性](https://github.com/Marus/cortex-debug/blob/master/debug_attributes.md)：外部 GDB Server 接入方式。
- [SEGGER RTT](https://kb.segger.com/RTT)：控制块、缓冲区及后台内存访问机制。
- [ESP-IDF Wi-Fi API](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/network/esp_wifi.html)：AP / STA 模式。
- [Black Magic Debug](https://black-magic.org/)：探针端 GDB 服务与目标控制路线。
- [Black Magic Debug 上游](https://codeberg.org/blackmagic-debug/blackmagic)：选取版本时核对当前代码及许可证；原 GitHub 仓库已归档并指向该地址。
- [ESP32 Black Magic 参考移植](https://github.com/Ebiroll/esp32_blackmagic)：仅作为移植参考。
- [Farpatch](https://github.com/farpatch/farpatch)：当前复用的 ESP32 BMP 平台移植来源，固定提交见第三方来源记录。
- [OpenOCD 调试适配器文档](https://www.openocd.org/doc/html/Debug-Adapter-Configuration.html)：CMSIS-DAP TCP 备选路线。
- [svelteesp32](https://github.com/BCsabaEngine/svelteesp32)：静态网页资源打包，提供原生 ESP-IDF 输出模式。

上述资料用于后续设计参考，不构成当前功能或性能已验证的声明。

角色握手回归：`python components/magiclink_services/tests/exclusive_hello_test.py`；观察者席位释放与 `target_execution` 门控回归：`python components/magiclink_services/tests/observer_lifecycle_test.py`；所有权释放、GDB / WS 互斥及维护门控回归：`python components/magiclink_ota/tests/maintenance_test.py`。角色、维护事件和运行态查询的新增边界与剩余硬件验证见 [第一版交付说明](docs/first-version-2026-12-18.md)。

终端的日志与绘图为独立实例：`createTerminalModule(session, config)` 创建独立状态，`Log.svelte` / `Plot.svelte` 接收 `module` 组合渲染；实例通过 `dispose()` 释放。显示配置可添加、移除并配置多个实例，各自保留解析器、缓冲、暂停状态和画布。共享数据源只在最后一个订阅实例离开后取消订阅。配置变更在点击订阅后应用，切换工作区保留实例。
