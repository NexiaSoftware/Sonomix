#include <gtk/gtk.h>
#include <unistd.h>
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_DEVICE_IO
#include "miniaudio.h"
#include "common.hpp"

std::atomic<uint32_t> g_nexia_integrity{0};
std::atomic<bool> g_minimize_to_tray{true};
std::atomic<bool> g_show_splash{true};
std::atomic<bool> g_auto_virtual_mic{true};

uint32_t compute_nexia_sig(const char* str) {
    uint32_t hash = 2166136261u;
    for (const char* p = str; *p; ++p) {
        hash ^= static_cast<uint8_t>(*p);
        hash *= 16777619u;
    }
    return hash;
}


#include <pulse/simple.h>
#include <pulse/error.h>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <thread>
#include <vector>
#include <cmath>
#include <ctime>

extern AtomicBool g_auto_normalize;
std::string g_saved_lang_code = "ru";
std::string g_saved_mic_id = "";

static void ensure_audio_server_healthy() {
    // Проверяем за 1 секунду, отвечает ли PipeWire / PulseAudio (без вечного зависания)
    if (system("timeout 1 pactl info >/dev/null 2>&1") == 0) {
        return;
    }
    // Если pipewire-pulse завис или задублировался — аккуратно перезапускаем звуковой стек пользователя
    int r1 = system("killall -9 wireplumber pipewire pulseaudio >/dev/null 2>&1");
    (void)r1;
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    if (system("command -v gentoo-pipewire-launcher >/dev/null 2>&1") == 0) {
        int r2 = system("gentoo-pipewire-launcher >/dev/null 2>&1 &");
        (void)r2;
    } else if (system("command -v pipewire >/dev/null 2>&1") == 0) {
        int r2 = system("pipewire >/dev/null 2>&1 & sleep 0.2; wireplumber >/dev/null 2>&1 & pipewire -c pipewire-pulse.conf >/dev/null 2>&1 &");
        (void)r2;
    } else if (system("command -v pulseaudio >/dev/null 2>&1") == 0) {
        int r2 = system("pulseaudio --start >/dev/null 2>&1");
        (void)r2;
    }
    // Ждём до 3 секунд, пока поднимется сокет Pulse/PipeWire
    for (int i = 0; i < 15; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        if (system("timeout 1 pactl info >/dev/null 2>&1") == 0) break;
    }
}

