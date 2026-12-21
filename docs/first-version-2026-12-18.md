# 第一版交付说明（2026-12-18）

本文记录“确实还缺的功能”第一版增量做了什么、怎么验证、还差什么。这里的“第一版”是**可交付的软件增量**，不是“全部硬件已验证”的终版声明。

基线：2026-12-18 上一轮软件收尾提交 `f98a7db`（见 `docs/software-verification-2026-12-17.md` 与当日交付补丁）。本版只处理上一轮复核后仍确实缺失的三项：只读观察者、升级维护事件、真实目标运行状态；不重写已经通过验证的 OTA、烧录、RTT、采样和去重主流程。

## 1. 本版新增

### 1.1 只读观察者（后端准入 + 网页自动回退）

- WebSocket hello v1 新增可选 `role`：省略或 `"control"` 申请唯一控制权，`"observer"` 申请只读观察席。成功响应带 `"role"`，以及该连接自己的 `connection_id`。
- 资源上限：1 个控制席位（WebSocket 控制者或 GDB 共用）+ 最多 3 个只读观察者，共最多 4 个 WebSocket 会话。控制席位被占用时，申请控制返回 `connection_busy`；观察席位满时，申请观察者也返回 `connection_busy`。GDB 占用控制席位时，观察者仍可加入。
- 观察者只能查询和订阅（UART/RTT/内存采样等只读 WS 订阅），不能做修改类 HTTP 请求、烧录、OTA、暂停/继续/复位等控制操作；用其他连接的 `connection_id` 也不通过 HTTP 控权检查。成功获取控制的客户端仍走原来的 `X-MagicLink-Connection` 校验。
- 会话生命周期：`observer_count` 只在成功完成 `observer` hello 时增加，在 `session_free` 释放该会话时减一。观察者离开不影响控制者、控制权和共享采样器；控制者离开释放控制权、停止其共享采样器并清掉内存采样订阅，广播带 `connection_id` 的 `control.changed`，只读观察者保持原角色，**不会自动升级**，需要重新连接才能再申请控制权。未完成 hello 的 WebSocket 不影响计数。
- `/capabilities` 更新为 `max_connections: 4`、`max_controllers: 1`、`max_observers: 3`、`exclusive_connection: false`、`observer_role: true`，并声明前端可据此协商；旧客户端不发 `role` 仍然申请控制权，兼容原行为。
- 网页 `session.svelte.ts`：连接时优先申请控制者；收到 `connection_busy` 时自动断开并以观察者重试一次。`control` 或 `observer` 都进入已连接状态，但 UI 明确显示“只读观察”而非“可控”；观察者写操作会在前端以 `read_only` 拒绝，避免误以为已下发；该前端保护不是安全边界，真正拒绝在设备端。
- 相关文件：`components/magiclink_services/magiclink_services.c`、`components/magiclink_services/tests/exclusive_hello_test.py`，以及 `web/src/lib/session.svelte.ts`、`web/src/lib/components/Connection.svelte`、`web/src/routes/+layout.svelte`、`web/src/lib/panels/Flash.svelte`、`web/src/lib/panels/Status.svelte`。

### 1.2 升级维护事件

- `magiclink_debug` 维护入口增加可选状态回调：`maintenance_begin` 真正从无到有获得维护租约后回调 `true`，`maintenance_end` 真正释放后回调 `false`；重复 begin/end 和失败分支不会虚报。
- services 注册回调并向已连接 WebSocket 广播文本事件：
  `{"event":"maintenance.state","data":{"active":true|false}}`。
- RTT 轮询循环和内存采样循环检测维护状态：升级维护期间暂停，维护结束按原配置继续；UART 接收不受该门控影响。若升级最后复位 ESP32，本连接直接断开，不能假定一定收到 `active:false`；重连后以 HTTP `/status` 的 `maintenance` 和 OTA 查询为准。
- `/capabilities` 新增 `maintenance_events: true`；`docs/api.md` 和 README 的事件表更新。
- 相关文件：`components/magiclink_debug/include/magiclink_debug.h`、`components/magiclink_debug/magiclink_debug.c`、`components/magiclink_services/magiclink_services.c`、`components/magiclink_ota/tests/maintenance_test.py`。

### 1.3 真实目标运行状态 `target_execution`

- 原因：旧 `/status` 只有 `target_state`（connected 等），网页把 connected 直接显示或当成“已连接运行”，既可能把暂停/断点误报成运行，也会在 GDB、升级维护或烧录期间用服务执行器查询目标而干扰调试。运行态不能由连接态推断。
- `/status` 和 `target.state` 新增字段 `target_execution`，取值：
  `unavailable`（后端不可用）、`disconnected`（没有目标连接）、`unknown`（保守未知）、`running`、`halted`。
