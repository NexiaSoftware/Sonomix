#pragma once
#include <string>
#include <vector>
#include <atomic>
#include <mutex>
#include <filesystem>
#include <cstdint>
#include <thread>
#include <cmath>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <ctime>
#include <utility>
#include <system_error>

namespace fs = std::filesystem;

typedef std::atomic<bool> AtomicBool;
typedef std::atomic<int> AtomicInt;
typedef std::atomic<float> AtomicFloat;
typedef std::atomic<uint64_t> AtomicU64;

struct SoundItem {
    std::string name;
    std::string category;
    std::string path;
    int key_code = 0;
    int x11_keysym = 0;
    float gain = 1.0f;
    float bass = 0.0f;
    float treble = 0.0f;
    float speed = 1.0f; // Индивидуальная громкость звука (0.2 .. 2.5)
};

struct MicDevice {
    std::string id;
    std::string label;
};

typedef std::vector<SoundItem> SoundList;
typedef std::vector<MicDevice> MicList;
typedef std::vector<std::string> StringVec;
typedef std::vector<int> IntVec;
typedef std::vector<int16_t> SampleVec;
typedef std::vector<float> FloatVec;
typedef std::vector<char> CharVec;
typedef std::lock_guard<std::mutex> MutexLock;

extern SoundList g_sounds;
extern StringVec g_categories;
extern std::string g_active_category;
extern std::mutex g_sounds_mtx;

extern MicList g_mic_devices;
extern std::string g_selected_mic;
extern std::mutex g_mic_mtx;
extern AtomicBool g_mic_restart_req;

extern AtomicFloat g_mic_vol;
extern AtomicFloat g_local_vol;
extern AtomicBool g_limiter_enabled;
extern AtomicBool g_overlap_mode;
extern AtomicBool g_real_mic_muted;
extern AtomicBool g_rec_system_audio; // false = микрофон, true = системный звук

extern AtomicFloat g_voice_pitch;
extern AtomicInt g_voice_effect;
extern AtomicBool g_noise_gate;
extern AtomicBool g_hear_self;
extern AtomicFloat g_voice_gain;

extern AtomicBool g_stop_flag;
extern AtomicBool g_running;
extern AtomicInt g_binding_index;
extern AtomicInt g_play_session;
extern AtomicInt g_current_track_idx;
extern AtomicBool g_recording_active;

extern AtomicU64 g_cur_frame;
extern AtomicU64 g_total_frames;
extern AtomicBool g_seek_requested;
extern AtomicFloat g_seek_ratio;
extern AtomicFloat g_vu_level;
extern AtomicBool g_is_playing;
extern AtomicBool g_is_paused;

extern fs::path g_base_dir;
extern fs::path g_sounds_dir;
extern fs::path g_config_path;

void set_status_async(const std::string& text);
void trigger_ui_refresh();

void setup_virtual_audio_native();
void cleanup_virtual_audio_native();
void refresh_mic_list_data();
void scan_sounds_data();
void save_config();
void trigger_play(int index);
void toggle_recording();

void trigger_play_preview(const std::string& path, float start_sec, float end_sec, float gain, float fade_in, float fade_out);
FloatVec analyze_waveform(const std::string& filepath, int bins, float& out_duration_sec);
bool trim_and_save_audio(const std::string& src_path, float start_sec, float end_sec, float gain, float fade_in, float fade_out, std::string& out_new_name);

void voice_dsp_worker();
void hotkey_listener_evdev();
void hotkey_listener_x11();
std::string key_name(int code);

extern std::string g_saved_lang_code;
extern std::string g_saved_mic_id;
void save_all_settings();
void load_all_settings();

extern std::atomic<uint32_t> g_nexia_integrity;
uint32_t compute_nexia_sig(const char* str);

extern std::atomic<bool> g_minimize_to_tray;
extern std::atomic<bool> g_show_splash;
extern std::atomic<bool> g_auto_virtual_mic;
