#include "common.hpp"
#include <gtk/gtk.h>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <thread>
#include <map>
#include <vector>
#include <cstdio>
#include <cmath>

std::atomic<bool> g_running{true};
std::atomic<bool> g_stop_flag{false};
std::atomic<bool> g_is_playing{false};
std::atomic<bool> g_is_paused{false};
std::atomic<bool> g_real_mic_muted{false};
std::atomic<bool> g_limiter_enabled{true};
std::atomic<bool> g_overlap_mode{false};
std::atomic<bool> g_recording_active{false};
std::atomic<bool> g_rec_system_audio{false};
std::atomic<bool> g_auto_normalize{false};
std::atomic<bool> g_noise_gate{false};

std::atomic<float> g_mic_vol{1.0f};
std::atomic<float> g_local_vol{0.85f};
std::atomic<float> g_vu_level{0.0f};
std::atomic<uint64_t> g_cur_frame{0};
std::atomic<uint64_t> g_total_frames{0};
std::atomic<bool> g_seek_requested{false};
std::atomic<float> g_seek_ratio{0.0f};
std::atomic<int> g_play_session{0};
std::atomic<int> g_current_track_idx{-1};

std::atomic<float> g_voice_pitch{1.0f};
std::atomic<int> g_voice_effect{0};
std::atomic<float> g_voice_gain{1.0f};
std::atomic<bool> g_hear_self{false};
std::atomic<bool> g_mic_restart_req{false};

std::mutex g_mic_mtx;
MicList g_mic_devices;
std::string g_selected_mic;

std::mutex g_sounds_mtx;
SoundList g_sounds;
StringVec g_categories;
std::string g_active_category = "Все звуки";
std::string g_search_query;

std::mutex g_bind_mtx;
AtomicInt g_binding_index{-1};

fs::path g_base_dir;
fs::path g_sounds_dir;
fs::path g_config_path;

static GtkWidget* g_window = nullptr;
static GtkWidget* g_main_stack = nullptr;
static GtkWidget* g_listbox = nullptr;
static GtkWidget* g_cat_box = nullptr;
static GtkWidget* g_status_label = nullptr;
static GtkWidget* g_time_label = nullptr;
static GtkWidget* g_seek_scale = nullptr;
static GtkWidget* g_vu_bar = nullptr;
static GtkWidget* g_search_entry = nullptr;
static GtkWidget* g_set_mic_combo = nullptr;
static GtkWidget* g_active_voice_lbl = nullptr;
static GtkWidget* g_pitch_scale = nullptr;
static GtkWidget* g_gain_scale = nullptr;
static GtkWidget* g_rec_btn = nullptr;
static GtkWidget* g_mute_btn = nullptr;
static GtkWidget* g_nav_music_btn = nullptr;
static GtkWidget* g_nav_voice_btn = nullptr;
static GtkWidget* g_nav_set_btn = nullptr;
static GtkWidget* w_add_btn = nullptr;
static GtkWidget* w_stop_btn = nullptr;
static GtkWidget* w_pause_btn = nullptr;
static GtkWidget* w_mic_lbl = nullptr;
static GtkWidget* w_loc_lbl = nullptr;
static GtkWidget* w_pr_title = nullptr;
static GtkWidget* w_tn_title = nullptr;
static GtkWidget* w_p_lbl = nullptr;
static GtkWidget* w_g_lbl = nullptr;
static GtkWidget* w_hear_btn = nullptr;
static GtkWidget* w_v_btn0 = nullptr;
static GtkWidget* w_v_btn1 = nullptr;
static GtkWidget* w_v_btn2 = nullptr;
static GtkWidget* w_v_btn3 = nullptr;
static GtkWidget* w_ref_btn = nullptr;
static GtkWidget* w_recreate_btn = nullptr;

static bool g_user_dragging_seek = false;
static bool g_updating_mic_combo = false;
static bool g_updating_lang = false;
static int g_active_tab = 0;

struct LangPack {
    std::string code;
    std::string name;
    std::map<std::string, std::string> tr;
};

static int g_lang_idx = 0;

static std::vector<LangPack> g_langs = {
    {"ru", "Русский", {
        {"nav_music", "Саундборд"}, {"nav_voice", "Войсченджер"}, {"nav_set", "Настройки"},
        {"rec", "● Запись"}, {"rec_stop", "■ Стоп"},
        {"mic_on", "Микрофон: ВКЛ"}, {"mic_off", "Микрофон: ВЫКЛ"}, {"add", "+ Добавить"},
        {"stop", "Стоп"}, {"pause", "Пауза"}, {"resume", "Продолж."},
        {"search", "Поиск по названию..."}, {"mic_l", "В эфир:"}, {"loc_l", "В наушники:"},
        {"play", "▶ Играть"}, {"bind", "Клавиша"}, {"edit", "Ред."}, {"del_tip", "Удалить файл"},
        {"v_sec2", "Эффекты голоса"}, {"v_sec3", "Настройка тона и прослушка"},
        {"v_norm", "Обычный"}, {"v_chip", "Бурундук"}, {"v_demon", "Демон"}, {"v_robot", "Робот"},
        {"v_pitch", "Высота тона:"}, {"v_gain", "Громкость:"}, {"v_hear", "Слушать себя в наушниках"},
        {"v_refresh", "Обновить"}, {"v_recreate", "Пересоздать виртуальный микрофон"},
        {"s_mic_t", "Выбор микрофона"}, {"s_lang_t", "Язык интерфейса"}, {"s_lang_d", "Выберите язык меню и кнопок"},
        {"s_lim_t", "Лимитер громкости"}, {"s_lim_d", "Защищает от резких перепадов громкости"},
        {"s_ovl_t", "Наложение звуков"}, {"s_ovl_d", "Разрешает запускать несколько звуков одновременно"},
        {"s_gate_t", "Шумоподавление (Noise Gate)"}, {"s_gate_d", "Убирает фоновый шум в паузах"},
        {"s_norm_t", "Автонормализация при добавлении"}, {"s_norm_d", "Выравнивает громкость новых файлов"},
        {"s_sys_t", "Запись звука с компьютера"}, {"s_sys_d", "Кнопка «Запись» захватывает звук игр и браузера"},
        {"s_tray_t", "Сворачивать в трей при закрытии"}, {"s_tray_d", "Кнопка закрытия (×) прячет окно в трей вместо выхода"},
        {"s_spl_t", "Стартовая заставка NEXIA"}, {"s_spl_d", "Показывать фирменную анимацию при открытии программы"},
        {"s_vmic_t", "Автосоздание виртуального микрофона"}, {"s_vmic_d", "Создавать Sonomix автоматически при старте"},
        {"ed_title", "Редактор: "}, {"ed_cancel", "Отмена"}, {"ed_save", "Сохранить WAV"},
        {"ed_start", "Начало (сек):"}, {"ed_end", "Конец (сек):"}, {"ed_gain", "Громкость:"},
        {"ed_fi", "Плавный вход (с):"}, {"ed_fo", "Плавный выход (с):"}, {"ed_prev", "▶ Прослушать"},
        {"st_ready", "Готов • Sonomix"}, {"st_del", "Удалён: "}, {"cat_all", "Все звуки"}, {"cat_gen", "Общее"}, {"cat_rec", "Записи"}
    }},
    {"en", "English", {
        {"nav_music", "Soundboard"}, {"nav_voice", "Voice Changer"}, {"nav_set", "Settings"},
        {"rec", "● Record"}, {"rec_stop", "■ Stop"},
        {"mic_on", "Mic: ON"}, {"mic_off", "Mic: OFF"}, {"add", "+ Add Audio"},
        {"stop", "Stop"}, {"pause", "Pause"}, {"resume", "Resume"},
        {"search", "Search sounds..."}, {"mic_l", "Stream:"}, {"loc_l", "Headphones:"},
        {"play", "▶ Play"}, {"bind", "Hotkey"}, {"edit", "Edit"}, {"del_tip", "Delete file"},
        {"v_sec2", "Voice Presets"}, {"v_sec3", "Pitch & Monitoring"},
        {"v_norm", "Normal"}, {"v_chip", "Chipmunk"}, {"v_demon", "Demon"}, {"v_robot", "Robot"},
        {"v_pitch", "Pitch:"}, {"v_gain", "Gain:"}, {"v_hear", "Monitor my voice in headphones"},
        {"v_refresh", "Refresh"}, {"v_recreate", "Recreate virtual audio device"},
        {"s_mic_t", "Input Microphone"}, {"s_lang_t", "Interface Language"}, {"s_lang_d", "Choose UI language"},
        {"s_lim_t", "Volume Limiter"}, {"s_lim_d", "Prevents sudden volume spikes and clipping"},
        {"s_ovl_t", "Overlap Sounds"}, {"s_ovl_d", "Allow playing multiple sounds simultaneously"},
        {"s_gate_t", "Noise Gate"}, {"s_gate_d", "Cuts background room noise when silent"},
        {"s_norm_t", "Auto-Normalize Imports"}, {"s_norm_d", "Automatically balance volume of added files"},
        {"s_sys_t", "Record Desktop Audio"}, {"s_sys_d", "Record button captures PC audio instead of mic"},
        {"s_tray_t", "Minimize to Tray on Close"}, {"s_tray_d", "Hide window to system tray instead of quitting on (×)"},
        {"s_spl_t", "NEXIA Startup Animation"}, {"s_spl_d", "Show company splash animation on application launch"},
        {"s_vmic_t", "Auto-Create Virtual Mic"}, {"s_vmic_d", "Automatically create Sonomix device on startup"},
        {"ed_title", "Editor: "}, {"ed_cancel", "Cancel"}, {"ed_save", "Save WAV"},
        {"ed_start", "Start (sec):"}, {"ed_end", "End (sec):"}, {"ed_gain", "Volume:"},
        {"ed_fi", "Fade In (sec):"}, {"ed_fo", "Fade Out (sec):"}, {"ed_prev", "▶ Preview"},
        {"st_ready", "Ready • Sonomix"}, {"st_del", "Deleted: "}, {"cat_all", "All Sounds"}, {"cat_gen", "General"}, {"cat_rec", "Recordings"}
    }},
    {"fr", "Français", {
        {"nav_music", "Table de sons"}, {"nav_voice", "Modulateur"}, {"nav_set", "Paramètres"},
        {"rec", "● Enregistrer"}, {"rec_stop", "■ Arrêter"},
        {"mic_on", "Micro : ON"}, {"mic_off", "Micro : OFF"}, {"add", "+ Ajouter"},
        {"stop", "Stop"}, {"pause", "Pause"}, {"resume", "Reprendre"},
        {"search", "Rechercher un son..."}, {"mic_l", "Diffusion :"}, {"loc_l", "Casque :"},
        {"play", "▶ Lire"}, {"bind", "Touche"}, {"edit", "Éditer"}, {"del_tip", "Supprimer le fichier"},
        {"v_sec2", "Effets vocaux"}, {"v_sec3", "Hauteur et retour casque"},
        {"v_norm", "Normal"}, {"v_chip", "Tamia"}, {"v_demon", "Démon"}, {"v_robot", "Robot"},
        {"v_pitch", "Hauteur :"}, {"v_gain", "Volume :"}, {"v_hear", "Écouter ma voix au casque"},
        {"v_refresh", "Actualiser"}, {"v_recreate", "Recréer le périphérique virtuel"},
        {"s_mic_t", "Microphone d'entrée"}, {"s_lang_t", "Langue de l'interface"}, {"s_lang_d", "Choisissez la langue des menus"},
        {"s_lim_t", "Limiteur de volume"}, {"s_lim_d", "Évite les pics sonores trop forts"},
        {"s_ovl_t", "Superposition des sons"}, {"s_ovl_d", "Permet de jouer plusieurs sons en même temps"},
        {"s_gate_t", "Réduction de bruit (Noise Gate)"}, {"s_gate_d", "Coupe les bruits de fond pendant les silences"},
        {"s_norm_t", "Normalisation automatique"}, {"s_norm_d", "Équilibre le volume des fichiers ajoutés"},
        {"s_sys_t", "Enregistrer l'audio du PC"}, {"s_sys_d", "Enregistre le son du système au lieu du micro"},
        {"s_tray_t", "Réduire dans la zone de notification"}, {"s_tray_d", "Masquer la fenêtre au lieu de quitter sur (×)"},
        {"s_spl_t", "Animation de démarrage NEXIA"}, {"s_spl_d", "Afficher l'animation au lancement"},
        {"s_vmic_t", "Micro virtuel automatique"}, {"s_vmic_d", "Créer Sonomix automatiquement au démarrage"},
{"ed_title", "Éditeur : "}, {"ed_cancel", "Annuler"}, {"ed_save", "Enregistrer WAV"},
{"ed_start", "Début (s) :"}, {"ed_end", "Fin (s) :"}, {"ed_gain", "Volume :"},
{"ed_fi", "Fondu entrée (s) :"}, {"ed_fo", "Fondu sortie (s) :"}, {"ed_prev", "▶ Écouter"},
{"st_ready", "Prêt • Sonomix"}, {"st_del", "Supprimé : "}, {"cat_all", "Tous les sons"}, {"cat_gen", "Général"}, {"cat_rec", "Enregistrements"}
}},
{"es", "Español", {
{"nav_music", "Panel de sonidos"}, {"nav_voice", "Cambiador de voz"}, {"nav_set", "Ajustes"},
{"rec", "● Grabar"}, {"rec_stop", "■ Detener"},
{"mic_on", "Mic: ON"}, {"mic_off", "Mic: OFF"}, {"add", "+ Añadir"},
{"stop", "Detener"}, {"pause", "Pausa"}, {"resume", "Reanudar"},
{"search", "Buscar sonidos..."}, {"mic_l", "Emisión:"}, {"loc_l", "Auriculares:"},
{"play", "▶ Reproducir"}, {"bind", "Tecla"}, {"edit", "Editar"}, {"del_tip", "Eliminar archivo"},
{"v_sec2", "Efectos de voz"}, {"v_sec3", "Tono y monitorización"},
{"v_norm", "Normal"}, {"v_chip", "Ardilla"}, {"v_demon", "Demonio"}, {"v_robot", "Robot"},
{"v_pitch", "Tono:"}, {"v_gain", "Ganancia:"}, {"v_hear", "Escuchar mi voz en auriculares"},
{"v_refresh", "Actualizar"}, {"v_recreate", "Recrear dispositivo virtual"},
{"s_mic_t", "Micrófono de entrada"}, {"s_lang_t", "Idioma de la interfaz"}, {"s_lang_d", "Seleccione el idioma de los menús"},
{"s_lim_t", "Limitador de volumen"}, {"s_lim_d", "Evita subidas bruscas de volumen"},
{"s_ovl_t", "Superposición de sonidos"}, {"s_ovl_d", "Permite reproducir varios sonidos a la vez"},
{"s_gate_t", "Puerta de ruido (Noise Gate)"}, {"s_gate_d", "Elimina el ruido de fondo en los silencios"},
{"s_norm_t", "Normalización automática"}, {"s_norm_d", "Equilibra el volumen de los archivos nuevos"},
{"s_sys_t", "Grabar audio del sistema"}, {"s_sys_d", "El botón Grabar captura el audio del PC"},
        {"s_tray_t", "Minimizar a la bandeja al cerrar"}, {"s_tray_d", "Ocultar ventana en lugar de salir al pulsar (×)"},
        {"s_spl_t", "Animación de inicio NEXIA"}, {"s_spl_d", "Mostrar animación corporativa al abrir"},
        {"s_vmic_t", "Crear micrófono virtual automático"}, {"s_vmic_d", "Crear Sonomix automáticamente al iniciar"},
{"ed_title", "Editor: "}, {"ed_cancel", "Cancelar"}, {"ed_save", "Guardar WAV"},
{"ed_start", "Inicio (s):"}, {"ed_end", "Fin (s):"}, {"ed_gain", "Volumen:"},
{"ed_fi", "Entrada suave (s):"}, {"ed_fo", "Salida suave (s):"}, {"ed_prev", "▶ Escuchar"},
{"st_ready", "Listo • Sonomix"}, {"st_del", "Eliminado: "}, {"cat_all", "Todos"}, {"cat_gen", "General"}, {"cat_rec", "Grabaciones"}
}}
};
static const char* TR(const std::string& key) {
    if (g_langs.empty()) return key.c_str();
    int idx = std::clamp(g_lang_idx, 0, (int)g_langs.size() - 1);
    const auto& mp = g_langs.at(idx).tr;
    auto it = mp.find(key);
    if (it != mp.end()) return it->second.c_str();
    return key.c_str();
}

