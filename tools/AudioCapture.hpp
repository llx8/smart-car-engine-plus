#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// ── 音频采集（--asr 模式，BUILD_ASR=ON 时编译） ──
// wav 文件输入 + 麦克风流式采集（PulseAudio simple API；
// WSL2 经 WSLg PulseServer 用宿主机麦克风，Linux/板端用默认音频源，
// 板端亦可改 ALSA——采集后统一转 16kHz 单声道 s16 PCM 喂 Vosk，路径一致）。
class AudioCapture {
public:
    // 加载 wav（16bit PCM，任意采样率/声道数），统一转为 16kHz 单声道 s16le。
    // 其他格式（8bit/float/mp3 等）报错并提示用 ffmpeg 转换。
    static bool loadWav(const std::string& path, std::vector<int16_t>& pcm,
                        std::string& err);

    // 麦克风流式采集：每 100ms 重采样出一批 16kHz PCM 回调给调用方。
    // 回调返回 false（如 Vosk 端点检测判定说完）或到达 maxSeconds 时停止。
    // 音频服务器取 PULSE_SERVER 环境变量（WSL2 设为 unix:/mnt/wslg/PulseServer）。
    // 仅编译时定义 BUILD_ASR_MIC 且链接 libpulse-simple 可用。
    using ChunkCallback = std::function<bool(const int16_t* data, size_t n)>;
    static bool captureMicStream(int maxSeconds, const ChunkCallback& cb,
                                 std::string& err);
};
