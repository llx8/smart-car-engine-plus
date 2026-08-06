#include "AudioCapture.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>

#ifdef BUILD_ASR_MIC
#include <pulse/simple.h>
#include <pulse/error.h>
#endif

namespace {

uint16_t rd16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

uint32_t rd32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8)
         | (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

// 线性插值重采样到 16kHz（车控指令短句，线性插值足够；
// 高保真场景可换 libsamplerate，本期不引入额外依赖）
void resampleTo16k(const int16_t* src, size_t frames, uint32_t rate,
                   std::vector<int16_t>& out) {
    const double ratio = static_cast<double>(rate) / 16000.0;
    size_t outN = static_cast<size_t>(frames / ratio);
    out.resize(outN);
    for (size_t i = 0; i < outN; ++i) {
        double srcPos = i * ratio;
        size_t j      = static_cast<size_t>(srcPos);
        double frac   = srcPos - j;
        float a = static_cast<float>(src[j]);
        float b = (j + 1 < frames) ? static_cast<float>(src[j + 1]) : a;
        out[i] = static_cast<int16_t>(a + (b - a) * frac);
    }
}

}  // namespace

bool AudioCapture::loadWav(const std::string& path, std::vector<int16_t>& pcm,
                           std::string& err) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        err = "无法打开文件: " + path;
        return false;
    }
    std::vector<uint8_t> buf((std::istreambuf_iterator<char>(f)),
                             std::istreambuf_iterator<char>());
    if (buf.size() < 44 || std::memcmp(buf.data(), "RIFF", 4) != 0
        || std::memcmp(buf.data() + 8, "WAVE", 4) != 0) {
        err = "不是有效的 wav 文件";
        return false;
    }

    // 遍历 RIFF chunk，找 fmt 和 data
    uint16_t fmt = 0, channels = 0, bits = 0;
    uint32_t rate = 0;
    const uint8_t* data = nullptr;
    size_t dataLen = 0;
    for (size_t off = 12; off + 8 <= buf.size();) {
        const uint8_t* ch = buf.data() + off;
        uint32_t sz = rd32(ch + 4);
        if (std::memcmp(ch, "fmt ", 4) == 0 && sz >= 16) {
            fmt      = rd16(ch + 8);
            channels = rd16(ch + 10);
            rate     = rd32(ch + 12);
            bits     = rd16(ch + 22);
        } else if (std::memcmp(ch, "data", 4) == 0) {
            data    = ch + 8;
            dataLen = std::min<size_t>(sz, buf.size() - off - 8);
        }
        off += 8 + sz + (sz & 1);  // chunk 按 2 字节对齐
    }

    if (!data || fmt != 1 || bits != 16 || channels < 1 || rate == 0) {
        err = "仅支持 16bit PCM wav（可用 ffmpeg -i in -ar 16000 -ac 1 out.wav 转换）";
        return false;
    }

    // 多声道 → 单声道（s16 平均）
    size_t frames = dataLen / (2 * channels);
    std::vector<int16_t> mono(frames);
    for (size_t i = 0; i < frames; ++i) {
        int32_t sum = 0;
        for (int c = 0; c < channels; ++c) {
            const uint8_t* s = data + (i * channels + c) * 2;
            sum += static_cast<int16_t>(s[0] | (s[1] << 8));
        }
        mono[i] = static_cast<int16_t>(sum / channels);
    }

    resampleTo16k(mono.data(), frames, rate, pcm);
    return true;
}

bool AudioCapture::captureMicStream(int maxSeconds, const ChunkCallback& cb,
                                    std::string& err) {
#ifdef BUILD_ASR_MIC
    if (maxSeconds <= 0 || maxSeconds > 60) {
        err = "采集时长上限需在 1-60 秒之间";
        return false;
    }
    const uint32_t rate = 44100;  // WSLg RDPSource 原生为 44.1kHz s16 mono
    pa_sample_spec ss{};
    ss.format   = PA_SAMPLE_S16LE;
    ss.rate     = rate;
    ss.channels = 1;

    int paErr = 0;
    pa_simple* s = pa_simple_new(nullptr,  // 服务器：PULSE_SERVER 环境变量或默认
                                 "car_ai", PA_STREAM_RECORD,
                                 nullptr,  // 默认设备（WSLg = RDPSource）
                                 "asr", &ss, nullptr, nullptr, &paErr);
    if (!s) {
        err = std::string("麦克风打开失败: ") + pa_strerror(paErr)
            + "（WSL2 请先 export PULSE_SERVER=unix:/mnt/wslg/PulseServer）";
        return false;
    }

    const size_t chunkRaw = rate / 10;  // 100ms 一批
    std::vector<int16_t> raw(chunkRaw);
    std::vector<int16_t> pcm16k;
    int chunks = maxSeconds * 10;
    for (int i = 0; i < chunks; ++i) {
        if (pa_simple_read(s, raw.data(), chunkRaw * 2, &paErr) < 0) {
            pa_simple_free(s);
            err = std::string("麦克风读取失败: ") + pa_strerror(paErr);
            return false;
        }
        resampleTo16k(raw.data(), chunkRaw, rate, pcm16k);
        if (!cb(pcm16k.data(), pcm16k.size())) break;  // 端点检测：说完即停
    }
    pa_simple_free(s);
    return true;
#else
    (void)maxSeconds; (void)cb;
    err = "麦克风支持未编译（需要 libpulse-simple）";
    return false;
#endif
}