static gboolean idle_set_status_cb(gpointer data) {
    auto* str = static_cast<std::string*>(data);
    if (g_status_label && GTK_IS_LABEL(g_status_label)) {
        gtk_label_set_text(GTK_LABEL(g_status_label), str->c_str());
    }
    delete str;
    return G_SOURCE_REMOVE;
}

void set_status_async(const std::string& text) {
    g_idle_add(idle_set_status_cb, new std::string(text));
}

void update_mic_combo_ui() {
    if (!g_set_mic_combo || !GTK_IS_COMBO_BOX_TEXT(g_set_mic_combo)) return;
    g_updating_mic_combo = true;
    gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(g_set_mic_combo));
    MutexLock lk(g_mic_mtx);
    int act = 0;
    for (size_t i = 0; i < g_mic_devices.size(); ++i) {
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(g_set_mic_combo), g_mic_devices.at(i).label.c_str());
        if (g_mic_devices.at(i).id == g_selected_mic) act = (int)i;
    }
    if (!g_mic_devices.empty()) gtk_combo_box_set_active(GTK_COMBO_BOX(g_set_mic_combo), act);
    g_updating_mic_combo = false;
}

static gboolean idle_update_mic_cb(gpointer) {
    update_mic_combo_ui();
    return G_SOURCE_REMOVE;
}

static void apply_selected_mic_to_system(const std::string& mic_id) {
    if (mic_id.empty() || mic_id == "@DEFAULT_SOURCE@") return;
    std::string cmd = "pactl set-default-source \"" + mic_id + "\" >/dev/null 2>&1";
    int r = system(cmd.c_str());
    (void)r;
}

static void bg_setup_audio_thread() {
    setup_virtual_audio_native();
    std::string chosen;
    {
        MutexLock lk(g_mic_mtx);
        if (!g_saved_mic_id.empty()) {
            for (const auto& m : g_mic_devices) {
                if (m.id == g_saved_mic_id) {
                    g_selected_mic = g_saved_mic_id;
                    break;
                }
            }
        }
        chosen = g_selected_mic;
        g_mic_restart_req.store(true);
    }
    apply_selected_mic_to_system(chosen);
    g_idle_add(idle_update_mic_cb, nullptr);
}

static void bg_refresh_mics_thread() {
    refresh_mic_list_data();
    g_idle_add(idle_update_mic_cb, nullptr);
}

void rebuild_list_ui();
void rebuild_categories_ui();

static void set_nav_btn_style(GtkWidget* w, bool active) {
    if (!w) return;
    GtkStyleContext* ctx = gtk_widget_get_style_context(w);
    if (active) gtk_style_context_add_class(ctx, "tab-active");
    else gtk_style_context_remove_class(ctx, "tab-active");
}

static void update_nav_styles() {
    set_nav_btn_style(g_nav_music_btn, g_active_tab == 0);
    set_nav_btn_style(g_nav_voice_btn, g_active_tab == 1);
    set_nav_btn_style(g_nav_set_btn, g_active_tab == 2);
}

static void switch_tab(int tab) {
    g_active_tab = tab;
    update_nav_styles();
    if (!g_main_stack) return;
    if (tab == 0) gtk_stack_set_visible_child_name(GTK_STACK(g_main_stack), "music_page");
    else if (tab == 1) gtk_stack_set_visible_child_name(GTK_STACK(g_main_stack), "voice_page");
    else if (tab == 2) {
        update_mic_combo_ui();
        std::thread(bg_refresh_mics_thread).detach();
        gtk_stack_set_visible_child_name(GTK_STACK(g_main_stack), "settings_page");
    }
}

struct DynamicLabel {
    GtkWidget* lbl;
    std::string key;
};
static std::vector<DynamicLabel> g_dyn_labels;

static GtkWidget* make_tr_label(const std::string& key, const char* css_class = nullptr) {
    GtkWidget* l = gtk_label_new(TR(key));
    gtk_widget_set_halign(l, GTK_ALIGN_START);
    if (css_class) gtk_style_context_add_class(gtk_widget_get_style_context(l), css_class);
    g_dyn_labels.push_back({l, key});
    return l;
}

static void apply_language_ui() {
    if (g_updating_lang) return;
    g_updating_lang = true;
if (g_nav_music_btn) gtk_button_set_label(GTK_BUTTON(g_nav_music_btn), TR("nav_music"));
if (g_nav_voice_btn) gtk_button_set_label(GTK_BUTTON(g_nav_voice_btn), TR("nav_voice"));
if (g_nav_set_btn) gtk_button_set_label(GTK_BUTTON(g_nav_set_btn), TR("nav_set"));
if (g_rec_btn) gtk_button_set_label(GTK_BUTTON(g_rec_btn), g_recording_active.load() ? TR("rec_stop") : TR("rec"));
if (g_mute_btn) gtk_button_set_label(GTK_BUTTON(g_mute_btn), g_real_mic_muted.load() ? TR("mic_off") : TR("mic_on"));
if (w_add_btn) gtk_button_set_label(GTK_BUTTON(w_add_btn), TR("add"));
if (w_stop_btn) gtk_button_set_label(GTK_BUTTON(w_stop_btn), TR("stop"));
if (w_pause_btn) gtk_button_set_label(GTK_BUTTON(w_pause_btn), TR("pause"));
if (g_search_entry) gtk_entry_set_placeholder_text(GTK_ENTRY(g_search_entry), TR("search"));
if (w_mic_lbl) gtk_label_set_text(GTK_LABEL(w_mic_lbl), TR("mic_l"));
if (w_loc_lbl) gtk_label_set_text(GTK_LABEL(w_loc_lbl), TR("loc_l"));
if (w_pr_title) gtk_label_set_text(GTK_LABEL(w_pr_title), TR("v_sec2"));
if (w_tn_title) gtk_label_set_text(GTK_LABEL(w_tn_title), TR("v_sec3"));
if (w_p_lbl) gtk_label_set_text(GTK_LABEL(w_p_lbl), TR("v_pitch"));
if (w_g_lbl) gtk_label_set_text(GTK_LABEL(w_g_lbl), TR("v_gain"));
if (w_hear_btn) gtk_button_set_label(GTK_BUTTON(w_hear_btn), TR("v_hear"));
if (w_v_btn0) gtk_button_set_label(GTK_BUTTON(w_v_btn0), TR("v_norm"));
if (w_v_btn1) gtk_button_set_label(GTK_BUTTON(w_v_btn1), TR("v_chip"));
if (w_v_btn2) gtk_button_set_label(GTK_BUTTON(w_v_btn2), TR("v_demon"));
if (w_v_btn3) gtk_button_set_label(GTK_BUTTON(w_v_btn3), TR("v_robot"));
    if (w_ref_btn) gtk_button_set_label(GTK_BUTTON(w_ref_btn), TR("v_refresh"));
    if (w_recreate_btn) gtk_button_set_label(GTK_BUTTON(w_recreate_btn), TR("v_recreate"));
for (const auto& dl : g_dyn_labels) {
    if (dl.lbl && GTK_IS_LABEL(dl.lbl)) gtk_label_set_text(GTK_LABEL(dl.lbl), TR(dl.key));
}
rebuild_list_ui();
g_updating_lang = false;
}
static void on_cat_clicked(GtkButton* btn, gpointer) {
g_active_category = gtk_button_get_label(btn);
rebuild_categories_ui();
rebuild_list_ui();
}
static void free_cat_str(gpointer data, GClosure*) {
delete (std::string*)(data);
}
static std::string tr_category_name(const std::string& raw) {
    if (raw == "Все звуки") return TR("cat_all");
    if (raw == "Общее") return TR("cat_gen");
    if (raw == "Записи") return TR("cat_rec");
    return raw;
}

