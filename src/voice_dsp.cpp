#include "common.hpp"
#include <pulse/simple.h>
#include <pulse/error.h>
#include <cmath>
#include <vector>
#include <thread>
#include <chrono>
#include <algorithm>

static inline float hermite_interp(float xm1, float x0, float x1, float x2, float t) {
    float c1 = 0.5f * (x1 - xm1);
    float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
    float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
    return ((c3 * t + c2) * t + c1) * t + x0;
}

void voice_dsp_worker() {
    pa_sample_spec ss_in{PA_SAMPLE_FLOAT32LE, 48000, 1};
    pa_sample_spec ss_out{PA_SAMPLE_FLOAT32LE, 48000, 2};
    pa_buffer_attr ba_in{(uint32_t)-1, 0, 0, 0, 256 * sizeof(float)};
    pa_buffer_attr ba_out{1024 * sizeof(float) * 2, (uint32_t)-1, 512 * sizeof(float) * 2, (uint32_t)-1, (uint32_t)-1};

    const size_t RING_SIZE = 16384;
    const size_t RING_MASK = RING_SIZE - 1;
    std::vector<float> ring(RING_SIZE, 0.0f);
    size_t write_pos = 4096;
    double read_pos = 2048.0;
    float robot_phase = 0.0f;
    float smooth_pitch = 1.0f;
    float smooth_gain = 1.0f;
    float gate_env = 1.0f;
    float dc_prev_in = 0.0f;
    float dc_prev_out = 0.0f;
    const float PI = 3.14159265f;

    while (g_running.load()) {
        std::string cur_mic;
        {
            MutexLock lk(g_mic_mtx);
            cur_mic = g_selected_mic;
        }
        g_mic_restart_req.store(false);

        int err_in = 0, err_out = 0, err_mon = 0;
        const char* dev_cstr = (cur_mic.empty() || cur_mic == "@DEFAULT_SOURCE@" || cur_mic.rfind("hw:", 0) == 0) ? nullptr : cur_mic.c_str();

        pa_simple* s_in = pa_simple_new(nullptr, "SonomixMicIn", PA_STREAM_RECORD, dev_cstr, "MicCapture", &ss_in, nullptr, &ba_in, &err_in);
        if (!s_in && dev_cstr != nullptr) {
            s_in = pa_simple_new(nullptr, "SonomixMicIn", PA_STREAM_RECORD, nullptr, "MicCapture", &ss_in, nullptr, &ba_in, &err_in);
        }

        pa_simple* s_out = pa_simple_new(nullptr, "SonomixVoiceOut", PA_STREAM_PLAYBACK, "SonomixSink", "VirtualMicMix", &ss_out, nullptr, &ba_out, &err_out);
        pa_simple* s_mon = nullptr;

        if (!s_in || !s_out) {
            if (s_in) pa_simple_free(s_in);
            if (s_out) pa_simple_free(s_out);
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            continue;
        }

        const size_t FRAMES = 256;
        std::vector<float> in_buf(FRAMES, 0.0f);
        std::vector<float> out_buf(FRAMES * 2, 0.0f);

        while (g_running.load() && !g_mic_restart_req.load()) {
            int r_err = 0;
            if (pa_simple_read(s_in, in_buf.data(), in_buf.size() * sizeof(float), &r_err) < 0) break;

            if (g_real_mic_muted.load()) {
                std::fill(out_buf.begin(), out_buf.end(), 0.0f);
            } else {
                float target_pitch = std::clamp(g_voice_pitch.load(), 0.45f, 2.2f);
                int effect = g_voice_effect.load();
                float target_gain = std::clamp(g_voice_gain.load(), 0.0f, 3.0f);
                bool gate = g_noise_gate.load();

                for (size_t i = 0; i < FRAMES; ++i) {
                    // Плавное сглаживание параметров (убирает щелчки при движении ползунков)
                    smooth_pitch += 0.005f * (target_pitch - smooth_pitch);
                    smooth_gain += 0.005f * (target_gain - smooth_gain);

                    // Фильтр постоянного смещения (DC-blocker убирает низкочастотный гул и щелчки)
                    float raw_s = in_buf.at(i);
                    float s = raw_s - dc_prev_in + 0.995f * dc_prev_out;
                    dc_prev_in = raw_s;
                    dc_prev_out = s;

                    // Плавный Noise Gate с огибающей (без резкого обрубания слов)
                    if (gate) {
                        float target_env = (std::fabs(s) < 0.009f) ? 0.0f : 1.0f;
                        float coeff = (target_env > gate_env) ? 0.08f : 0.002f;
                        gate_env += coeff * (target_env - gate_env);
                        s *= gate_env;
                    }

                    ring.at(write_pos & RING_MASK) = s;
                    write_pos++;

                    size_t idx0 = (size_t)read_pos;
                    float frac = (float)(read_pos - (double)idx0);
                    float y = hermite_interp(
                        ring.at((idx0 - 1) & RING_MASK),
                        ring.at(idx0 & RING_MASK),
                        ring.at((idx0 + 1) & RING_MASK),
                        ring.at((idx0 + 2) & RING_MASK),
                        frac
                    );

                    read_pos += (double)smooth_pitch;
                    double lag = (double)write_pos - read_pos;
                    // Мягкая коррекция дрейфа с кроссфейдом (без резких щелчков)
                    if (lag < 384.0 || lag > 3584.0) {
                        double new_pos = (double)write_pos - 1792.0;
                        size_t n_idx = (size_t)new_pos;
                        float y_new = ring.at(n_idx & RING_MASK);
                        y = 0.5f * (y + y_new);
                        read_pos = new_pos;
                    }

                    if (effect == 1) {
                        robot_phase += 2.0f * PI * 55.0f / 48000.0f;
                        if (robot_phase > 2.0f * PI) robot_phase -= 2.0f * PI;
                        y = y * (0.45f + 0.75f * std::sin(robot_phase));
                    }

                    // Мягкий сатуратор-лимитер (предотвращает хрип и клиппинг голоса)
                    y = std::tanh(y * smooth_gain);
                    out_buf.at(i * 2) = y;
                    out_buf.at(i * 2 + 1) = y;
                }
            }

            int w_err = 0;
            pa_simple_write(s_out, out_buf.data(), out_buf.size() * sizeof(float), &w_err);

            if (g_hear_self.load()) {
                if (!s_mon) {
                    s_mon = pa_simple_new(nullptr, "SonomixSelfMonitor", PA_STREAM_PLAYBACK, nullptr, "HeadphonesMonitor", &ss_out, nullptr, &ba_out, &err_mon);
                }
                if (s_mon) {
                    int m_err = 0;
                    pa_simple_write(s_mon, out_buf.data(), out_buf.size() * sizeof(float), &m_err);
                }
            } else if (s_mon) {
                int f_err = 0;
                pa_simple_flush(s_mon, &f_err);
                pa_simple_free(s_mon);
                s_mon = nullptr;
            }
        }

        if (s_mon) { int f_err = 0; pa_simple_flush(s_mon, &f_err); pa_simple_free(s_mon); }
        if (s_in) pa_simple_free(s_in);
        if (s_out) pa_simple_free(s_out);
    }
}