static void run_pulse_modules(bool load) {
    int rk = system("killall -9 pw-loopback pw-cat pw-record aplay parec >/dev/null 2>&1");
    (void)rk;

    FILE* fp = popen("LC_ALL=C timeout 2 pactl list short modules 2>/dev/null", "r");
    if (fp) {
        std::string raw(512, '\0');
        std::vector<int> to_unload;
        while (fgets(raw.data(), (int)raw.size(), fp)) {
            std::string line(raw.c_str());
            if (line.find("Sonomix") != std::string::npos || line.find("sonomix") != std::string::npos) {
                int id = std::atoi(line.c_str());
                if (id > 0) to_unload.push_back(id);
            }
        }
        pclose(fp);
        for (int id : to_unload) {
            std::string cmd = "timeout 2 pactl unload-module " + std::to_string(id) + " >/dev/null 2>&1";
            int r = system(cmd.c_str());
            (void)r;
        }
    }

    if (load) {
        int r1 = system("timeout 2 pactl load-module module-null-sink sink_name=SonomixSink sink_properties=device.description=SonomixSink >/dev/null 2>&1");
        std::this_thread::sleep_for(std::chrono::milliseconds(150));

        int r2 = system("nohup pw-loopback --capture-props='media.class=Audio/Source node.name=sonomix node.description=sonomix device.class=sound' --playback-props='node.target=SonomixSink' >/dev/null 2>&1 &");
        std::this_thread::sleep_for(std::chrono::milliseconds(200));

        int r_alsa = system(R"SH(sh -c '
if [ -d /proc/asound/sonomix ]; then
    if command -v parec >/dev/null 2>&1; then
        parec -d SonomixSink.monitor --rate=48000 --channels=2 --format=s16le --raw | aplay -D plughw:sonomix,0,0 -t raw -f S16_LE -r 48000 -c 2 >/dev/null 2>&1 &
    elif command -v pw-record >/dev/null 2>&1; then
        pw-record --target=SonomixSink -P "{ stream.capture.sink=true }" --format=s16 --rate=48000 --channels=2 - | aplay -D plughw:sonomix,0,0 -f S16_LE -r 48000 -c 2 >/dev/null 2>&1 &
    fi
fi
')SH");
        (void)r1; (void)r2; (void)r_alsa;

        FILE* fsink = popen("LC_ALL=C timeout 2 pactl list short sinks 2>/dev/null", "r");
        if (fsink) {
            std::string raw(512, '\0');
            std::string bt_sink, analog_sink;
            while (fgets(raw.data(), (int)raw.size(), fsink)) {
                std::string line(raw.c_str());
                size_t t1 = line.find('\t');
                if (t1 == std::string::npos) continue;
                size_t t2 = line.find('\t', t1 + 1);
                std::string sname = (t2 == std::string::npos) ? line.substr(t1 + 1) : line.substr(t1 + 1, t2 - t1 - 1);
                if (sname.find("bluez_output") != std::string::npos) bt_sink = sname;
                else if (sname.find("analog-stereo") != std::string::npos) analog_sink = sname;
            }
            pclose(fsink);
            std::string target = !bt_sink.empty() ? bt_sink : analog_sink;
            if (!target.empty()) {
                std::string cmd = "timeout 2 pactl set-default-sink \"" + target + "\" >/dev/null 2>&1";
                int r3 = system(cmd.c_str());
                (void)r3;
            }
        }
    }
}

void refresh_mic_list_data() {
    ensure_audio_server_healthy();
    // 1. Если PipeWire/PulseAudio ещё не запущен в сессии пользователя — пробуем аккуратно поднять
    if (system("timeout 2 pactl info >/dev/null 2>&1") != 0) {
        if (system("command -v gentoo-pipewire-launcher >/dev/null 2>&1") == 0) {
            int r = system("gentoo-pipewire-launcher >/dev/null 2>&1 &");
            (void)r;
        } else if (system("command -v pipewire-pulse >/dev/null 2>&1") == 0) {
            int r = system("pipewire >/dev/null 2>&1 & pipewire-pulse >/dev/null 2>&1 &");
            (void)r;
        } else if (system("command -v pulseaudio >/dev/null 2>&1") == 0) {
            int r = system("pulseaudio --start >/dev/null 2>&1");
            (void)r;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }

    MicList found;
    // 2. Читаем полные описания источников из pactl list sources (берём Name и Description)
    FILE* fp = popen("LC_ALL=C timeout 2 pactl list sources 2>/dev/null", "r");
    if (fp) {
        char line_buf[1024];
        std::string cur_name, cur_desc;
        auto flush_src = [&]() {
            if (!cur_name.empty() &&
                cur_name.find(".monitor") == std::string::npos &&
                cur_name.find("Sonomix") == std::string::npos && cur_name.find("sonomix") == std::string::npos) {
                std::string label = cur_desc.empty() ? cur_name : cur_desc;
                found.push_back({cur_name, label});
            }
            cur_name.clear();
            cur_desc.clear();
        };

        while (fgets(line_buf, sizeof(line_buf), fp)) {
            std::string line(line_buf);
            while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
            size_t first = line.find_first_not_of(" \t");
            if (first == std::string::npos) continue;
            std::string trimmed = line.substr(first);

            if (trimmed.rfind("Source #", 0) == 0) {
                flush_src();
            } else if (trimmed.rfind("Name:", 0) == 0) {
                cur_name = trimmed.substr(5);
                size_t p = cur_name.find_first_not_of(" \t");
                cur_name = (p == std::string::npos) ? "" : cur_name.substr(p);
            } else if (trimmed.rfind("Description:", 0) == 0) {
                cur_desc = trimmed.substr(12);
                size_t p = cur_desc.find_first_not_of(" \t");
                cur_desc = (p == std::string::npos) ? "" : cur_desc.substr(p);
            }
        }
        flush_src();
        pclose(fp);
    }

    // 3. Запасной вариант через ALSA (arecord -l), если PipeWire/PulseAudio временно недоступен
    if (found.empty()) {
        FILE* fa = popen("LC_ALL=C arecord -l 2>/dev/null", "r");
        if (fa) {
            char line_buf[512];
            while (fgets(line_buf, sizeof(line_buf), fa)) {
                std::string line(line_buf);
                if (line.rfind("card ", 0) == 0) {
                    size_t col = line.find(':');
                    if (col != std::string::npos) {
                        std::string card_num = line.substr(5, col - 5);
                        std::string desc = line.substr(col + 1);
                        while (!desc.empty() && (desc.back() == '\n' || desc.back() == '\r')) desc.pop_back();
                        found.push_back({"hw:" + card_num + ",0", "ALSA:" + desc});
                    }
                }
            }
            pclose(fa);
        }
    }

    if (found.empty()) {
        found.push_back({"@DEFAULT_SOURCE@", "Системный микрофон по умолчанию"});
    }

    std::string chosen_to_apply;
    {
        MutexLock lock(g_mic_mtx);
        g_mic_devices = found;
        bool ok = false;
        for (const auto& m : g_mic_devices) {
            if (m.id == g_selected_mic) { ok = true; break; }
        }
        if (!ok) {
            g_selected_mic = g_mic_devices.at(0).id;
            for (const auto& m : g_mic_devices) {
                if (m.id.find("Brio") != std::string::npos || m.id.find("usb") != std::string::npos) {
                    g_selected_mic = m.id;
                    break;
                }
            }
            g_mic_restart_req.store(true);
        }
        chosen_to_apply = g_selected_mic;
    }

    if (!chosen_to_apply.empty() && chosen_to_apply != "@DEFAULT_SOURCE@" && chosen_to_apply.rfind("hw:", 0) != 0) {
        std::string scmd = "pactl set-default-source \"" + chosen_to_apply + "\" >/dev/null 2>&1";
        int r = system(scmd.c_str());
        (void)r;
    }
}

void setup_virtual_audio_native() {
    ensure_audio_server_healthy();
    run_pulse_modules(true);
    refresh_mic_list_data();
}

void cleanup_virtual_audio_native() {
    run_pulse_modules(false);
}

static bool is_native_miniaudio_ext(const fs::path& p) {
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    return (ext == ".mp3" || ext == ".wav" || ext == ".ogg" || ext == ".flac");
}

static bool is_audio_ext(const fs::path& p) {
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    return (ext == ".mp3" || ext == ".wav" || ext == ".ogg" || ext == ".flac" ||
            ext == ".opus" || ext == ".m4a" || ext == ".aac" || ext == ".wma" || ext == ".webm" || ext == ".mkv");
}

static std::string ensure_decodable_path(const std::string& filepath) {
    fs::path p(filepath);
    if (is_native_miniaudio_ext(p)) return filepath;
    fs::path tmp_wav = "/tmp/sonomix_dec_" + std::to_string(std::hash<std::string>{}(filepath)) + ".wav";
    if (!fs::exists(tmp_wav)) {
        std::string cmd = "ffmpeg -y -v error -i \"" + filepath + "\" -ar 48000 -ac 2 \"" + tmp_wav.string() + "\"";
        int r = system(cmd.c_str());
        (void)r;
    }
    return fs::exists(tmp_wav) ? tmp_wav.string() : filepath;
}

void save_all_settings() {
    fs::path ini_path = g_base_dir / "sonomix.ini";
    std::ofstream out(ini_path);
    if (!out) return;
    std::string mic_copy;
    { MutexLock lk(g_mic_mtx); mic_copy = g_selected_mic; }
    out << "lang=" << g_saved_lang_code << "\n";
    out << "mic=" << mic_copy << "\n";
    out << "mic_vol=" << g_mic_vol.load() << "\n";
    out << "local_vol=" << g_local_vol.load() << "\n";
    out << "limiter=" << (g_limiter_enabled.load() ? 1 : 0) << "\n";
    out << "overlap=" << (g_overlap_mode.load() ? 1 : 0) << "\n";
    out << "noise_gate=" << (g_noise_gate.load() ? 1 : 0) << "\n";
    out << "norm=" << (g_auto_normalize.load() ? 1 : 0) << "\n";
    out << "sys_rec=" << (g_rec_system_audio.load() ? 1 : 0) << "\n";
    out << "voice_pitch=" << g_voice_pitch.load() << "\n";
    out << "voice_effect=" << g_voice_effect.load() << "\n";
    out << "voice_gain=" << g_voice_gain.load() << "\n";
    out << "tray_close=" << (g_minimize_to_tray.load() ? 1 : 0) << "\n";
    out << "show_splash=" << (g_show_splash.load() ? 1 : 0) << "\n";
    out << "auto_vmic=" << (g_auto_virtual_mic.load() ? 1 : 0) << "\n";
}

void load_all_settings() {
    fs::path ini_path = g_base_dir / "sonomix.ini";
    std::ifstream in(ini_path);
    if (!in) return;
    std::string line;
    while (std::getline(in, line)) {
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq);
        std::string v = line.substr(eq + 1);
        try {
            if (k == "lang" && !v.empty()) g_saved_lang_code = v;
            else if (k == "mic" && !v.empty()) {
                g_saved_mic_id = v;
                MutexLock lk(g_mic_mtx);
                g_selected_mic = v;
            }
            else if (k == "mic_vol") g_mic_vol.store(std::stof(v));
            else if (k == "local_vol") g_local_vol.store(std::stof(v));
            else if (k == "limiter") g_limiter_enabled.store(std::stoi(v) != 0);
            else if (k == "overlap") g_overlap_mode.store(std::stoi(v) != 0);
            else if (k == "noise_gate") g_noise_gate.store(std::stoi(v) != 0);
            else if (k == "norm") g_auto_normalize.store(std::stoi(v) != 0);
            else if (k == "sys_rec") g_rec_system_audio.store(std::stoi(v) != 0);
            else if (k == "voice_pitch") g_voice_pitch.store(std::stof(v));
            else if (k == "voice_effect") g_voice_effect.store(std::stoi(v));
            else if (k == "voice_gain") g_voice_gain.store(std::stof(v));
            else if (k == "tray_close") g_minimize_to_tray.store(std::stoi(v) != 0);
            else if (k == "show_splash") g_show_splash.store(std::stoi(v) != 0);
            else if (k == "auto_vmic") g_auto_virtual_mic.store(std::stoi(v) != 0);
        } catch (...) {}
    }
}

void save_config() {
    save_all_settings();
    MutexLock lock(g_sounds_mtx);
    std::ofstream out(g_config_path);
    if (!out) return;
    out << g_mic_vol.load() << " " << g_local_vol.load() << " "
        << (g_limiter_enabled.load() ? 1 : 0) << " " << (g_overlap_mode.load() ? 1 : 0) << "\n";
    for (const auto& s : g_sounds) {
        out << s.key_code << "|" << s.x11_keysym << "|" << s.gain << "|" << s.category << "|" << s.name << "|" << s.bass << "|" << s.treble << "|" << s.speed << "\n";
    }
}

void scan_sounds_data() {
    MutexLock lock(g_sounds_mtx);
    struct SavedBind { int kc; int xsym; float gain; std::string cat; std::string name; float bass; float treble; float speed; };
    std::vector<SavedBind> saved_binds;
    std::ifstream in(g_config_path);
    if (in) {
        float mv = 1.0f, lv = 0.85f;
        int lim = 1, ovl = 0;
        if (in >> mv >> lv) {
            g_mic_vol.store(mv);
            g_local_vol.store(lv);
            if (in >> lim) g_limiter_enabled.store(lim != 0);
            if (in >> ovl) g_overlap_mode.store(ovl != 0);
        }
        std::string line;
        std::getline(in, line);
        while (std::getline(in, line)) {
            try {
                std::vector<std::string> parts;
                std::stringstream ss(line);
                std::string tok;
                while (std::getline(ss, tok, '|')) parts.push_back(tok);
                if (parts.size() >= 5) {
                    int kc = std::stoi(parts.at(0));
                    int xs = std::stoi(parts.at(1));
                    float gn = std::stof(parts.at(2));
                    std::string cat = parts.at(3);
                    std::string nm = parts.at(4);
                    float bs = (parts.size() >= 6) ? std::stof(parts.at(5)) : 1.0f;
                    float tr = (parts.size() >= 7) ? std::stof(parts.at(6)) : 1.0f;
                    float sp = (parts.size() >= 8) ? std::stof(parts.at(7)) : 1.0f;
                    saved_binds.push_back({kc, xs, gn, cat, nm, bs, tr, sp});
                }
            } catch (...) {}
        }
    }
g_sounds.clear();
g_categories.clear();
g_categories.push_back("Все звуки");
if (!fs::exists(g_sounds_dir)) fs::create_directories(g_sounds_dir);
for (const auto& entry : fs::recursive_directory_iterator(g_sounds_dir)) {
if (entry.is_directory()) {
std::string cat_name = entry.path().filename().string();
if (std::find(g_categories.begin(), g_categories.end(), cat_name) == g_categories.end()) {
g_categories.push_back(cat_name);
}
} else if (entry.is_regular_file() && is_audio_ext(entry.path())) {
SoundItem item;
item.name = entry.path().filename().string();
item.path = entry.path().string();
fs::path parent = entry.path().parent_path();
item.category = (parent == g_sounds_dir) ? "Общее" : parent.filename().string();
if (item.category != "Общее" &&
std::find(g_categories.begin(), g_categories.end(), item.category) == g_categories.end()) {
g_categories.push_back(item.category);
}
for (const auto& b : saved_binds) {
if (b.name == item.name) {
item.key_code = b.kc;
item.x11_keysym = b.xsym;
item.gain = std::clamp(b.gain, 0.1f, 3.0f);
item.bass = std::clamp(b.bass, 0.2f, 3.0f);
item.treble = std::clamp(b.treble, 0.2f, 3.0f);
item.speed = std::clamp(b.speed, 0.5f, 1.5f);
break;
}
}
g_sounds.push_back(item);
}
}
std::sort(g_sounds.begin(), g_sounds.end(), [](const SoundItem& a, const SoundItem& b) {
return a.name < b.name;
});
}
static void play_audio_worker_full(std::string filepath, std::string display_name, int session_id,
                                   float start_sec, float end_sec, float track_gain, float fade_in, float fade_out,
                                   float bass_boost = 0.0f, float treble_boost = 0.0f, float speed_mult = 1.0f) {
std::string real_path = ensure_decodable_path(filepath);
uint32_t dec_rate = (uint32_t)std::clamp(48000.0f / std::clamp(speed_mult, 0.6f, 1.6f), 28000.0f, 82000.0f);
    ma_decoder_config dec_cfg = ma_decoder_config_init(ma_format_f32, 2, dec_rate);
ma_decoder decoder;
if (ma_decoder_init_file(real_path.c_str(), &dec_cfg, &decoder) != MA_SUCCESS) {
set_status_async("Ошибка чтения файла: " + display_name);
return;
}
ma_uint64 total_frames = 0;
ma_decoder_get_length_in_pcm_frames(&decoder, &total_frames);
ma_uint64 start_frame = (start_sec > 0.0f) ? (ma_uint64)(start_sec * 48000.0f) : 0;
ma_uint64 end_frame = (end_sec > 0.0f && (ma_uint64)(end_sec * 48000.0f) < total_frames) ? (ma_uint64)(end_sec * 48000.0f) : total_frames;
if (start_frame > 0 && start_frame < total_frames) {
ma_decoder_seek_to_pcm_frame(&decoder, start_frame);
}
g_total_frames.store(total_frames);
g_cur_frame.store(start_frame);
g_is_playing.store(true);
pa_sample_spec ss{PA_SAMPLE_S16LE, 48000, 2};
int err_mic = 0, err_loc = 0;
pa_simple* s_mic = pa_simple_new(nullptr, "Sonomix", PA_STREAM_PLAYBACK, "SonomixSink", "MicStream", &ss, nullptr, nullptr, &err_mic);
pa_simple* s_loc = pa_simple_new(nullptr, "Sonomix", PA_STREAM_PLAYBACK, nullptr, "HeadphonesStream", &ss, nullptr, nullptr, &err_loc);
if (!s_mic && !s_loc) {
ma_decoder_uninit(&decoder);
g_is_playing.store(false);
g_is_paused.store(false);
set_status_async("Ошибка вывода звука");
return;
}
set_status_async("▶ Играет: " + display_name);
const ma_uint64 CHUNK = 1024;
FloatVec fbuf(CHUNK * 2);
SampleVec buf_mic(CHUNK * 2);
SampleVec buf_loc(CHUNK * 2);
float env_gain = 1.0f;
while (!g_stop_flag.load() && g_running.load()) {
if (!g_overlap_mode.load() && g_play_session.load() != session_id) break;
if (g_is_paused.load() && g_play_session.load() == session_id) {
g_vu_level.store(0.0f);
std::this_thread::sleep_for(std::chrono::milliseconds(30));
continue;
}
ma_uint64 cur_pos = g_cur_frame.load();
if (cur_pos >= end_frame && end_frame > 0) break;
if (g_seek_requested.exchange(false) && total_frames > 0 && g_play_session.load() == session_id) {
float ratio = std::clamp(g_seek_ratio.load(), 0.0f, 0.995f);
ma_uint64 target = static_cast<ma_uint64>(ratio * total_frames);
ma_decoder_seek_to_pcm_frame(&decoder, target);
g_cur_frame.store(target);
cur_pos = target;
}
ma_uint64 frames_read = 0;
if (ma_decoder_read_pcm_frames(&decoder, fbuf.data(), CHUNK, &frames_read) != MA_SUCCESS || frames_read == 0) break;
if (g_play_session.load() == session_id) g_cur_frame.fetch_add(frames_read);
float mv = g_mic_vol.load() * track_gain;
float lv = g_local_vol.load() * track_gain;
bool use_limiter = g_limiter_enabled.load();
float chunk_peak = 0.0001f;
size_t samples_count = frames_read * 2;
for (size_t i = 0; i < samples_count; ++i) {
float a = std::fabs(fbuf.at(i));
if (a > chunk_peak) chunk_peak = a;
}
if (use_limiter) {
float target_gain = (chunk_peak > 0.01f) ? std::clamp(0.75f / chunk_peak, 0.4f, 2.2f) : 1.0f;
env_gain = env_gain * 0.85f + target_gain * 0.15f;
} else {
env_gain = 1.0f;
}
float out_peak = 0.0f;
for (ma_uint64 f = 0; f < frames_read; ++f) {
float fade_mult = 1.0f;
float elapsed_sec = (float)(cur_pos + f - start_frame) / 48000.0f;
float remain_sec = (float)(end_frame - (cur_pos + f)) / 48000.0f;
if (fade_in > 0.01f && elapsed_sec < fade_in) fade_mult *= std::clamp(elapsed_sec / fade_in, 0.0f, 1.0f);
if (fade_out > 0.01f && remain_sec < fade_out) fade_mult *= std::clamp(remain_sec / fade_out, 0.0f, 1.0f);
float lp_state_l = 0.0f, lp_state_r = 0.0f;
            float prev_in_l = 0.0f, prev_in_r = 0.0f;
for (int ch = 0; ch < 2; ++ch) {
size_t idx = f * 2 + ch;
float raw_s = fbuf.at(idx);
float& lp_ref = (ch == 0) ? lp_state_l : lp_state_r;
float& pr_ref = (ch == 0) ? prev_in_l : prev_in_r;
lp_ref += 0.032f * (raw_s - lp_ref);
float hp_s = raw_s - pr_ref;
pr_ref = raw_s;
float eq_s = raw_s + lp_ref * (bass_boost * 1.6f) + hp_s * (treble_boost * 0.65f);
float sample = eq_s * env_gain * fade_mult;
if (use_limiter) sample = std::tanh(sample * 1.1f) / std::tanh(1.1f);
float m_s = std::clamp(sample * mv, -1.0f, 1.0f);
float l_s = std::clamp(sample * lv, -1.0f, 1.0f);
if (std::fabs(l_s) > out_peak) out_peak = std::fabs(l_s);
buf_mic.at(idx) = static_cast<int16_t>(m_s * 32767.0f);
buf_loc.at(idx) = static_cast<int16_t>(l_s * 32767.0f);
}
}
if (g_play_session.load() == session_id) g_vu_level.store(out_peak);
if (s_mic) pa_simple_write(s_mic, buf_mic.data(), samples_count * sizeof(int16_t), &err_mic);
if (s_loc) pa_simple_write(s_loc, buf_loc.data(), samples_count * sizeof(int16_t), &err_loc);
}
bool interrupted = g_stop_flag.load() || (!g_overlap_mode.load() && g_play_session.load() != session_id);
if (s_mic) { if (!interrupted) pa_simple_drain(s_mic, &err_mic); pa_simple_free(s_mic); }
if (s_loc) { if (!interrupted) pa_simple_drain(s_loc, &err_loc); pa_simple_free(s_loc); }
ma_decoder_uninit(&decoder);
if (g_play_session.load() == session_id) {
g_is_playing.store(false);
g_is_paused.store(false);
g_vu_level.store(0.0f);
g_cur_frame.store(0);
set_status_async("Готов к работе");
}
}
void trigger_play(int index) {
    if (!g_overlap_mode.load() && g_is_playing.load() && g_current_track_idx.load() == index) {
        bool p = !g_is_paused.load();
        g_is_paused.store(p);
        set_status_async(p ? "Пауза" : "▶ Продолжение");
        return;
    }
    std::string path, name;
    float gn = 1.0f, bs = 0.0f, tr = 0.0f, sp = 1.0f;
    {
        MutexLock lock(g_sounds_mtx);
        if (index < 0 || index >= (int)g_sounds.size()) return;
        path = g_sounds.at(index).path;
        name = g_sounds.at(index).name;
        gn = g_sounds.at(index).gain;
        bs = g_sounds.at(index).bass;
        tr = g_sounds.at(index).treble;
        sp = g_sounds.at(index).speed;
    }
    g_current_track_idx.store(index);
    g_stop_flag.store(false);
    g_is_paused.store(false);
    int next_id = g_play_session.fetch_add(1) + 1;
    std::thread(play_audio_worker_full, path, name, next_id, 0.0f, 0.0f, gn, 0.0f, 0.0f, bs, tr, sp).detach();
}

void trigger_play_preview(const std::string& path, float start_sec, float end_sec, float gain, float fade_in, float fade_out) {
g_stop_flag.store(false);
g_is_paused.store(false);
int next_id = g_play_session.fetch_add(1) + 1;
std::thread(play_audio_worker_full, path, "Предпрослушка", next_id, start_sec, end_sec, gain, fade_in, fade_out, 0.0f, 0.0f, 1.0f).detach();
}
FloatVec analyze_waveform(const std::string& filepath, int bins, float& out_duration_sec) {
FloatVec peaks(bins, 0.05f);
out_duration_sec = 0.0f;
std::string real_path = ensure_decodable_path(filepath);
ma_decoder_config dec_cfg = ma_decoder_config_init(ma_format_f32, 1, 48000);
ma_decoder decoder;
if (ma_decoder_init_file(real_path.c_str(), &dec_cfg, &decoder) != MA_SUCCESS) return peaks;
ma_uint64 total_frames = 0;
ma_decoder_get_length_in_pcm_frames(&decoder, &total_frames);
if (total_frames == 0) { ma_decoder_uninit(&decoder); return peaks; }
out_duration_sec = (float)total_frames / 48000.0f;
ma_uint64 frames_per_bin = std::max((ma_uint64)1, total_frames / (ma_uint64)bins);
FloatVec buf(4096);
for (int b = 0; b < bins; ++b) {
ma_uint64 rem = frames_per_bin;
float max_p = 0.02f;
while (rem > 0) {
ma_uint64 to_read = std::min((ma_uint64)buf.size(), rem);
ma_uint64 got = 0;
if (ma_decoder_read_pcm_frames(&decoder, buf.data(), to_read, &got) != MA_SUCCESS || got == 0) break;
for (ma_uint64 i = 0; i < got; ++i) {
float a = std::fabs(buf.at(i));
if (a > max_p) max_p = a;
}
rem -= got;
}
peaks.at(b) = std::clamp(max_p, 0.03f, 1.0f);
}
ma_decoder_uninit(&decoder);
return peaks;
}
bool trim_and_save_audio(const std::string& src_path, float start_sec, float end_sec, float gain, float fade_in, float fade_out, std::string& out_new_name) {
std::string real_path = ensure_decodable_path(src_path);
ma_decoder_config dec_cfg = ma_decoder_config_init(ma_format_f32, 2, 48000);
ma_decoder decoder;
if (ma_decoder_init_file(real_path.c_str(), &dec_cfg, &decoder) != MA_SUCCESS) return false;
ma_uint64 total_frames = 0;
ma_decoder_get_length_in_pcm_frames(&decoder, &total_frames);
ma_uint64 start_f = (ma_uint64)(std::max(0.0f, start_sec) * 48000.0f);
ma_uint64 end_f = (ma_uint64)(std::max(start_sec + 0.1f, end_sec) * 48000.0f);
if (end_f > total_frames) end_f = total_frames;
if (start_f >= end_f) { ma_decoder_uninit(&decoder); return false; }
fs::path sp(src_path);
out_new_name = sp.stem().string() + "_edit.wav";
fs::path dst_path = sp.parent_path() / out_new_name;
ma_encoder_config enc_cfg = ma_encoder_config_init(ma_encoding_format_wav, ma_format_s16, 2, 48000);
ma_encoder encoder;
if (ma_encoder_init_file(dst_path.c_str(), &enc_cfg, &encoder) != MA_SUCCESS) {
ma_decoder_uninit(&decoder);
return false;
}
ma_decoder_seek_to_pcm_frame(&decoder, start_f);
ma_uint64 total_trim = end_f - start_f;
ma_uint64 processed = 0;
FloatVec fbuf(2048 * 2);
SampleVec sbuf(2048 * 2);
while (processed < total_trim) {
ma_uint64 to_read = std::min((ma_uint64)2048, total_trim - processed);
ma_uint64 got = 0;
if (ma_decoder_read_pcm_frames(&decoder, fbuf.data(), to_read, &got) != MA_SUCCESS || got == 0) break;
for (ma_uint64 f = 0; f < got; ++f) {
float fade_mult = gain;
float el_sec = (float)(processed + f) / 48000.0f;
float rem_sec = (float)(total_trim - (processed + f)) / 48000.0f;
if (fade_in > 0.01f && el_sec < fade_in) fade_mult *= std::clamp(el_sec / fade_in, 0.0f, 1.0f);
if (fade_out > 0.01f && rem_sec < fade_out) fade_mult *= std::clamp(rem_sec / fade_out, 0.0f, 1.0f);
for (int ch = 0; ch < 2; ++ch) {
float v = std::clamp(fbuf.at(f * 2 + ch) * fade_mult, -1.0f, 1.0f);
sbuf.at(f * 2 + ch) = static_cast<int16_t>(v * 32767.0f);
}
}
ma_uint64 written = 0;
ma_encoder_write_pcm_frames(&encoder, sbuf.data(), got, &written);
processed += got;
}
ma_encoder_uninit(&encoder);
ma_decoder_uninit(&decoder);
return true;
}
static void write_wav_header(std::ofstream& out, uint32_t data_bytes, uint32_t rate, uint16_t ch) {
uint32_t chunk_size = 36 + data_bytes;
uint16_t audio_fmt = 1;
uint32_t byte_rate = rate * ch * 2;
uint16_t block_align = ch * 2;
uint16_t bits = 16;
out.write("RIFF", 4);
out.write(reinterpret_cast<const char*>(&chunk_size), 4);
out.write("WAVEfmt ", 8);
uint32_t sub1 = 16;
out.write(reinterpret_cast<const char*>(&sub1), 4);
out.write(reinterpret_cast<const char*>(&audio_fmt), 2);
out.write(reinterpret_cast<const char*>(&ch), 2);
out.write(reinterpret_cast<const char*>(&rate), 4);
out.write(reinterpret_cast<const char*>(&byte_rate), 4);
out.write(reinterpret_cast<const char*>(&block_align), 2);
out.write(reinterpret_cast<const char*>(&bits), 2);
out.write("data", 4);
out.write(reinterpret_cast<const char*>(&data_bytes), 4);
}
static void rec_worker_thread() {
// Используем 1 канал (моно) для микрофона и 2 канала для системного звука, чтобы моно-микрофон Brio 90 писался без сбоев
bool sys_mode = g_rec_system_audio.load();
uint8_t ch_count = sys_mode ? 2 : 1;
pa_sample_spec ss{};
ss.format = PA_SAMPLE_S16LE;
ss.rate = 48000;
ss.channels = ch_count;
pa_buffer_attr ba{};
ba.maxlength = (uint32_t)-1;
ba.fragsize = 256 * ch_count * sizeof(int16_t);
std::string src_dev;
if (sys_mode) {
src_dev = "@DEFAULT_MONITOR@";
} else {
MutexLock lk(g_mic_mtx);
src_dev = g_selected_mic;
}
int err = 0;
const char* dev = (src_dev.empty() || src_dev == "@DEFAULT_SOURCE@") ? nullptr : src_dev.c_str();
pa_simple* s_in = pa_simple_new(nullptr, "SonomixRec", PA_STREAM_RECORD, dev, "RecordStream", &ss, nullptr, &ba, &err);
if (!s_in && dev != nullptr) {
s_in = pa_simple_new(nullptr, "SonomixRec", PA_STREAM_RECORD, nullptr, "RecordStream", &ss, nullptr, &ba, &err);
}
if (!s_in) {
g_recording_active.store(false);
set_status_async("Ошибка записи: микрофон недоступен");
return;
}
fs::path rec_dir = g_sounds_dir / "Записи";
std::error_code ec;
fs::create_directories(rec_dir, ec);
std::time_t now = std::time(nullptr);
std::tm tm_val{};
localtime_r(&now, &tm_val);
std::string fname(64, ' ');
std::strftime(fname.data(), fname.size(), "rec_%Y%m%d_%H%M%S.wav", &tm_val);
fs::path out_path = rec_dir / std::string(fname.data());
std::ofstream out(out_path, std::ios::binary);
if (!out) {
pa_simple_free(s_in);
g_recording_active.store(false);
set_status_async("Ошибка создания файла записи");
return;
}
std::string hdr(44, ' ');
out.write(hdr.data(), 44);
SampleVec buf(256 * ch_count);
uint32_t data_bytes = 0;
set_status_async("● Идёт запись... Нажмите «Стоп зап.» для сохранения");
while (g_recording_active.load() && g_running.load()) {
int r_err = 0;
if (pa_simple_read(s_in, buf.data(), buf.size() * sizeof(int16_t), &r_err) < 0) break;
for (size_t i = 0; i < buf.size(); ++i) {
int32_t v = (int32_t)(buf.at(i) * 1.35f);
if (v > 32767) v = 32767;
else if (v < -32768) v = -32768;
buf.at(i) = (int16_t)v;
}
out.write(reinterpret_cast<const char*>(buf.data()), buf.size() * sizeof(int16_t));
data_bytes += (uint32_t)(buf.size() * sizeof(int16_t));
}
g_recording_active.store(false);
pa_simple_free(s_in);
out.seekp(0, std::ios::beg);
write_wav_header(out, data_bytes, 48000, ch_count);
out.close();
scan_sounds_data();
trigger_ui_refresh();
set_status_async("Запись сохранена: " + out_path.filename().string());
}
void toggle_recording() {
if (g_recording_active.load()) {
g_recording_active.store(false);
return;
}
g_recording_active.store(true);
std::thread(rec_worker_thread).detach();
}