void rebuild_categories_ui() {
if (!g_cat_box) return;
GList* children = gtk_container_get_children(GTK_CONTAINER(g_cat_box));
for (GList* l = children; l != nullptr; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
g_list_free(children);
StringVec cats;
{ MutexLock lock(g_sounds_mtx); cats = g_categories; }
for (const auto& c : cats) {
GtkWidget* btn = gtk_button_new_with_label(tr_category_name(c).c_str());
        g_object_set_data_full(G_OBJECT(btn), "raw_cat", g_strdup(c.c_str()), g_free);
GtkStyleContext* ctx = gtk_widget_get_style_context(btn);
gtk_style_context_add_class(ctx, "cat-pill");
if (c == g_active_category) gtk_style_context_add_class(ctx, "cat-pill-active");
g_signal_connect(btn, "clicked", G_CALLBACK(on_cat_clicked), nullptr);
gtk_box_pack_start(GTK_BOX(g_cat_box), btn, FALSE, FALSE, 0);
}
gtk_widget_show_all(g_cat_box);
}
struct WaveEditorCtx {
std::string path;
std::string name;
float duration = 1.0f;
float start_sec = 0.0f;
float end_sec = 1.0f;
float gain = 1.0f;
float fade_in = 0.0f;
float fade_out = 0.0f;
FloatVec peaks;
GtkWidget* area = nullptr;
GtkWidget* start_sc = nullptr;
GtkWidget* end_sc = nullptr;
GtkWidget* gain_sc = nullptr;
GtkWidget* fi_sc = nullptr;
GtkWidget* fo_sc = nullptr; guint timer_id = 0; gint64 preview_start_us = 0; bool preview_active = false;
};
static gboolean on_wave_draw(GtkWidget* w, cairo_t* cr, gpointer data) {
    auto* ctx = static_cast<WaveEditorCtx*>(data);
    int width = gtk_widget_get_allocated_width(w);
    int height = gtk_widget_get_allocated_height(w);

    cairo_set_source_rgb(cr, 0.07, 0.08, 0.10);
    cairo_rectangle(cr, 0, 0, width, height);
    cairo_fill(cr);

    double x1 = (ctx->duration > 0.0f) ? (ctx->start_sec / ctx->duration) * width : 0.0;
    double x2 = (ctx->duration > 0.0f) ? (ctx->end_sec / ctx->duration) * width : width;

    cairo_set_source_rgba(cr, 0.22, 0.55, 0.99, 0.18);
    cairo_rectangle(cr, x1, 0, std::max(1.0, x2 - x1), height);
    cairo_fill(cr);

    if (!ctx->peaks.empty()) {
        double step = (double)width / (double)ctx->peaks.size();
        for (size_t i = 0; i < ctx->peaks.size(); ++i) {
            double px = i * step;
            bool inside = (px >= x1 && px <= x2);
            if (inside) cairo_set_source_rgb(cr, 0.25, 0.73, 0.31);
            else cairo_set_source_rgb(cr, 0.30, 0.34, 0.42);
            double amp = std::clamp(ctx->peaks.at(i) * ctx->gain, 0.02f, 1.0f);
            double bar_h = amp * (height - 14);
            cairo_rectangle(cr, px, (height - bar_h) * 0.5, std::max(1.5, step - 1.0), bar_h);
            cairo_fill(cr);
        }
    }

    cairo_set_source_rgb(cr, 0.25, 0.85, 0.45);
    cairo_set_line_width(cr, 2.0);
    cairo_move_to(cr, x1, 0); cairo_line_to(cr, x1, height); cairo_stroke(cr);

    cairo_set_source_rgb(cr, 0.22, 0.55, 0.99);
    cairo_move_to(cr, x2, 0); cairo_line_to(cr, x2, height); cairo_stroke(cr);

    if ((ctx->preview_active || g_is_playing.load()) && ctx->duration > 0.0f) {
        double cur_sec = ctx->start_sec;
        if (!g_is_paused.load()) {
            double elapsed = (double)(g_get_monotonic_time() - ctx->preview_start_us) / 1000000.0;
            cur_sec = ctx->start_sec + elapsed;
            if (cur_sec >= ctx->end_sec) {
                ctx->preview_active = false;
                cur_sec = ctx->end_sec;
            }
        } else {
            cur_sec = (double)g_cur_frame.load() / 48000.0;
        }
        double x_cur = std::clamp((cur_sec / ctx->duration) * width, x1, x2);
        if (x_cur > x1) {
            cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.14);
            cairo_rectangle(cr, x1, 0, x_cur - x1, height);
            cairo_fill(cr);
        }
        // Яркая вертикальная линия Playhead
        cairo_set_source_rgba(cr, 1.0, 0.85, 0.20, 0.98);
        cairo_set_line_width(cr, 2.5);
        cairo_move_to(cr, x_cur, 0);
        cairo_line_to(cr, x_cur, height);
        cairo_stroke(cr);

        // Треугольный указатель сверху
        cairo_move_to(cr, x_cur - 6.0, 0.0);
        cairo_line_to(cr, x_cur + 6.0, 0.0);
        cairo_line_to(cr, x_cur, 9.0);
        cairo_close_path(cr);
        cairo_fill(cr);

        // Плашка с точным временем в секундах рядом с линией
        char tbuf[32];
        snprintf(tbuf, sizeof(tbuf), "%.2fs", cur_sec);
        cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(cr, 11.5);
        cairo_text_extents_t te;
        cairo_text_extents(cr, tbuf, &te);
        double bx = std::min((double)width - te.width - 10.0, x_cur + 5.0);
        cairo_set_source_rgba(cr, 0.08, 0.09, 0.11, 0.88);
        cairo_rectangle(cr, bx - 3.0, 4.0, te.width + 6.0, 16.0);
        cairo_fill(cr);
        cairo_set_source_rgba(cr, 1.0, 0.88, 0.30, 1.0);
        cairo_move_to(cr, bx, 16.0);
        cairo_show_text(cr, tbuf);
    }
    return FALSE;
}

static gboolean on_wave_timer_tick(gpointer data) {
    auto* ctx = static_cast<WaveEditorCtx*>(data);
    if (ctx && ctx->area && GTK_IS_WIDGET(ctx->area)) {
        gtk_widget_queue_draw(ctx->area);
    }
    return G_SOURCE_CONTINUE;
}

static void on_wave_param_changed(GtkRange*, gpointer data) {
    auto* ctx = static_cast<WaveEditorCtx*>(data);
    ctx->start_sec = (float)gtk_range_get_value(GTK_RANGE(ctx->start_sc));
    ctx->end_sec = (float)gtk_range_get_value(GTK_RANGE(ctx->end_sc));
    if (ctx->end_sec <= ctx->start_sec + 0.05f) ctx->end_sec = std::min(ctx->duration, ctx->start_sec + 0.05f);
    ctx->gain = (float)gtk_range_get_value(GTK_RANGE(ctx->gain_sc));
    ctx->fade_in = (float)gtk_range_get_value(GTK_RANGE(ctx->fi_sc));
    ctx->fade_out = (float)gtk_range_get_value(GTK_RANGE(ctx->fo_sc));
    if (ctx->area) gtk_widget_queue_draw(ctx->area);
}

static void on_wave_preview_clicked(GtkButton*, gpointer data) {
    auto* ctx = static_cast<WaveEditorCtx*>(data);
    g_is_paused.store(false);
    ctx->preview_start_us = g_get_monotonic_time();
    ctx->preview_active = true;
    trigger_play_preview(ctx->path, ctx->start_sec, ctx->end_sec, ctx->gain, ctx->fade_in, ctx->fade_out);
}

static void on_wave_pause_clicked(GtkButton* b, gpointer data) {
    auto* ctx = static_cast<WaveEditorCtx*>(data);
    if (!g_is_playing.load() && (!ctx || !ctx->preview_active)) return;
    bool p = !g_is_paused.load();
    g_is_paused.store(p);
    if (!p && ctx && ctx->preview_active) {
        double cur_sec = (double)g_cur_frame.load() / 48000.0;
        if (cur_sec >= ctx->start_sec && cur_sec <= ctx->end_sec) {
            ctx->preview_start_us = g_get_monotonic_time() - (gint64)((cur_sec - ctx->start_sec) * 1000000.0);
        }
    }
    gtk_button_set_label(b, p ? TR("resume") : TR("pause"));
}

static void on_wave_stop_clicked(GtkButton*, gpointer data) {
    auto* ctx = static_cast<WaveEditorCtx*>(data);
    if (ctx) ctx->preview_active = false;
    g_stop_flag.store(true);
    g_is_paused.store(false);
}

static void open_wave_editor_dialog(const SoundItem& item) {
if (item.path.empty() || !fs::exists(item.path)) {
set_status_async("Файл не найден");
return;
}
auto* ctx = new WaveEditorCtx();
ctx->path = item.path;
ctx->name = item.name;
ctx->gain = item.gain;
ctx->peaks = analyze_waveform(item.path, 160, ctx->duration);
if (ctx->duration < 0.1f) ctx->duration = 1.0f;
ctx->start_sec = 0.0f;
ctx->end_sec = ctx->duration;
GtkWidget* dlg = gtk_dialog_new_with_buttons((std::string(TR("ed_title")) + item.name).c_str(),
GTK_WINDOW(g_window), GTK_DIALOG_MODAL,
"Отмена", GTK_RESPONSE_CANCEL,
"Сохранить WAV", GTK_RESPONSE_ACCEPT, nullptr);
gtk_window_set_default_size(GTK_WINDOW(dlg), 660, 420);
GtkWidget* content = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
gtk_widget_set_margin_start(vbox, 14);
gtk_widget_set_margin_end(vbox, 14);
gtk_widget_set_margin_top(vbox, 10);
ctx->area = gtk_drawing_area_new();
gtk_widget_set_size_request(ctx->area, 620, 140);
gtk_widget_add_events(ctx->area, GDK_BUTTON_PRESS_MASK);
g_signal_connect(ctx->area, "draw", G_CALLBACK(on_wave_draw), ctx);
g_signal_connect(ctx->area, "button-press-event", G_CALLBACK(+[](GtkWidget* w, GdkEventButton* ev, gpointer d) -> gboolean {
    auto* c = static_cast<WaveEditorCtx*>(d);
    int aw = gtk_widget_get_allocated_width(w);
    if (aw > 0 && c->duration > 0.0f) {
        double click_sec = std::clamp((ev->x / (double)aw) * c->duration, 0.0, (double)c->end_sec - 0.05);
        gtk_range_set_value(GTK_RANGE(c->start_sc), click_sec);
        if (c->preview_active) on_wave_preview_clicked(nullptr, c);
    }
    return TRUE;
}), ctx);
gtk_box_pack_start(GTK_BOX(vbox), ctx->area, FALSE, FALSE, 0);
auto add_ed_slider = [&](const char* lbl, double min_v, double max_v, double step, double init_v) -> GtkWidget* {
GtkWidget* r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
GtkWidget* l = gtk_label_new(lbl);
gtk_widget_set_size_request(l, 150, -1);
gtk_widget_set_halign(l, GTK_ALIGN_START);
GtkWidget* sc = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, min_v, max_v, step);
gtk_range_set_value(GTK_RANGE(sc), init_v);
gtk_widget_set_hexpand(sc, TRUE);
gtk_box_pack_start(GTK_BOX(r), l, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(r), sc, TRUE, TRUE, 0);
gtk_box_pack_start(GTK_BOX(vbox), r, FALSE, FALSE, 0);
return sc;
};
double max_dur = std::max(0.2, (double)ctx->duration);
ctx->start_sc = add_ed_slider(TR("ed_start"), 0.0, max_dur - 0.05, 0.02, 0.0);
ctx->end_sc = add_ed_slider(TR("ed_end"), 0.05, max_dur, 0.02, max_dur);
ctx->gain_sc = add_ed_slider(TR("ed_gain"), 0.2, 2.5, 0.05, item.gain);
double max_fade = std::max(0.1, std::min(3.0, max_dur * 0.5));
ctx->fi_sc = add_ed_slider(TR("ed_fi"), 0.0, max_fade, 0.05, 0.0);
ctx->fo_sc = add_ed_slider(TR("ed_fo"), 0.0, max_fade, 0.05, 0.0);
g_signal_connect(ctx->start_sc, "value-changed", G_CALLBACK(on_wave_param_changed), ctx);
g_signal_connect(ctx->end_sc, "value-changed", G_CALLBACK(on_wave_param_changed), ctx);
g_signal_connect(ctx->gain_sc, "value-changed", G_CALLBACK(on_wave_param_changed), ctx);
g_signal_connect(ctx->fi_sc, "value-changed", G_CALLBACK(on_wave_param_changed), ctx);
g_signal_connect(ctx->fo_sc, "value-changed", G_CALLBACK(on_wave_param_changed), ctx);
GtkWidget* ctrl = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
GtkWidget* prev_btn = gtk_button_new_with_label(TR("ed_prev"));
gtk_style_context_add_class(gtk_widget_get_style_context(prev_btn), "green-btn");
g_signal_connect(prev_btn, "clicked", G_CALLBACK(on_wave_preview_clicked), ctx);
GtkWidget* p_btn = gtk_button_new_with_label(TR("pause"));
g_signal_connect(p_btn, "clicked", G_CALLBACK(on_wave_pause_clicked), ctx);
GtkWidget* s_btn = gtk_button_new_with_label("Стоп");
gtk_style_context_add_class(gtk_widget_get_style_context(s_btn), "blue-btn");
g_signal_connect(s_btn, "clicked", G_CALLBACK(on_wave_stop_clicked), ctx);
gtk_box_pack_start(GTK_BOX(ctrl), prev_btn, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(ctrl), p_btn, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(ctrl), s_btn, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(vbox), ctrl, FALSE, FALSE, 4);
gtk_container_add(GTK_CONTAINER(content), vbox);
gtk_widget_show_all(dlg);
guint wave_tid = g_timeout_add(30, on_wave_timer_tick, ctx);
int resp = gtk_dialog_run(GTK_DIALOG(dlg));
g_source_remove(wave_tid);
g_stop_flag.store(true);
if (resp == GTK_RESPONSE_ACCEPT) {
std::string new_name;
if (trim_and_save_audio(ctx->path, ctx->start_sec, ctx->end_sec, ctx->gain, ctx->fade_in, ctx->fade_out, new_name)) {
scan_sounds_data();
rebuild_categories_ui();
rebuild_list_ui();
set_status_async("Сохранено: " + new_name);
}
}
gtk_widget_destroy(dlg);
delete ctx;
}
static void on_play_item_clicked(GtkButton*, gpointer u) {
int idx = GPOINTER_TO_INT(u);
g_is_paused.store(false);
trigger_play(idx);
}
static void on_bind_item_clicked(GtkButton* b, gpointer u) {
int idx = GPOINTER_TO_INT(u);
g_binding_index.store(idx);
gtk_button_set_label(b, "Клавиша...");
set_status_async("Нажмите любую клавишу на клавиатуре для назначения...");
}
static void on_delete_item_clicked(GtkButton*, gpointer u) {
    int idx = GPOINTER_TO_INT(u);
    std::string del_path, del_name;
    {
        MutexLock lk(g_sounds_mtx);
        if (idx < 0 || idx >= (int)g_sounds.size()) return;
        del_path = g_sounds.at(idx).path;
        del_name = g_sounds.at(idx).name;
    }
    g_stop_flag.store(true);
    std::error_code ec;
    if (!del_path.empty() && fs::exists(del_path, ec)) {
        fs::remove(del_path, ec);
    }
    scan_sounds_data();
    rebuild_categories_ui();
    rebuild_list_ui();
    save_config();
    set_status_async(std::string(TR("st_del")) + del_name);
}

