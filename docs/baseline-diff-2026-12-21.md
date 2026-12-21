# 基线差异记录（2026-12-21）

本文件记录选定基线 `master = 4bd1522f0f14af90a9b837c274d1d41a2ec954fb` 与本地旧工作区 `old workspace Mocen_magiclink/magiclink` 的差异，作为合并/归档记录。

## 结论

- 后续基线：4bd1522（从 `handoff-package-2026-12-17.zip` 的 source 归档中恢复，并新建干净工作区 `MagicLink-final-2026-12-21`）。
- 本地 `Mocen_magiclink\magiclink` 不是 4bd1522 的原样副本，两者功能集合不同。
- 原 `_tmp2\applytest2` 中 6 个 `.rej` 冲突是“把交付版补丁回本地旧工作区”的未完成尝试留下的；在选定 4bd1522 为准并新建干净工作区后，这些冲突不再需要逐个解决。

## 本地旧工作区独有的文件（不在 4bd1522 基线内）

- `web/src/flashtool.ts`
- `web/src/recording.ts`
- `web/src/watch.ts`
- `web/src/lib/panels/FlashCompare.svelte`
- `web/src/lib/panels/Recording.svelte`
- `web/src/lib/panels/Watch.svelte`
- `web/src/routes/flash/`、`web/src/routes/settings/`、`web/src/routes/update/`
- `web/test/flashtool.test.ts`、`web/test/recording.test.ts`、`web/test/watch.test.ts`
- `main/rom_sched_ptr.c`（已作为本地构建修补带回新基线）
- `components/magiclink_services/tests/pre_hello_test.py`

这些功能（会话录制/回放 .mllog、Watch 表达式观测、Flash 回读对比等）不在 4bd1522 中；后续若仍需要，应另排需求或单独合并到新基线。

## 交付版 4bd1522 独有的文件（本地旧工作区没有）

- `components/magiclink_services/tests/observer_lifecycle_test.py`
- `docs/first-version-2026-12-18.md`
- `docs/software-verification-2026-12-17.md`

## 同名但内容不同的关键文件（合计 486 个，其中关键项如下）

- `components/magiclink_services/magiclink_services.c`（观察者、维护事件、target_execution、单飞防连点）
- `web/src/lib/session.svelte.ts`（观察者自动回退、actionBusy 单飞、只读拦截）
- `web/src/routes/+layout.svelte`（维护提示、只读观察者横幅）
- `web/src/routes/+page.svelte`（移除本地 Watch/Recording 入口）
- `web/src/lib/panels/Status.svelte`（target_execution 显示）
- `web/src/lib/panels/Flash.svelte`（烧录后检查优先用 target_execution === 'running'）
- `docs/api.md`、`README.md`（观察者/维护事件/target_execution 说明）
- `components/magiclink_web/svelteesp32.h`（随 web 构建更新）
- `CMakeLists.txt`、`main/CMakeLists.txt`（本地已有 rom_sched_ptr 链接修补，已带回新基线）
- `sdkconfig.defaults`（本地有 WiFi 远程禁用与缓冲配置，已带回新基线）

## 带回 4bd1522 新基线的三项本地构建修补

1. `main/rom_sched_ptr.c`（定义 `void *Basic11BGSched_ptr;`）。
2. `main/CMakeLists.txt` 加入 `"rom_sched_ptr.c"`。
3. 根 `CMakeLists.txt` 加入 `target_link_options(${CMAKE_PROJECT_NAME}.elf PRIVATE "-Wl,-u,Basic11BGSched_ptr")`。
4. `sdkconfig.defaults` 加入 `CONFIG_ESP_WIFI_REMOTE_ENABLED=n`、`# CONFIG_ESP_WIFI_REMOTE_IN_IDF is not set` 及 WiFi 缓冲配置。

## 旧冲突文件（不再需要逐个解决，仅作历史记录）

`_tmp2\applytest2\` 下：

- `README.md`
- `components\magiclink_services\magiclink_services.c`
- `components\magiclink_web\svelteesp32.h`
- `docs\api.md`
- `web\src\lib\session.svelte.ts`
- `web\src\lib\panels\Status.svelte`