- 实现：仅当后端可用、目标已连接、当前控制权属于 WebSocket 控制者且没有维护/烧录活动时，才通过统一目标执行器安全询问目标运行态（`magiclink_debug_running`）；查询失败返回 `unknown`。GDB 持有控制权、控制权已释放、维护/烧录活动或尚未完成升级的窗口一律 `unknown`，不冒险并发访问 SWD。烧录与维护期间已有运动状态由执行器前面串行化，本查询只对允许的 WebSocket 控制者开放。
- `/capabilities` 新增 `target_execution_query: true`。
- 网页 Status 面板用 `target_execution` 显示“运行中 / 已暂停 / 状态未知 / 已断开”等，不再由 `target_state: connected` 推断运行；Flash 的烧录后检查也优先用 `target_execution === 'running'` 判断。`control.changed` 与 `target.state` 刷新保留。
- 相关文件：`components/magiclink_debug/magiclink_debug.c`、`components/magiclink_services/magiclink_services.c`、`web/src/lib/session.svelte.ts`、`web/src/lib/panels/Status.svelte`、`web/src/lib/panels/Flash.svelte`。

### 1.4 可重复的主机回归与文档

- 新增 `components/magiclink_services/tests/observer_lifecycle_test.py`：从生产源码提取真实 `target_execution` 与 `session_free`，用 stub 验证真实计数与门控逻辑：
  - `target_execution` 五条路径：后端不可用、目标断开、GDB/未持有控制权、维护/烧录活动均不调用目标执行器；WebSocket 控制者运行时分别得到 `running` / `halted`，查询失败为 `unknown`。
  - 控制者释放：只移除自身、释放控制权、停止其采样器并清内存订阅、广播 `stream.ended` / `sampler.state(stopped)` / `control.changed(released)`；观察者席位保留。
  - 观察者释放：只减一次观察计数，不释放控制权、不触碰采样器、不广播控制事件；随后新控制者可正常工作。
  - 未 hello 的连接不做观察计数，也不释放别人的控制权。
- 更新 `docs/api.md`（角色、hello、capabilities、status、事件、已知边界）、`README.md`（角色/观察者语义、事件、验收与测试命令）以及本说明。

## 2. 本轮验证记录

环境：Windows；Python 3.9.5；GCC 16.2.0（MinGW-w64）；Node v24.22.3。Web 依赖通过工作副本中的 `node_modules` 目录联接复用随附完整包。

### 2.1 已执行并通过

| 检查 | 结果 |
| --- | --- |
| `python components/magiclink_services/tests/exclusive_hello_test.py` | 通过：默认控制、三个观察者、满员/忙碌、GDB/烧录时观察者准入、版本/角色校验 |
| `python components/magiclink_services/tests/observer_lifecycle_test.py` | 通过：观察者计数释放、控制权不自动转移、采样器清理、运行态门控 |
| `python components/magiclink_services/tests/mutation_wrapper_test.py` | 通过：生产 mutation wrapper |
| `python components/magiclink_services/tests/rtt_lifecycle_test.py` | 通过：生产 RTT 生命周期 |
| `python components/magiclink_ota/tests/boot_test.py` | 通过：5 个确认/回滚场景 |
| `python components/magiclink_ota/tests/maintenance_test.py` | 通过：维护准入、排空、烧录独占与断线 |
| `python components/magiclink_ota/tests/worker_test.py` | 通过：15 个成功/故障场景 |
| 网页单元测试（Vitest） | 23 通过 |
| `svelte-check` | 0 errors，0 warnings |
| `vite build`（adapter-static） | 通过，重建 site/dist |
| `svelteesp32` 重新生成 `components/magiclink_web/svelteesp32.h` | 通过，22 个文件，产物头文件约 411 kB |

注意：`exclusive_hello_test.py`、`mutation_wrapper_test.py`、`rtt_lifecycle_test.py`、`maintenance_test.py` 等是从生产 C 源码抽取相关函数，用主机 GCC + mock 编译运行，**不等于 ESP-IDF 目标交叉编译或真机运行**。

### 2.2 本轮没有做、因此不能声称已验证