static void on_edit_item_clicked(GtkButton*, gpointer u) {
int idx = GPOINTER_TO_INT(u);
SoundItem copy;
{
MutexLock lk(g_sounds_mtx);
if (idx < 0 || idx >= (int)g_sounds.size()) return;
copy = g_sounds.at(idx);
}
open_wave_editor_dialog(copy);
}
// ==============================================================================
// ВСТРОЕННАЯ ВНУТРИ ГЛАВНОГО ОКНА ПАНЕЛЬ НАСТРОЕК ПЕСНИ (БЕЗ МОДАЛЬНЫХ ОКОН)
// ==============================================================================
static int g_fx_edit_idx = -1;
static std::string g_fx_prev_page = "soundboard_page";
static GtkWidget* g_fx_title_lbl = nullptr;
static GtkWidget* g_fx_sc_gain = nullptr;
static GtkWidget* g_fx_sc_bass = nullptr;
static GtkWidget* g_fx_sc_treb = nullptr;
static GtkWidget* g_fx_sc_spd = nullptr;

static void on_fx_back_clicked(GtkButton*, gpointer) {
    if (g_main_stack) {
        gtk_stack_set_visible_child_name(GTK_STACK(g_main_stack), g_fx_prev_page.c_str());
    }
}

static void on_fx_save_clicked(GtkButton*, gpointer) {
    int idx = g_fx_edit_idx;
    std::string nm;
    {
        MutexLock lk(g_sounds_mtx);
        if (idx >= 0 && idx < (int)g_sounds.size()) {
            g_sounds.at(idx).gain = (float)gtk_range_get_value(GTK_RANGE(g_fx_sc_gain));
            g_sounds.at(idx).bass = (float)gtk_range_get_value(GTK_RANGE(g_fx_sc_bass));
            g_sounds.at(idx).treble = (float)gtk_range_get_value(GTK_RANGE(g_fx_sc_treb));
            g_sounds.at(idx).speed = (float)gtk_range_get_value(GTK_RANGE(g_fx_sc_spd));
            nm = g_sounds.at(idx).name;
        }
    }
    save_config();
    if (!nm.empty()) set_status_async("Сохранены настройки трека: " + nm);
    on_fx_back_clicked(nullptr, nullptr);
}

static void on_fx_reset_clicked(GtkButton*, gpointer) {
    if (g_fx_sc_gain) gtk_range_set_value(GTK_RANGE(g_fx_sc_gain), 1.0);
    if (g_fx_sc_bass) gtk_range_set_value(GTK_RANGE(g_fx_sc_bass), 0.0);
    if (g_fx_sc_treb) gtk_range_set_value(GTK_RANGE(g_fx_sc_treb), 0.0);
    if (g_fx_sc_spd) gtk_range_set_value(GTK_RANGE(g_fx_sc_spd), 1.0);
}

static void on_fx_del_clicked(GtkButton*, gpointer) {
    int idx = g_fx_edit_idx;
    on_fx_back_clicked(nullptr, nullptr);
    if (idx >= 0) on_delete_item_clicked(nullptr, GINT_TO_POINTER(idx));
}

static void open_track_fx_dialog(int idx) {
    SoundItem copy;
    {
        MutexLock lk(g_sounds_mtx);
        if (idx < 0 || idx >= (int)g_sounds.size()) return;
        copy = g_sounds.at(idx);
    }
    g_fx_edit_idx = idx;
    if (g_main_stack) {
        const char* cur = gtk_stack_get_visible_child_name(GTK_STACK(g_main_stack));
        if (cur && std::string(cur) != "track_fx_page") g_fx_prev_page = cur;
    }
    if (g_fx_title_lbl) {
        gtk_label_set_text(GTK_LABEL(g_fx_title_lbl), ("Настройки песни: " + copy.name).c_str());
    }
    if (g_fx_sc_gain) gtk_range_set_value(GTK_RANGE(g_fx_sc_gain), copy.gain);
    if (g_fx_sc_bass) gtk_range_set_value(GTK_RANGE(g_fx_sc_bass), copy.bass);
    if (g_fx_sc_treb) gtk_range_set_value(GTK_RANGE(g_fx_sc_treb), copy.treble);
    if (g_fx_sc_spd) gtk_range_set_value(GTK_RANGE(g_fx_sc_spd), copy.speed);

    if (g_main_stack) {
        gtk_stack_set_visible_child_name(GTK_STACK(g_main_stack), "track_fx_page");
    }
}


static int g_ren_edit_idx = -1;
static std::string g_ren_prev_page = "soundboard_page";
static GtkWidget* g_ren_entry = nullptr;

static void on_ren_back_clicked(GtkButton*, gpointer) {
    if (g_main_stack) {
        gtk_stack_set_visible_child_name(GTK_STACK(g_main_stack), g_ren_prev_page.c_str());
    }
}

static void on_ren_save_clicked(GtkButton*, gpointer) {
    int idx = g_ren_edit_idx;
    if (!g_ren_entry) return;
    std::string raw_name = gtk_entry_get_text(GTK_ENTRY(g_ren_entry));
    while (!raw_name.empty() && (raw_name.front() == ' ' || raw_name.front() == '\t')) raw_name.erase(raw_name.begin());
    while (!raw_name.empty() && (raw_name.back() == ' ' || raw_name.back() == '\t')) raw_name.pop_back();
    if (raw_name.empty()) {
        on_ren_back_clicked(nullptr, nullptr);
        return;
    }

    std::string final_name;
    {
        MutexLock lk(g_sounds_mtx);
        if (idx >= 0 && idx < (int)g_sounds.size()) {
            fs::path old_p(g_sounds.at(idx).path);
            std::string ext = old_p.extension().string();
            fs::path new_stem(raw_name);
            if (new_stem.extension().string() != ext) {
                final_name = raw_name + ext;
            } else {
                final_name = raw_name;
            }
            fs::path new_p = old_p.parent_path() / final_name;
            if (new_p != old_p && !fs::exists(new_p)) {
                std::error_code ec;
                fs::rename(old_p, new_p, ec);
                if (!ec) {
                    g_sounds.at(idx).path = new_p.string();
                    g_sounds.at(idx).name = final_name;
                } else {
                    final_name.clear();
                }
            }
        }
    }
    if (!final_name.empty()) {
        save_config();
        rebuild_list_ui();
        set_status_async("Переименовано в: " + final_name);
    }
    on_ren_back_clicked(nullptr, nullptr);
}

static void open_track_rename_panel(int idx) {
    SoundItem copy;
    {
        MutexLock lk(g_sounds_mtx);
        if (idx < 0 || idx >= (int)g_sounds.size()) return;
        copy = g_sounds.at(idx);
    }
    g_ren_edit_idx = idx;
    if (g_main_stack) {
        const char* cur = gtk_stack_get_visible_child_name(GTK_STACK(g_main_stack));
        if (cur && std::string(cur) != "track_ren_page") g_ren_prev_page = cur;
    }
    if (g_ren_entry) {
        fs::path p(copy.name);
        gtk_entry_set_text(GTK_ENTRY(g_ren_entry), p.stem().string().c_str());
        gtk_widget_grab_focus(g_ren_entry);
    }
    if (g_main_stack) {
        gtk_stack_set_visible_child_name(GTK_STACK(g_main_stack), "track_ren_page");
    }
}

static void on_ctx_ren_clicked(GtkMenuItem*, gpointer u) { open_track_rename_panel(GPOINTER_TO_INT(u)); }

static void on_ctx_fx_clicked(GtkMenuItem*, gpointer u) { open_track_fx_dialog(GPOINTER_TO_INT(u)); }
static void on_ctx_edit_clicked(GtkMenuItem*, gpointer u) { on_edit_item_clicked(nullptr, u); }
static void on_ctx_del_clicked(GtkMenuItem*, gpointer u) { on_delete_item_clicked(nullptr, u); }

static gboolean on_row_button_press(GtkWidget* w, GdkEventButton* ev, gpointer) {
    if (ev->type == GDK_BUTTON_PRESS && ev->button == 3) {
        int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "sound_idx"));
        GtkWidget* menu = gtk_menu_new();

        GtkWidget* mi_fx = gtk_menu_item_new_with_label("Настройки песни (Басы, Биты, Громкость)");
        g_signal_connect(mi_fx, "activate", G_CALLBACK(on_ctx_fx_clicked), GINT_TO_POINTER(idx));

        GtkWidget* mi_ed = gtk_menu_item_new_with_label("Редактор волны (Обрезка)");
        g_signal_connect(mi_ed, "activate", G_CALLBACK(on_ctx_edit_clicked), GINT_TO_POINTER(idx));

        GtkWidget* mi_ren = gtk_menu_item_new_with_label("Переименовать звук");
        g_signal_connect(mi_ren, "activate", G_CALLBACK(on_ctx_ren_clicked), GINT_TO_POINTER(idx));

        GtkWidget* mi_del = gtk_menu_item_new_with_label("Удалить песню");
        g_signal_connect(mi_del, "activate", G_CALLBACK(on_ctx_del_clicked), GINT_TO_POINTER(idx));

        gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi_fx);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi_ed);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi_ren);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi_del);
        gtk_widget_show_all(menu);

        gtk_menu_popup_at_pointer(GTK_MENU(menu), (GdkEvent*)ev);
        return TRUE;
    }
    return FALSE;
}

static void on_list_row_activated(GtkListBox*, GtkListBoxRow* row, gpointer) {
    if (!row) return;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "sound_idx"));
    g_is_paused.store(false);
    trigger_play(idx);
}

