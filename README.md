# Smart Car Engine Plus

基于 CAN 总线的智能车载中控与诊断系统。

## 架构概览

```
CAN 模拟器 → vcan0 → car_core → 共享内存 → Qt 仪表盘
                               → Unix socket → actuator_srv
                               → SQLite (DTC 日志)

car_ai（离线优先语音车控）:
  语音(--asr, Vosk) / 文本(stdin)
    → IntentParser 本地意图解析 ──命中──→ UDS 执行（断网可用，<10ms）
              └─ 未命中 → 自建 LLM 云端兜底（Qwen2.5-7B-W4A16 + vLLM @ AutoDL，
                  SSH 隧道 localhost:8000，OpenAI 兼容）→ UDS 执行
              → 统一经 car_core SAFETY_BLOCK 安全拦截
```

多进程架构，AF_UNIX SOCK_SEQPACKET 通信，高频仪表数据通过共享内存 + eventfd 推送。

## 里程碑

| 阶段 | 内容 | 状态 |
| ------ | ------ | ------ |
| M1 | CAN 驱动 + 基础仪表盘 | ✅ 已完成 |
| M2 | 完整仪表 + DTC 诊断 + AI 语音 | ✅ 已完成 |
| M3 | DTC 完整闭环 + 看门狗 | ✅ 已完成 |
| M4 | 离线优先语音车控（Vosk ASR + 本地意图解析 + 云端兜底） | ✅ 已完成，见 `docs/plans/m4-offline-voice-control.md` |
| M5 | 云端换自建 LLM 推理服务（Qwen2.5-7B W4A16 量化 + vLLM，替代 DeepSeek API） | ✅ 已完成，见 `docs/plans/m5-llm-inference-service.md` |

## 构建

```bash
./scripts/build.sh           # Debug
./scripts/build.sh Release   # Release
```

## 依赖

- CMake 3.16+, C++17
- Qt 5.15+（仪表盘）
- spdlog, SQLite3, nlohmann/json, libcurl
- Linux CAN 模块（vcan0）
- 云端 LLM：自建 vLLM 服务（AutoDL RTX 3080 + Qwen2.5-7B-W4A16），前置 `./scripts/llm_tunnel.sh` 建 SSH 隧道；依赖 `sshpass`

## 快速开始（M5 云端链路）

```bash
./scripts/llm_tunnel.sh            # 建 SSH 隧道（密码存 ~/.autodl_ssh_pass，600 权限）
curl http://localhost:8000/health  # 验证服务可达
./scripts/build.sh                 # 构建
./build/tools/car_ai               # 交互模式：本地意图直接执行，开放指令走云端 7B
```

## 后续扩展

| 方向 |
| ------ |
| OTA 固件升级 | 模拟 ECU 远程升级——版本检查→差分下载→校验→A/B 分区切换 |
| 麦克风实时 ASR | M4 已支持 wav 语音输入；板端接 ALSA 麦克风实现实时语音（AudioCapture 扩展） |
| 车云协同 | 车载数据 TLV 编码 → 边缘网关 → MQTT 上云 |
| CAN 硬件验证 | 用 RK3588 CAN 控制器替代 vcan0，示波器抓波形 |
| 多屏联动 | 仪表盘（QPainter 自绘）+ 中控大屏（QML 触控） |