- 没有接 ESP32-S3 或 STM32F407；没有烧录本版固件，没有串口日志、真实 WebSocket 并发、GDB 或 OTA 实测。上一轮文档中的实机记录属于上次构建（不含本版增量），不能替代本次验收。
- 没有运行 `idf.py build` / ESP-IDF 交叉编译；本版 C 改动只经过主机片段回归，首次进入 IDF 环境应完整编译确认，不排除宏/类型/告警层面的集成问题。
- 没有对新增前端行为跑真实浏览器 E2E：自动回退观察者、只读横幅/按钮、观察者下的面板刷新只做了静态检查、类型检查、单测与生产构建。
- `observer_lifecycle_test.py` 的观察者计数和 `target_execution` 用的是生产函数源码 + stub 的外设/任务替换，不覆盖真实 lwIP 并发、定时器中断、socket 回调重入或 IDF 定时行为。

## 3. 剩余工作量（按优先级）

### P0：必须的首次上板验证（需要 ESP32 + STM32 实物）

1. 在 ESP-IDF 环境完整构建并烧录本版到 ESP32-S3；确认启动、AP/网页、原有控制台功能不回归。
2. 观察者验收：
   - 一个浏览器控制，另开 1/2/3 个观察者标签或客户端，确认真实并发下都收到 `hello role:"observer"` 与独立 `connection_id`；第 4 个观察者被 `connection_busy` 拒绝；新控制者在已有控制者时被拒绝并由本版网页自动回退成观察者。
   - 观察者能看状态、订阅已有采样/RTT/UART，所有写 HTTP 请求在设备端被拒，不出现半执行或状态变化。
   - 观察者关闭后席位确实回收、可重新加入；控制者关闭后观察者仍只读、不自动变成控制者、其采样被停止/内存订阅清掉，`control.changed`/`stream.ended`/`sampler.state` 事件可被真实 WS 观察到。
   - GDB 占用时观察者仍可加入；观察者存在时 GDB 仍能正常连接/调试，互斥不回归。
3. `target_execution` 验收：用真实 F407 检查运行、断点暂停、halt/continue、复位后分别报告 `running` / `halted` / 过渡期 `unknown`；GDB 持有、烧录中、升级维护中必须是 `unknown`，且不打断正在进行的 GDB 调试或烧录；网页状态/Flash 完成后提示与实际一致。
4. 维护事件验收：通过真实 OTA 上传触发 `maintenance.state active true/false`；期间 RTT 轮询/内存采样确实暂停且 UART 接收继续，维护结束（失败或成功但未重启）恢复；升级最终复位时按设计直接断线，重连后状态正确。
5. 长稳与吞吐：并发观察者订阅、1 kHz 采样、RTT/UART 一段时间，检查丢帧、内存、连接关闭后的计数和句柄回收（首版 3 观察者上限下反复进出至少数十次）。

### P1：后续增强与需产品确认的缺口

- OTA 主链路此前主要是主机测试，真实设备上的完整 OTA（含失败回滚、重启确认、维护期间任务交互）仍要纳入整机验收。
- UART 端到端、STA 联网、AP+STA 并发、断电保留、物理按键恢复、配网等仍按 `docs/handoff-2026-12-17.md` 的未验证清单推进，需要路由器和硬件条件。
- 真实浏览器完整 E2E 自动化（观察者回退、只读 UI、重连状态）、烧录后确认与采样重建全链路、全量 DWARF/数组结构体展开、长时间 1 kHz 与资源上限压测。
- 性能/SDK 资源占用、栈高水位、最大 WS 帧与并发观察者时的广播背压需在 IDF 目标上量测。主机 stub 不能给出结论。
- 设备级维护协议/错误码/采样器更多配置、重名静态变量等边界问题按原 README 的验收表逐项处理。

### 明确不在本版（之前约定“故意不做/后续再说”的范围）

以下不是本版遗漏或 bug，第一版未承诺：独立 CLI 工具/命令行客户端、应用层认证/账号/HTTPS/TLS、AP 密码/配网管理增强、UART 发送/透传与任意 RTT 下行通道写入、协议自动识别、触发采样、历史事件回放、客户端参数本地持久化/JSON 导入导出、装车后的电机/舵机诊断，以及超过既定上限的目标数/UART 数/RTT 上行通道/采样范围/观察者数量。需要时另立需求和验收，不与本版混做。

## 4. 结论

本版把“多种角色并发使用”和“升级/运行态可信展示”这两类确实缺失的软件能力，从只有设计/文档推进到了**可构建、可做主机回归、前端可见**的第一版。现在最需要的不是继续扩功能，而是拿出 ESP32-S3 + STM32F407 按上面 P0 做真实设备验收；通过后再决定 P1 的优先级和“故意不做”功能拆到哪个版本。