void rebuild_list_ui() {
if (!g_listbox) return;
GList* children = gtk_container_get_children(GTK_CONTAINER(g_listbox));
for (GList* l = children; l != nullptr; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
g_list_free(children);
SoundList list_copy;
{ MutexLock lock(g_sounds_mtx); list_copy = g_sounds; }
for (size_t i = 0; i < list_copy.size(); ++i) {
const auto& item = list_copy.at(i);
if (g_active_category != "Все звуки" && item.category != g_active_category) continue;
if (!g_search_query.empty() && item.name.find(g_search_query) == std::string::npos) continue;
GtkWidget* card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
gtk_style_context_add_class(gtk_widget_get_style_context(card), "sound-row");
GtkWidget* name_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
GtkWidget* lbl = gtk_label_new(item.name.c_str());
gtk_widget_set_halign(lbl, GTK_ALIGN_START);
gtk_label_set_ellipsize(GTK_LABEL(lbl), PANGO_ELLIPSIZE_END);
gtk_style_context_add_class(gtk_widget_get_style_context(lbl), "sound-title");
GtkWidget* cat_lbl = gtk_label_new(tr_category_name(item.category).c_str());
gtk_widget_set_halign(cat_lbl, GTK_ALIGN_START);
gtk_style_context_add_class(gtk_widget_get_style_context(cat_lbl), "sub-title");
gtk_box_pack_start(GTK_BOX(name_box), lbl, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(name_box), cat_lbl, FALSE, FALSE, 0);
GtkWidget* fx_btn = gtk_button_new_with_label("FX");
gtk_widget_set_size_request(fx_btn, 46, 32);
gtk_widget_set_tooltip_text(fx_btn, "Настройки песни: басы, высокие частоты, скорость");
g_signal_connect(fx_btn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer u) { open_track_fx_dialog(GPOINTER_TO_INT(u)); }), GINT_TO_POINTER((int)i));
GtkWidget* edit_btn = gtk_button_new_with_label(TR("edit"));
gtk_widget_set_size_request(edit_btn, 58, 32);
g_signal_connect(edit_btn, "clicked", G_CALLBACK(on_edit_item_clicked), GINT_TO_POINTER((int)i));
GtkWidget* bind_btn = gtk_button_new_with_label(item.key_code > 0 ? key_name(item.key_code).c_str() : TR("bind"));
gtk_widget_set_size_request(bind_btn, 96, 32);
g_signal_connect(bind_btn, "clicked", G_CALLBACK(on_bind_item_clicked), GINT_TO_POINTER((int)i));
GtkWidget* play_btn = gtk_button_new_with_label(TR("play"));
gtk_style_context_add_class(gtk_widget_get_style_context(play_btn), "green-btn");
gtk_widget_set_size_request(play_btn, 94, 32);
g_signal_connect(play_btn, "clicked", G_CALLBACK(on_play_item_clicked), GINT_TO_POINTER((int)i));
gtk_box_pack_start(GTK_BOX(card), name_box, TRUE, TRUE, 0);
gtk_box_pack_start(GTK_BOX(card), fx_btn, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(card), edit_btn, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(card), bind_btn, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(card), play_btn, FALSE, FALSE, 0);
GtkWidget* del_btn = gtk_button_new_with_label("✕");
gtk_widget_set_size_request(del_btn, 36, 32);
gtk_widget_set_tooltip_text(del_btn, TR("del_tip"));
g_signal_connect(del_btn, "clicked", G_CALLBACK(on_delete_item_clicked), GINT_TO_POINTER((int)i));
gtk_box_pack_start(GTK_BOX(card), del_btn, FALSE, FALSE, 0);

GtkWidget* ev_box = gtk_event_box_new();
gtk_event_box_set_visible_window(GTK_EVENT_BOX(ev_box), FALSE);
g_object_set_data(G_OBJECT(ev_box), "sound_idx", GINT_TO_POINTER((int)i));
gtk_widget_add_events(ev_box, GDK_BUTTON_PRESS_MASK);
g_signal_connect(ev_box, "button-press-event", G_CALLBACK(on_row_button_press), nullptr);
gtk_container_add(GTK_CONTAINER(ev_box), card);

GtkWidget* lrow = gtk_list_box_row_new();
g_object_set_data(G_OBJECT(lrow), "sound_idx", GINT_TO_POINTER((int)i));
gtk_container_add(GTK_CONTAINER(lrow), ev_box);
gtk_list_box_insert(GTK_LIST_BOX(g_listbox), lrow, -1);
}
gtk_widget_show_all(g_listbox);
}
static gboolean idle_refresh_all_cb(gpointer) {
rebuild_categories_ui();
rebuild_list_ui();
return G_SOURCE_REMOVE;
}
void trigger_ui_refresh() {
g_idle_add(idle_refresh_all_cb, nullptr);
}
static void on_add_files_clicked(GtkButton*, gpointer) {
GtkWidget* dlg = gtk_file_chooser_dialog_new("Добавить аудиофайлы", GTK_WINDOW(g_window),
GTK_FILE_CHOOSER_ACTION_OPEN, "_Отмена", GTK_RESPONSE_CANCEL, "_Добавить", GTK_RESPONSE_ACCEPT, nullptr);
gtk_file_chooser_set_select_multiple(GTK_FILE_CHOOSER(dlg), TRUE);
if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
GSList* files = gtk_file_chooser_get_filenames(GTK_FILE_CHOOSER(dlg));
for (GSList* l = files; l != nullptr; l = l->next) {
fs::path src((char*)l->data);
std::error_code ec;
fs::copy_file(src, g_sounds_dir / src.filename(), fs::copy_options::overwrite_existing, ec);
g_free(l->data);
}
g_slist_free(files);
scan_sounds_data();
rebuild_categories_ui();
rebuild_list_ui();
}
gtk_widget_destroy(dlg);
}
static void on_drag_data_received(GtkWidget*, GdkDragContext* ctx, gint, gint, GtkSelectionData* data, guint, guint time, gpointer) {
gchar** uris = gtk_selection_data_get_uris(data);
if (uris) {
for (int i = 0; uris[i] != nullptr; ++i) {
gchar* fname = g_filename_from_uri(uris[i], nullptr, nullptr);
if (fname) {
fs::path src(fname);
std::error_code ec;
fs::copy_file(src, g_sounds_dir / src.filename(), fs::copy_options::overwrite_existing, ec);
g_free(fname);
}
}
g_strfreev(uris);
scan_sounds_data();
rebuild_categories_ui();
rebuild_list_ui();
}
gtk_drag_finish(ctx, TRUE, FALSE, time);
}
static gboolean on_ui_timer(gpointer) {
if (!g_running.load()) return G_SOURCE_REMOVE;
if (g_vu_bar && GTK_IS_PROGRESS_BAR(g_vu_bar)) {
gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(g_vu_bar), std::clamp(g_vu_level.load(), 0.0f, 1.0f));
}
uint64_t cur = g_cur_frame.load();
uint64_t tot = g_total_frames.load();
if (g_time_label && GTK_IS_LABEL(g_time_label)) {
int cs = (int)(cur / 48000);
int ts = (int)(tot / 48000);
CharVec tbuf(48, 0);
snprintf(tbuf.data(), tbuf.size(), "%02d:%02d / %02d:%02d", cs / 60, cs % 60, ts / 60, ts % 60);
gtk_label_set_text(GTK_LABEL(g_time_label), tbuf.data());
}
if (g_seek_scale && GTK_IS_RANGE(g_seek_scale) && !g_user_dragging_seek) {
double ratio = (tot > 0) ? std::clamp((double)cur / (double)tot, 0.0, 1.0) : 0.0;
gtk_range_set_value(GTK_RANGE(g_seek_scale), ratio);
}
if (g_rec_btn && GTK_IS_BUTTON(g_rec_btn)) {
bool rec = g_recording_active.load();
gtk_button_set_label(GTK_BUTTON(g_rec_btn), rec ? TR("rec_stop") : TR("rec"));
GtkStyleContext* ctx = gtk_widget_get_style_context(g_rec_btn);
if (rec) gtk_style_context_add_class(ctx, "green-btn");
else gtk_style_context_remove_class(ctx, "green-btn");
}
return G_SOURCE_CONTINUE;
}
static void on_win_destroy(GtkWidget*, gpointer) {
g_running.store(false);
g_stop_flag.store(true);
gtk_main_quit();
}
static void on_nav_music(GtkButton*, gpointer) { switch_tab(0); }
static void on_nav_voice(GtkButton*, gpointer) { switch_tab(1); }
static void on_nav_set(GtkButton*, gpointer) { switch_tab(2); }
static void on_rec_btn_clicked(GtkButton*, gpointer) { toggle_recording(); }
static void on_mute_btn_clicked(GtkButton* btn, gpointer) {
bool ns = !g_real_mic_muted.load();
g_real_mic_muted.store(ns);
gtk_button_set_label(btn, ns ? TR("mic_off") : TR("mic_on"));
GtkStyleContext* ctx = gtk_widget_get_style_context(GTK_WIDGET(btn));
if (ns) gtk_style_context_remove_class(ctx, "green-btn");
else gtk_style_context_add_class(ctx, "green-btn");
}
static void on_pause_btn_clicked(GtkButton* b, gpointer) {
if (!g_is_playing.load()) return;
bool p = !g_is_paused.load();
g_is_paused.store(p);
gtk_button_set_label(b, p ? TR("resume") : TR("pause"));
}
static void on_stop_btn_clicked(GtkButton*, gpointer) {
g_stop_flag.store(true);
g_is_paused.store(false);
}
static gboolean on_seek_press(GtkWidget*, GdkEventButton*, gpointer) { g_user_dragging_seek = true; return FALSE; }
static gboolean on_seek_release(GtkWidget* w, GdkEventButton*, gpointer) {
g_user_dragging_seek = false;
g_seek_ratio.store((float)gtk_range_get_value(GTK_RANGE(w)));
g_seek_requested.store(true);
return FALSE;
}
static void on_search_changed(GtkSearchEntry* e, gpointer) {
const char* t = gtk_entry_get_text(GTK_ENTRY(e));
g_search_query = t ? t : "";
rebuild_list_ui();
}
static void on_mic_vol_changed(GtkRange* r, gpointer) { g_mic_vol.store((float)gtk_range_get_value(r)); save_config(); }
static void on_loc_vol_changed(GtkRange* r, gpointer) { g_local_vol.store((float)gtk_range_get_value(r)); save_config(); }
static void on_preset_clicked(GtkButton* btn, gpointer u) {
int id = GPOINTER_TO_INT(u);
if (id == 0) { g_voice_pitch.store(1.0f); g_voice_effect.store(0); }
else if (id == 1) { g_voice_pitch.store(1.55f); g_voice_effect.store(0); }
else if (id == 2) { g_voice_pitch.store(0.68f); g_voice_effect.store(0); }
else if (id == 3) { g_voice_pitch.store(0.95f); g_voice_effect.store(1); }
else if (id == 4) { g_voice_pitch.store(1.28f); g_voice_effect.store(2); }
if (g_pitch_scale) gtk_range_set_value(GTK_RANGE(g_pitch_scale), g_voice_pitch.load());
if (g_active_voice_lbl) gtk_label_set_text(GTK_LABEL(g_active_voice_lbl), gtk_button_get_label(btn));
save_all_settings();
}
static void on_pitch_changed(GtkRange* r, gpointer) { g_voice_pitch.store((float)gtk_range_get_value(r)); save_all_settings(); }
static void on_vgain_changed(GtkRange* r, gpointer) { g_voice_gain.store((float)gtk_range_get_value(r)); save_all_settings(); }
static void on_hear_toggled(GtkToggleButton* b, gpointer) { g_hear_self.store(gtk_toggle_button_get_active(b)); g_mic_restart_req.store(true); }
static void on_lang_combo_changed(GtkComboBox* c, gpointer) {
int i = gtk_combo_box_get_active(c);
if (i >= 0 && i < (int)g_langs.size()) {
g_lang_idx = i;
g_saved_lang_code = g_langs.at(i).code;
save_all_settings();
apply_language_ui();
}
}
static void on_mic_combo_changed(GtkComboBox* c, gpointer) {
if (g_updating_mic_combo) return;
int idx = gtk_combo_box_get_active(c);
std::string chosen_id, chosen_label;
{
MutexLock lk(g_mic_mtx);
if (idx >= 0 && idx < (int)g_mic_devices.size()) {
g_selected_mic = g_mic_devices.at(idx).id;
g_saved_mic_id = g_selected_mic;
chosen_id = g_selected_mic;
chosen_label = g_mic_devices.at(idx).label;
g_mic_restart_req.store(true);
}
}
if (!chosen_id.empty()) {
apply_selected_mic_to_system(chosen_id);
save_all_settings();
set_status_async("Выбран микрофон: " + chosen_label);
}
}
static void on_ref_mics_clicked(GtkButton*, gpointer) {
std::thread(bg_refresh_mics_thread).detach();
set_status_async("Список микрофонов обновлён");
}
static void on_recreate_vmic_clicked(GtkButton*, gpointer) {
std::thread(bg_setup_audio_thread).detach();
set_status_async("Виртуальный микрофон Sonomix_Virtual_Mic пересоздан!");
}
static gboolean on_sw_lim(GtkSwitch*, gboolean s, gpointer) { g_limiter_enabled.store(s); save_config(); return FALSE; }
static gboolean on_sw_ovl(GtkSwitch*, gboolean s, gpointer) { g_overlap_mode.store(s); save_config(); return FALSE; }
static gboolean on_sw_gate(GtkSwitch*, gboolean s, gpointer) { g_noise_gate.store(s); save_all_settings(); return FALSE; }
static gboolean on_sw_norm(GtkSwitch*, gboolean s, gpointer) { g_auto_normalize.store(s); save_all_settings(); return FALSE; }
static gboolean on_sw_recsys(GtkSwitch*, gboolean s, gpointer) { g_rec_system_audio.store(s); save_all_settings(); return FALSE; }
static void apply_css() {
// Строго 3 цвета: Серый (#111318, #181b22, #222733), Синий (#1f6feb, #388bfd), Зелёный (#238636, #3fb950)
const char* css = R"(
window { background-color: #111318; color: #e6edf3; font-family: "DejaVu Sans", sans-serif; font-size: 13.5px; }
.top-header { background-color: #181b22; border-bottom: 1px solid #262c3a; padding: 10px 18px; }
.app-logo { font-size: 19px; font-weight: bold; color: #388bfd; letter-spacing: 0.6px; }
.vmic-pill { background-color: rgba(63, 185, 80, 0.14); color: #3fb950; border: 1px solid #238636; border-radius: 12px; padding: 3px 10px; font-size: 11.5px; font-weight: bold; }
button { background-image: none; background-color: #222733; color: #e6edf3; border: 1px solid #303746; border-radius: 8px; padding: 6px 12px; box-shadow: none; }
button:hover { background-color: #2b3140; border-color: #3d4659; }
.tab-btn { background-color: #181b22; border: 1px solid #262c3a; border-radius: 8px; padding: 7px 16px; font-weight: bold; color: #9aa4b5; }
.tab-btn:hover { background-color: #222733; color: #ffffff; }
.tab-active { background-color: #1f6feb; border-color: #388bfd; color: #ffffff; }
.blue-btn { background-color: #1f6feb; border-color: #388bfd; color: #ffffff; font-weight: bold; }
.blue-btn:hover { background-color: #388bfd; }
.green-btn { background-color: #238636; border-color: #3fb950; color: #ffffff; font-weight: bold; }
.green-btn:hover { background-color: #2ea043; }
.toolbar-box { background-color: #14171f; border-bottom: 1px solid #222733; padding: 10px 18px; }
.cat-pill { border-radius: 14px; padding: 4px 12px; font-size: 12.5px; background-color: #181b22; border: 1px solid #262c3a; color: #b1bac8; }
.cat-pill-active { background-color: #1f6feb; border-color: #388bfd; color: #ffffff; font-weight: bold; }
.sound-row { background-color: #181b22; border: 1px solid #242a37; border-radius: 10px; padding: 8px 14px; margin: 3px 18px; }
.sound-row:hover { background-color: #1e222b; border-color: #388bfd; }
.sound-title { font-weight: bold; color: #f0f6fc; font-size: 13.5px; }
.card { background-color: #181b22; border: 1px solid #262c3a; border-radius: 12px; padding: 16px; }
.section-title { font-size: 15px; font-weight: bold; color: #f0f6fc; }
.sub-title { font-size: 12px; color: #8b949e; }
.active-badge { background-color: rgba(63, 185, 80, 0.16); color: #3fb950; border: 1px solid #238636; border-radius: 8px; padding: 4px 12px; font-weight: bold; }
.bottom-dock { background-color: #181b22; border-top: 1px solid #262c3a; padding: 10px 18px; }
.status-bar { background-color: #0e1015; border-top: 1px solid #1e232e; padding: 5px 18px; color: #8b949e; font-size: 12px; }
progressbar trough { background-color: #111318; border-radius: 5px; border: 1px solid #262c3a; }
progressbar progress { background-image: none; background-color: #3fb950; border-radius: 5px; }
scale trough { background-color: #222733; border-radius: 4px; min-height: 6px; }
scale highlight { background-image: none; background-color: #388bfd; border-radius: 4px; }
scale slider { background-image: none; background-color: #e6edf3; border-radius: 50%; min-width: 14px; min-height: 14px; border: 2px solid #388bfd; }
switch { background-color: #222733; border-radius: 12px; }
switch:checked { background-image: none; background-color: #238636; }
button:checked { background-image: none; background-color: #238636; border-color: #3fb950; color: #ffffff; }
entry, combobox button { background-color: #111318; color: #e6edf3; border: 1px solid #2b3140; border-radius: 8px; padding: 6px 12px; }
list, row { background-color: transparent; }
)";
GtkCssProvider* prov = gtk_css_provider_new();
gtk_css_provider_load_from_data(prov, css, -1, nullptr);
gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(prov), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
g_object_unref(prov);
}
static GtkWidget* add_preset_button(GtkWidget* grid, const char* title, int col, int row, int pid) {
GtkWidget* b = gtk_button_new_with_label(title);
gtk_widget_set_size_request(b, -1, 46);
g_signal_connect(b, "clicked", G_CALLBACK(on_preset_clicked), GINT_TO_POINTER(pid));
gtk_grid_attach(GTK_GRID(grid), b, col, row, 1, 1);
return b;
}
static void add_switch_row_tr(GtkWidget* card, const std::string& t_key, const std::string& d_key, bool init, GCallback cb) {
    GtkWidget* r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget* tb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget* l1 = make_tr_label(t_key);
    GtkWidget* l2 = make_tr_label(d_key, "sub-title");
    gtk_box_pack_start(GTK_BOX(tb), l1, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tb), l2, FALSE, FALSE, 0);

    GtkWidget* sw = gtk_switch_new();
    gtk_switch_set_active(GTK_SWITCH(sw), init);
    gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
    g_signal_connect(sw, "state-set", cb, nullptr);
    gtk_box_pack_start(GTK_BOX(r), tb, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(r), sw, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(card), r, FALSE, FALSE, 0);
}

static GtkStatusIcon* g_tray_icon = nullptr;

static void on_tray_show_clicked(GtkMenuItem*, gpointer) {
    if (g_window) {
        gtk_widget_show_all(g_window);
        gtk_window_present(GTK_WINDOW(g_window));
    }
}

static void on_tray_quit_clicked(GtkMenuItem*, gpointer) {
    g_running.store(false);
    g_stop_flag.store(true);
    gtk_main_quit();
}

static void on_tray_activate(GtkStatusIcon*, gpointer) {
    if (!g_window) return;
    if (gtk_widget_get_visible(g_window)) {
        gtk_widget_hide(g_window);
    } else {
        gtk_widget_show_all(g_window);
        gtk_window_present(GTK_WINDOW(g_window));
    }
}

static void on_tray_popup(GtkStatusIcon*, guint button, guint activate_time, gpointer) {
    GtkWidget* menu = gtk_menu_new();
    GtkWidget* mi_open = gtk_menu_item_new_with_label("Открыть Sonomix");
    g_signal_connect(mi_open, "activate", G_CALLBACK(on_tray_show_clicked), nullptr);

    GtkWidget* mi_stop = gtk_menu_item_new_with_label("Стоп звук");
    g_signal_connect(mi_stop, "activate", G_CALLBACK(on_stop_btn_clicked), nullptr);

    GtkWidget* mi_quit = gtk_menu_item_new_with_label("Выход");
    g_signal_connect(mi_quit, "activate", G_CALLBACK(on_tray_quit_clicked), nullptr);

    gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi_open);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi_stop);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi_quit);
    gtk_widget_show_all(menu);
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    gtk_menu_popup(GTK_MENU(menu), nullptr, nullptr, nullptr, nullptr, button, activate_time);
    G_GNUC_END_IGNORE_DEPRECATIONS
}

static gboolean on_win_delete_to_tray(GtkWidget* w, GdkEvent*, gpointer) {
    gtk_widget_hide(w);
    return TRUE;
}


struct SplashState {
    GtkWidget* overlay = nullptr;
    GtkWidget* darea = nullptr;
    double progress = 0.0;
    guint timer_id = 0;
};

static gboolean on_splash_draw(GtkWidget* widget, cairo_t* cr, gpointer data) {
    SplashState* st = (SplashState*)data;
    int W = gtk_widget_get_allocated_width(widget);
    int H = gtk_widget_get_allocated_height(widget);
    double p = st->progress; // 0.0 .. 1.0 (~2.9 сек)

    // Плавное растворение заставки в самом конце (0.86 -> 1.0)
    double master_alpha = (p > 0.86) ? std::max(0.0, 1.0 - (p - 0.86) / 0.14) : 1.0;
    if (master_alpha <= 0.001) return FALSE;

    // Плавная кривая ease-out
    double t_move = std::clamp((p - 0.08) / 0.55, 0.0, 1.0);
    double ease = 1.0 - std::pow(1.0 - t_move, 3.0);

    // Сплошной тёмно-графитовый фон на всё окно приложения
    cairo_pattern_t* full_bg = cairo_pattern_create_radial(W * 0.5, H * 0.45, 40.0, W * 0.5, H * 0.5, std::max(W, H) * 0.75);
    cairo_pattern_add_color_stop_rgba(full_bg, 0.0, 0.095, 0.105, 0.125, 0.99 * master_alpha);
    cairo_pattern_add_color_stop_rgba(full_bg, 1.0, 0.055, 0.060, 0.072, 0.99 * master_alpha);
    cairo_set_source(cr, full_bg);
    cairo_rectangle(cr, 0, 0, W, H);
    cairo_fill(cr);
    cairo_pattern_destroy(full_bg);

    // Центрируем композицию относительно размера окна
    double mid_x = W * 0.5;
    double mid_y = H * 0.47;

    // Позиция логотипа-круга: стартует строго по центру, затем плавно смещается влево на 155 px
    double cx = mid_x - 155.0 * ease;
    double cy = mid_y;
    double R = 76.0 * (0.82 + 0.18 * ease);

    // Круглый тёмно-графитовый монолит с металлической фаской
    cairo_arc(cr, cx, cy, R, 0, 2 * M_PI);
    cairo_pattern_t* bg_p = cairo_pattern_create_linear(cx - R, cy - R, cx + R, cy + R);
    cairo_pattern_add_color_stop_rgba(bg_p, 0.0, 0.17, 0.18, 0.21, master_alpha);
    cairo_pattern_add_color_stop_rgba(bg_p, 1.0, 0.08, 0.09, 0.10, master_alpha);
    cairo_set_source(cr, bg_p);
    cairo_fill_preserve(cr);
    cairo_pattern_destroy(bg_p);

    cairo_set_source_rgba(cr, 0.34, 0.37, 0.43, master_alpha);
    cairo_set_line_width(cr, 3.0);
    cairo_stroke(cr);

    // Внутреннее тонкое кольцо
    cairo_arc(cr, cx, cy, R - 7.0, 0, 2 * M_PI);
    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.07 * master_alpha);
    cairo_set_line_width(cr, 1.5);
    cairo_stroke(cr);

    // Составная монограмма "N" внутри круга
    double sc = R / 236.0;
    cairo_save(cr);
    cairo_translate(cr, cx - 256.0 * sc, cy - 256.0 * sc);
    cairo_scale(cr, sc, sc);

    // Левая серебристо-белая половина "N"
    cairo_move_to(cr, 146, 366);
    cairo_line_to(cr, 146, 146);
    cairo_line_to(cr, 204, 146);
    cairo_line_to(cr, 284, 266);
    cairo_line_to(cr, 252, 304);
    cairo_line_to(cr, 198, 222);
    cairo_line_to(cr, 198, 366);
    cairo_close_path(cr);

    cairo_pattern_t* g_sil = cairo_pattern_create_linear(146, 146, 284, 366);
    cairo_pattern_add_color_stop_rgba(g_sil, 0.0, 0.97, 0.98, 1.0, master_alpha);
    cairo_pattern_add_color_stop_rgba(g_sil, 1.0, 0.78, 0.81, 0.86, master_alpha);
    cairo_set_source(cr, g_sil);
    cairo_fill(cr);
    cairo_pattern_destroy(g_sil);

    // Правая стальная половина "N"
    cairo_move_to(cr, 366, 146);
    cairo_line_to(cr, 366, 366);
    cairo_line_to(cr, 308, 366);
    cairo_line_to(cr, 262, 296);
    cairo_line_to(cr, 294, 258);
    cairo_line_to(cr, 314, 288);
    cairo_line_to(cr, 314, 146);
    cairo_close_path(cr);

    cairo_pattern_t* g_st = cairo_pattern_create_linear(262, 146, 366, 366);
    cairo_pattern_add_color_stop_rgba(g_st, 0.0, 0.64, 0.67, 0.73, master_alpha);
    cairo_pattern_add_color_stop_rgba(g_st, 1.0, 0.42, 0.45, 0.51, master_alpha);
    cairo_set_source(cr, g_st);
    cairo_fill(cr);
    cairo_pattern_destroy(g_st);

    cairo_restore(cr);

    // Плавное раскрытие полного имени компании "NEXIA" справа от круга
    double text_t = std::clamp((p - 0.22) / 0.42, 0.0, 1.0);
    double text_ease = 1.0 - std::pow(1.0 - text_t, 3.0);

    if (text_ease > 0.01) {
        cairo_save(cr);
        cairo_rectangle(cr, cx + R + 12.0, cy - 110.0, 420.0 * text_ease, 220.0);
        cairo_clip(cr);

        cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(cr, 78.0);
        double tx = cx + R + 28.0 - (1.0 - text_ease) * 45.0;
        double ty = cy + 18.0;

        cairo_pattern_t* g_name = cairo_pattern_create_linear(tx, ty - 65.0, tx, ty + 12.0);
        cairo_pattern_add_color_stop_rgba(g_name, 0.0, 0.97, 0.98, 1.0, text_ease * master_alpha);
        cairo_pattern_add_color_stop_rgba(g_name, 1.0, 0.73, 0.77, 0.84, text_ease * master_alpha);
        cairo_set_source(cr, g_name);
        cairo_move_to(cr, tx, ty);
        cairo_show_text(cr, "NEXIA");
        cairo_pattern_destroy(g_name);

        cairo_set_font_size(cr, 13.5);
        cairo_set_source_rgba(cr, 0.64, 0.68, 0.75, text_ease * master_alpha);
        cairo_move_to(cr, tx + 3.0, ty + 28.0);
        const char* corp_title = "NEXIA INDEPENDENT SOFTWARE CORPORATION";
        g_nexia_integrity.store(compute_nexia_sig(corp_title));
        cairo_show_text(cr, "INDEPENDENT SOFTWARE CORPORATION");

        cairo_restore(cr);
    }

    // Нижняя полоса загрузки по центру окна
    double bar_w = std::min(460.0, W * 0.55);
    double bar_x = mid_x - bar_w * 0.5;
    double bar_y = mid_y + R + 58.0;
    double bar_h = 4.0;

    cairo_set_source_rgba(cr, 0.20, 0.22, 0.26, master_alpha);
    cairo_rectangle(cr, bar_x, bar_y, bar_w, bar_h);
    cairo_fill(cr);

    double fill_w = bar_w * std::min(1.0, p / 0.86);
    cairo_set_source_rgba(cr, 0.88, 0.91, 0.96, master_alpha);
    cairo_rectangle(cr, bar_x, bar_y, fill_w, bar_h);
    cairo_fill(cr);

    return FALSE;
}

static gboolean on_splash_tick(gpointer data) {
    SplashState* st = (SplashState*)data;
    st->progress += 0.0085; // ~2.9 секунды общей длительности (на 1.4 сек дольше)
    if (st->progress >= 1.0) {
        if (st->darea) gtk_widget_destroy(st->darea);
        delete st;
        return G_SOURCE_REMOVE;
    }
    if (st->darea) gtk_widget_queue_draw(st->darea);
    return G_SOURCE_CONTINUE;
}


static void on_pref_tray_toggled(GtkToggleButton* btn, gpointer) {
    g_minimize_to_tray.store(gtk_toggle_button_get_active(btn));
    save_config();
}
static void on_pref_splash_toggled(GtkToggleButton* btn, gpointer) {
    g_show_splash.store(gtk_toggle_button_get_active(btn));
    save_config();
}
static void on_pref_vmic_toggled(GtkToggleButton* btn, gpointer) {
    bool active = gtk_toggle_button_get_active(btn);
    g_auto_virtual_mic.store(active);
    if (active) setup_virtual_audio_native();
    else cleanup_virtual_audio_native();
    save_config();
}


static gboolean on_sw_tray(GtkSwitch*, gboolean state, gpointer) {
    g_minimize_to_tray.store(state);
    save_config();
    return FALSE;
}
static gboolean on_sw_splash(GtkSwitch*, gboolean state, gpointer) {
    g_show_splash.store(state);
    save_config();
    return FALSE;
}
static gboolean on_sw_vmic(GtkSwitch*, gboolean state, gpointer) {
    g_auto_virtual_mic.store(state);
    if (state) setup_virtual_audio_native();
    else cleanup_virtual_audio_native();
    save_config();
    return FALSE;
}

static void show_nexia_splash() {
    g_nexia_integrity.store(compute_nexia_sig("NEXIA INDEPENDENT SOFTWARE CORPORATION"));
    if (!g_show_splash.load()) return;
    GtkWidget* child = gtk_bin_get_child(GTK_BIN(g_window));
    if (!child) return;

    g_object_ref(child);
    gtk_container_remove(GTK_CONTAINER(g_window), child);

    GtkWidget* overlay = gtk_overlay_new();
    gtk_container_add(GTK_CONTAINER(overlay), child);
    g_object_unref(child);

    SplashState* st = new SplashState();
    st->overlay = overlay;
    st->darea = gtk_drawing_area_new();
    gtk_widget_set_hexpand(st->darea, TRUE);
    gtk_widget_set_vexpand(st->darea, TRUE);
    g_signal_connect(st->darea, "draw", G_CALLBACK(on_splash_draw), st);

    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), st->darea);
    gtk_container_add(GTK_CONTAINER(g_window), overlay);
    gtk_widget_show_all(overlay);

    st->timer_id = g_timeout_add(24, on_splash_tick, st);
}

int main(int argc, char** argv) {
std::error_code ec;
fs::path exe_path = fs::read_symlink("/proc/self/exe", ec);
if (!ec && exe_path.has_parent_path()) {
g_base_dir = exe_path.parent_path();
if (g_base_dir.filename() == "build") g_base_dir = g_base_dir.parent_path();
} else {
g_base_dir = fs::current_path();
}
g_sounds_dir = g_base_dir / "sounds";
g_config_path = g_base_dir / "binds.cfg";
load_all_settings();
gtk_init(&argc, &argv);
for (size_t li = 0; li < g_langs.size(); ++li) {
if (g_langs.at(li).code == g_saved_lang_code) { g_lang_idx = (int)li; break; }
}
apply_css();
g_window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
gtk_window_set_title(GTK_WINDOW(g_window), "Sonomix Soundboard");
gtk_window_set_default_size(GTK_WINDOW(g_window), 920, 720);
gtk_window_set_position(GTK_WINDOW(g_window), GTK_WIN_POS_CENTER);
gtk_drag_dest_set(g_window, GTK_DEST_DEFAULT_ALL, nullptr, 0, GDK_ACTION_COPY);
gtk_drag_dest_add_uri_targets(g_window);
g_signal_connect(g_window, "drag-data-received", G_CALLBACK(on_drag_data_received), nullptr);
g_signal_connect(g_window, "delete-event", G_CALLBACK(on_win_delete_to_tray), nullptr);
    g_signal_connect(g_window, "destroy", G_CALLBACK(on_win_destroy), nullptr);
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    g_tray_icon = gtk_status_icon_new_from_icon_name("audio-card");
    gtk_status_icon_set_tooltip_text(g_tray_icon, "Sonomix — Soundboard & Voice Changer");
    gtk_status_icon_set_visible(g_tray_icon, TRUE);
    g_signal_connect(g_tray_icon, "activate", G_CALLBACK(on_tray_activate), nullptr);
    g_signal_connect(g_tray_icon, "popup-menu", G_CALLBACK(on_tray_popup), nullptr);
    G_GNUC_END_IGNORE_DEPRECATIONS
GtkWidget* root_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
gtk_container_add(GTK_CONTAINER(g_window), root_vbox);
// === 1. ВЕРХНЯЯ ПАНЕЛЬ НАВИГАЦИИ (HEADER) ===
GtkWidget* header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
gtk_style_context_add_class(gtk_widget_get_style_context(header), "top-header");
GtkWidget* brand_lbl = gtk_label_new("SONOMIX");
gtk_style_context_add_class(gtk_widget_get_style_context(brand_lbl), "app-logo");
GtkWidget* vmic_pill = gtk_label_new("● Sonomix_Virtual_Mic");
gtk_style_context_add_class(gtk_widget_get_style_context(vmic_pill), "vmic-pill");
GtkWidget* nav_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
g_nav_music_btn = gtk_button_new_with_label(TR("nav_music"));
gtk_style_context_add_class(gtk_widget_get_style_context(g_nav_music_btn), "tab-btn");
g_signal_connect(g_nav_music_btn, "clicked", G_CALLBACK(on_nav_music), nullptr);
g_nav_voice_btn = gtk_button_new_with_label(TR("nav_voice"));
gtk_style_context_add_class(gtk_widget_get_style_context(g_nav_voice_btn), "tab-btn");
g_signal_connect(g_nav_voice_btn, "clicked", G_CALLBACK(on_nav_voice), nullptr);
g_nav_set_btn = gtk_button_new_with_label(TR("nav_set"));
gtk_style_context_add_class(gtk_widget_get_style_context(g_nav_set_btn), "tab-btn");
g_signal_connect(g_nav_set_btn, "clicked", G_CALLBACK(on_nav_set), nullptr);
gtk_box_pack_start(GTK_BOX(nav_box), g_nav_music_btn, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(nav_box), g_nav_voice_btn, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(nav_box), g_nav_set_btn, FALSE, FALSE, 0);
g_mute_btn = gtk_button_new_with_label(TR("mic_on"));
gtk_style_context_add_class(gtk_widget_get_style_context(g_mute_btn), "green-btn");
g_signal_connect(g_mute_btn, "clicked", G_CALLBACK(on_mute_btn_clicked), nullptr);
g_rec_btn = gtk_button_new_with_label(TR("rec"));
g_signal_connect(g_rec_btn, "clicked", G_CALLBACK(on_rec_btn_clicked), nullptr);
gtk_box_pack_start(GTK_BOX(header), brand_lbl, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(header), vmic_pill, FALSE, FALSE, 4);
gtk_box_pack_start(GTK_BOX(header), nav_box, TRUE, FALSE, 0);
gtk_box_pack_end(GTK_BOX(header), g_rec_btn, FALSE, FALSE, 0);
gtk_box_pack_end(GTK_BOX(header), g_mute_btn, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(root_vbox), header, FALSE, FALSE, 0);
// === 2. ЦЕНТРАЛЬНАЯ ОБЛАСТЬ ВКЛАДОК ===
g_main_stack = gtk_stack_new();
gtk_stack_set_transition_type(GTK_STACK(g_main_stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
gtk_stack_set_transition_duration(GTK_STACK(g_main_stack), 140);
gtk_box_pack_start(GTK_BOX(root_vbox), g_main_stack, TRUE, TRUE, 0);
// --- ВКЛАДКА 1: САУНДБОРД ---
GtkWidget* music_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
GtkWidget* toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
gtk_style_context_add_class(gtk_widget_get_style_context(toolbar), "toolbar-box");
g_search_entry = gtk_search_entry_new();
gtk_entry_set_placeholder_text(GTK_ENTRY(g_search_entry), TR("search"));
g_signal_connect(g_search_entry, "search-changed", G_CALLBACK(on_search_changed), nullptr);
w_add_btn = gtk_button_new_with_label(
TR("add"));
gtk_style_context_add_class(gtk_widget_get_style_context(w_add_btn), "blue-btn");
g_signal_connect(w_add_btn, "clicked", G_CALLBACK(on_add_files_clicked), nullptr);
gtk_box_pack_start(GTK_BOX(toolbar), g_search_entry, TRUE, TRUE, 0);
gtk_box_pack_start(GTK_BOX(toolbar), w_add_btn, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(music_vbox), toolbar, FALSE, FALSE, 0);
g_cat_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
gtk_widget_set_margin_start(g_cat_box, 18);
gtk_widget_set_margin_end(g_cat_box, 18);
gtk_widget_set_margin_top(g_cat_box, 10);
gtk_widget_set_margin_bottom(g_cat_box, 6);
gtk_box_pack_start(GTK_BOX(music_vbox), g_cat_box, FALSE, FALSE, 0);
GtkWidget* scroll = gtk_scrolled_window_new(nullptr, nullptr);
g_listbox = gtk_list_box_new();
    g_signal_connect(g_listbox, "row-activated", G_CALLBACK(on_list_row_activated), nullptr);
gtk_list_box_set_selection_mode(GTK_LIST_BOX(g_listbox), GTK_SELECTION_SINGLE);
    gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(g_listbox), TRUE);
gtk_container_add(GTK_CONTAINER(scroll), g_listbox);
gtk_box_pack_start(GTK_BOX(music_vbox), scroll, TRUE, TRUE, 0);
gtk_stack_add_named(GTK_STACK(g_main_stack), music_vbox, "music_page");
// --- ВКЛАДКА 2: ВОЙСЧЕНДЖЕР ---
GtkWidget* voice_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
gtk_widget_set_margin_start(voice_vbox, 24);
gtk_widget_set_margin_end(voice_vbox, 24);
gtk_widget_set_margin_top(voice_vbox, 18);
GtkWidget* preset_card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
gtk_style_context_add_class(gtk_widget_get_style_context(preset_card), "card");
GtkWidget* pr_hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
w_pr_title = gtk_label_new(TR("v_sec2"));
gtk_style_context_add_class(gtk_widget_get_style_context(w_pr_title), "section-title");
g_active_voice_lbl = gtk_label_new(TR("v_norm"));
gtk_style_context_add_class(gtk_widget_get_style_context(g_active_voice_lbl), "active-badge");
gtk_box_pack_start(GTK_BOX(pr_hdr), w_pr_title, FALSE, FALSE, 0);
gtk_box_pack_end(GTK_BOX(pr_hdr), g_active_voice_lbl, FALSE, FALSE, 0);
GtkWidget* grid = gtk_grid_new();
gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
gtk_grid_set_row_spacing(GTK_GRID(grid), 12);
gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);
w_v_btn0 = add_preset_button(grid, TR("v_norm"), 0, 0, 0);
w_v_btn1 = add_preset_button(grid, TR("v_chip"), 1, 0, 1);
w_v_btn2 = add_preset_button(grid, TR("v_demon"), 2, 0, 2);
w_v_btn3 = add_preset_button(grid, TR("v_robot"), 0, 1, 3);
gtk_box_pack_start(GTK_BOX(preset_card), pr_hdr, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(preset_card), grid, FALSE, FALSE, 0);
GtkWidget* tune_card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
gtk_style_context_add_class(gtk_widget_get_style_context(tune_card), "card");
w_tn_title = gtk_label_new(TR("v_sec3"));
gtk_widget_set_halign(w_tn_title, GTK_ALIGN_START);
gtk_style_context_add_class(gtk_widget_get_style_context(w_tn_title), "section-title");
GtkWidget* sl_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
w_p_lbl = gtk_label_new(TR("v_pitch"));
g_pitch_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.5, 2.0, 0.02);
gtk_range_set_value(GTK_RANGE(g_pitch_scale), g_voice_pitch.load());
gtk_widget_set_hexpand(g_pitch_scale, TRUE);
g_signal_connect(g_pitch_scale, "value-changed", G_CALLBACK(on_pitch_changed), nullptr);
w_g_lbl = gtk_label_new(TR("v_gain"));
g_gain_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.5, 2.5, 0.05);
gtk_range_set_value(GTK_RANGE(g_gain_scale), g_voice_gain.load());
gtk_widget_set_size_request(g_gain_scale, 130, -1);
g_signal_connect(g_gain_scale, "value-changed", G_CALLBACK(on_vgain_changed), nullptr);
w_hear_btn = gtk_toggle_button_new_with_label(TR("v_hear"));
gtk_widget_set_size_request(w_hear_btn, 270, 40);
g_signal_connect(w_hear_btn, "toggled", G_CALLBACK(on_hear_toggled), nullptr);
gtk_box_pack_start(GTK_BOX(sl_row), w_p_lbl, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(sl_row), g_pitch_scale, TRUE, TRUE, 0);
gtk_box_pack_start(GTK_BOX(sl_row), w_g_lbl, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(sl_row), g_gain_scale, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(tune_card), w_tn_title, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(tune_card), sl_row, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(tune_card), w_hear_btn, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(voice_vbox), preset_card, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(voice_vbox), tune_card, FALSE, FALSE, 0);
gtk_stack_add_named(GTK_STACK(g_main_stack), voice_vbox, "voice_page");
// --- ВКЛАДКА 3: НАСТРОЙКИ ---
GtkWidget* set_scroll = gtk_scrolled_window_new(nullptr, nullptr);
gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(set_scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
GtkWidget* set_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
gtk_widget_set_margin_start(set_vbox, 24);
gtk_widget_set_margin_end(set_vbox, 24);
gtk_widget_set_margin_top(set_vbox, 18);
gtk_widget_set_margin_bottom(set_vbox, 20);
GtkWidget* card_mic = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
gtk_style_context_add_class(gtk_widget_get_style_context(card_mic), "card");
GtkWidget* m_t = make_tr_label("s_mic_t", "section-title");
gtk_widget_set_halign(m_t, GTK_ALIGN_START);
gtk_style_context_add_class(gtk_widget_get_style_context(m_t), "section-title");
GtkWidget* mic_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
g_set_mic_combo = gtk_combo_box_text_new();
gtk_widget_set_hexpand(g_set_mic_combo, TRUE);
g_signal_connect(g_set_mic_combo, "changed", G_CALLBACK(on_mic_combo_changed), nullptr);
w_ref_btn = gtk_button_new_with_label(TR("v_refresh"));
    GtkWidget* ref_btn = w_ref_btn;
gtk_style_context_add_class(gtk_widget_get_style_context(ref_btn), "blue-btn");
g_signal_connect(ref_btn, "clicked", G_CALLBACK(on_ref_mics_clicked), nullptr);
w_recreate_btn = gtk_button_new_with_label(TR("v_recreate"));
    GtkWidget* recreate_btn = w_recreate_btn;
gtk_style_context_add_class(gtk_widget_get_style_context(recreate_btn), "green-btn");
g_signal_connect(recreate_btn, "clicked", G_CALLBACK(on_recreate_vmic_clicked), nullptr);
gtk_box_pack_start(GTK_BOX(mic_row), g_set_mic_combo, TRUE, TRUE, 0);
gtk_box_pack_start(GTK_BOX(mic_row), ref_btn, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(card_mic), m_t, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(card_mic), mic_row, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(card_mic), recreate_btn, FALSE, FALSE, 0);
GtkWidget* card_lang = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
gtk_style_context_add_class(gtk_widget_get_style_context(card_lang), "card");
GtkWidget* lang_tbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
GtkWidget* lt1 = make_tr_label("s_lang_t", "section-title");
gtk_widget_set_halign(lt1, GTK_ALIGN_START);
gtk_style_context_add_class(gtk_widget_get_style_context(lt1), "section-title");
GtkWidget* lt2 = make_tr_label("s_lang_d", "sub-title");
gtk_widget_set_halign(lt2, GTK_ALIGN_START);
gtk_style_context_add_class(gtk_widget_get_style_context(lt2), "sub-title");
gtk_box_pack_start(GTK_BOX(lang_tbox), lt1, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(lang_tbox), lt2, FALSE, FALSE, 0);
GtkWidget* lang_cb = gtk_combo_box_text_new();
gtk_widget_set_size_request(lang_cb, 170, 36);
for (const auto& lp : g_langs) gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(lang_cb), lp.name.c_str());
gtk_combo_box_set_active(GTK_COMBO_BOX(lang_cb), g_lang_idx);
g_signal_connect(lang_cb, "changed", G_CALLBACK(on_lang_combo_changed), nullptr);
gtk_box_pack_start(GTK_BOX(card_lang), lang_tbox, TRUE, TRUE, 0);
gtk_box_pack_end(GTK_BOX(card_lang), lang_cb, FALSE, FALSE, 0);
GtkWidget* card_aud = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
gtk_style_context_add_class(gtk_widget_get_style_context(card_aud), "card");
add_switch_row_tr(card_aud, "s_lim_t", "s_lim_d", g_limiter_enabled.load(), G_CALLBACK(on_sw_lim));
add_switch_row_tr(card_aud, "s_ovl_t", "s_ovl_d", g_overlap_mode.load(), G_CALLBACK(on_sw_ovl));
add_switch_row_tr(card_aud, "s_gate_t", "s_gate_d", g_noise_gate.load(), G_CALLBACK(on_sw_gate));
add_switch_row_tr(card_aud, "s_norm_t", "s_norm_d", g_auto_normalize.load(), G_CALLBACK(on_sw_norm));
add_switch_row_tr(card_aud, "s_sys_t", "s_sys_d", g_rec_system_audio.load(), G_CALLBACK(on_sw_recsys));
add_switch_row_tr(card_aud, "s_tray_t", "s_tray_d", g_minimize_to_tray.load(), G_CALLBACK(on_sw_tray));
add_switch_row_tr(card_aud, "s_spl_t", "s_spl_d", g_show_splash.load(), G_CALLBACK(on_sw_splash));
add_switch_row_tr(card_aud, "s_vmic_t", "s_vmic_d", g_auto_virtual_mic.load(), G_CALLBACK(on_sw_vmic));
gtk_box_pack_start(GTK_BOX(set_vbox), card_mic, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(set_vbox), card_lang, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(set_vbox), card_aud, FALSE, FALSE, 0);
gtk_container_add(GTK_CONTAINER(set_scroll), set_vbox);
gtk_stack_add_named(GTK_STACK(g_main_stack), set_scroll, "settings_page");

// === ВСТРОЕННАЯ СТРАНИЦА НАСТРОЕК ОТДЕЛЬНОЙ ПЕСНИ (FX) ===
GtkWidget* fx_page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
gtk_widget_set_margin_start(fx_page, 18);
gtk_widget_set_margin_end(fx_page, 18);
gtk_widget_set_margin_top(fx_page, 16);
gtk_widget_set_margin_bottom(fx_page, 16);

GtkWidget* fx_hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
GtkWidget* fx_back_btn = gtk_button_new_with_label("← Назад");
g_signal_connect(fx_back_btn, "clicked", G_CALLBACK(on_fx_back_clicked), nullptr);
g_fx_title_lbl = gtk_label_new("Настройки песни");
gtk_style_context_add_class(gtk_widget_get_style_context(g_fx_title_lbl), "section-title");
gtk_label_set_ellipsize(GTK_LABEL(g_fx_title_lbl), PANGO_ELLIPSIZE_END);
gtk_widget_set_halign(g_fx_title_lbl, GTK_ALIGN_START);
gtk_box_pack_start(GTK_BOX(fx_hdr), fx_back_btn, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(fx_hdr), g_fx_title_lbl, TRUE, TRUE, 0);
gtk_box_pack_start(GTK_BOX(fx_page), fx_hdr, FALSE, FALSE, 0);

GtkWidget* fx_card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
gtk_style_context_add_class(gtk_widget_get_style_context(fx_card), "card");

auto make_inpage_fx = [&](const char* title, double min_v, double max_v, double step, double init_v) -> GtkWidget* {
    GtkWidget* r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget* l = gtk_label_new(title);
    gtk_widget_set_size_request(l, 210, -1);
    gtk_widget_set_halign(l, GTK_ALIGN_START);
    GtkWidget* sc = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, min_v, max_v, step);
    gtk_range_set_value(GTK_RANGE(sc), init_v);
    gtk_widget_set_hexpand(sc, TRUE);
    gtk_box_pack_start(GTK_BOX(r), l, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(r), sc, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(fx_card), r, FALSE, FALSE, 0);
    return sc;
};

g_fx_sc_gain = make_inpage_fx("Громкость песни:", 0.1, 3.0, 0.05, 1.0);
g_fx_sc_bass = make_inpage_fx("Басы (Bass Boost):", -12.0, 18.0, 0.5, 0.0);
g_fx_sc_treb = make_inpage_fx("Высокие частоты (Treble):", -12.0, 15.0, 0.5, 0.0);
g_fx_sc_spd  = make_inpage_fx("Скорость / Бит:", 0.5, 1.5, 0.02, 1.0);

gtk_box_pack_start(GTK_BOX(fx_page), fx_card, FALSE, FALSE, 0);

GtkWidget* fx_btns = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
GtkWidget* fx_save_btn = gtk_button_new_with_label("Сохранить");
gtk_style_context_add_class(gtk_widget_get_style_context(fx_save_btn), "green-btn");
g_signal_connect(fx_save_btn, "clicked", G_CALLBACK(on_fx_save_clicked), nullptr);

GtkWidget* fx_rst_btn = gtk_button_new_with_label("Сбросить эффекты");
g_signal_connect(fx_rst_btn, "clicked", G_CALLBACK(on_fx_reset_clicked), nullptr);

GtkWidget* fx_del_btn = gtk_button_new_with_label("Удалить трек");
gtk_style_context_add_class(gtk_widget_get_style_context(fx_del_btn), "blue-btn");
g_signal_connect(fx_del_btn, "clicked", G_CALLBACK(on_fx_del_clicked), nullptr);

gtk_box_pack_start(GTK_BOX(fx_btns), fx_save_btn, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(fx_btns), fx_rst_btn, FALSE, FALSE, 0);
gtk_box_pack_end(GTK_BOX(fx_btns), fx_del_btn, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(fx_page), fx_btns, FALSE, FALSE, 0);

gtk_stack_add_named(GTK_STACK(g_main_stack), fx_page, "track_fx_page");

// === ВСТРОЕННАЯ СТРАНИЦА ПЕРЕИМЕНОВАНИЯ ЗВУКА ===
GtkWidget* ren_page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
gtk_widget_set_margin_start(ren_page, 18);
gtk_widget_set_margin_end(ren_page, 18);
gtk_widget_set_margin_top(ren_page, 16);

GtkWidget* ren_hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
GtkWidget* ren_back_btn = gtk_button_new_with_label("← Назад");
g_signal_connect(ren_back_btn, "clicked", G_CALLBACK(on_ren_back_clicked), nullptr);
GtkWidget* ren_title = gtk_label_new("Переименовать звук");
gtk_style_context_add_class(gtk_widget_get_style_context(ren_title), "section-title");
gtk_widget_set_halign(ren_title, GTK_ALIGN_START);
gtk_box_pack_start(GTK_BOX(ren_hdr), ren_back_btn, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(ren_hdr), ren_title, TRUE, TRUE, 0);
gtk_box_pack_start(GTK_BOX(ren_page), ren_hdr, FALSE, FALSE, 0);

GtkWidget* ren_card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
gtk_style_context_add_class(gtk_widget_get_style_context(ren_card), "card");
GtkWidget* ren_hint = gtk_label_new("Введите новое название (формат файла сохранится автоматически):");
gtk_widget_set_halign(ren_hint, GTK_ALIGN_START);
g_ren_entry = gtk_entry_new();
g_signal_connect(g_ren_entry, "activate", G_CALLBACK(+[](GtkEntry*, gpointer) { on_ren_save_clicked(nullptr, nullptr); }), nullptr);
gtk_box_pack_start(GTK_BOX(ren_card), ren_hint, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(ren_card), g_ren_entry, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(ren_page), ren_card, FALSE, FALSE, 0);

GtkWidget* ren_btns = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
GtkWidget* ren_save_btn = gtk_button_new_with_label("Сохранить");
gtk_style_context_add_class(gtk_widget_get_style_context(ren_save_btn), "green-btn");
g_signal_connect(ren_save_btn, "clicked", G_CALLBACK(on_ren_save_clicked), nullptr);
gtk_box_pack_start(GTK_BOX(ren_btns), ren_save_btn, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(ren_page), ren_btns, FALSE, FALSE, 0);

gtk_stack_add_named(GTK_STACK(g_main_stack), ren_page, "track_ren_page");


// === 3. НИЖНИЙ ДОК-ПЛЕЕР (BOTTOM TRANSPORT DOCK) ===
GtkWidget* dock = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
gtk_style_context_add_class(gtk_widget_get_style_context(dock), "bottom-dock");
w_pause_btn = gtk_button_new_with_label(TR("pause"));
g_signal_connect(w_pause_btn, "clicked", G_CALLBACK(on_pause_btn_clicked), nullptr);
w_stop_btn = gtk_button_new_with_label(TR("stop"));
gtk_style_context_add_class(gtk_widget_get_style_context(w_stop_btn), "blue-btn");
g_signal_connect(w_stop_btn, "clicked", G_CALLBACK(on_stop_btn_clicked), nullptr);
g_time_label = gtk_label_new("00:00 / 00:00");
g_seek_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.0, 1.0, 0.005);
gtk_scale_set_draw_value(GTK_SCALE(g_seek_scale), FALSE);
gtk_widget_set_hexpand(g_seek_scale, TRUE);
g_signal_connect(g_seek_scale, "button-press-event", G_CALLBACK(on_seek_press), nullptr);
g_signal_connect(g_seek_scale, "button-release-event", G_CALLBACK(on_seek_release), nullptr);
g_vu_bar = gtk_progress_bar_new();
gtk_widget_set_size_request(g_vu_bar, 90, 10);
gtk_widget_set_valign(g_vu_bar, GTK_ALIGN_CENTER);
w_mic_lbl = gtk_label_new(TR("mic_l"));
GtkWidget* mic_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.0, 2.0, 0.05);
gtk_range_set_value(GTK_RANGE(mic_scale), g_mic_vol.load());
gtk_widget_set_size_request(mic_scale, 80, -1);
gtk_scale_set_draw_value(GTK_SCALE(mic_scale), FALSE);
g_signal_connect(mic_scale, "value-changed", G_CALLBACK(on_mic_vol_changed), nullptr);
w_loc_lbl = gtk_label_new(TR("loc_l"));
GtkWidget* loc_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.0, 1.5, 0.05);
gtk_range_set_value(GTK_RANGE(loc_scale), g_local_vol.load());
gtk_widget_set_size_request(loc_scale, 80, -1);
gtk_scale_set_draw_value(GTK_SCALE(loc_scale), FALSE);
g_signal_connect(loc_scale, "value-changed", G_CALLBACK(on_loc_vol_changed), nullptr);
gtk_box_pack_start(GTK_BOX(dock), w_pause_btn, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(dock), w_stop_btn, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(dock), g_time_label, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(dock), g_seek_scale, TRUE, TRUE, 0);
gtk_box_pack_start(GTK_BOX(dock), g_vu_bar, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(dock), w_mic_lbl, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(dock), mic_scale, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(dock), w_loc_lbl, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(dock), loc_scale, FALSE, FALSE, 0);
gtk_box_pack_start(GTK_BOX(root_vbox), dock, FALSE, FALSE, 0);
// === 4. НИЖНЯЯ СТРОКА СОСТОЯНИЯ ===
GtkWidget* status_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
gtk_style_context_add_class(gtk_widget_get_style_context(status_box), "status-bar");
g_status_label = gtk_label_new(TR("st_ready"));
gtk_widget_set_halign(g_status_label, GTK_ALIGN_START);
gtk_box_pack_start(GTK_BOX(status_box), g_status_label, TRUE, TRUE, 0);
gtk_box_pack_start(GTK_BOX(root_vbox), status_box, FALSE, FALSE, 0);
scan_sounds_data();
rebuild_categories_ui();
rebuild_list_ui();
apply_language_ui();
update_nav_styles();
std::thread(hotkey_listener_evdev).detach();
std::thread(hotkey_listener_x11).detach();
std::thread(voice_dsp_worker).detach();
std::thread(bg_setup_audio_thread).detach();
g_timeout_add(40, on_ui_timer, nullptr);
gtk_widget_show_all(g_window);
gtk_window_present(GTK_WINDOW(g_window));
show_nexia_splash();
    gtk_main();
cleanup_virtual_audio_native();
return 0;
}
