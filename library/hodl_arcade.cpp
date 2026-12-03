// license:BSD-3-Clause
//
// The library behind include/hodl_arcade.h. It starts MAME on a thread of its own and
// stands in for MAME's usual "operating system" layer: no window, no keyboard, no sound
// card. Pictures and sound go into buffers the host reads; controls come from the host.
//
// Built by tools/build_library.py against the libraries of a finished MAME build.

#include "emu.h"
#include "emuopts.h"
#include "main.h"
#include "render.h"
#include "rendersw.hxx"
#include "drivenum.h"
#include "input.h"
#include "inputdev.h"
#include "unzip.h"
#include "uiinput.h"

#include "frontend/mame/ui/menuitem.h"

#include "frontend/mame/audit.h"
#include "frontend/mame/clifront.h"

#include "osdepend.h"
#include "interface/audio.h"
#include "interface/inputdev.h"
#include "interface/inputman.h"
#include "interface/midiport.h"
#include "interface/nethandler.h"
#include "modules/lib/osdobj_common.h"

#include "hodl_arcade.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <deque>
#include <mutex>
#include <sstream>
#include <thread>

namespace {

struct built_in_game { const char *name; const char *title; const char *maker; int year; };

// Written by tools/build_library.py from config/games.json.
constexpr built_in_game GAMES[] = {
#include "hodl_games.inc"
};
constexpr int GAME_COUNT = int(std::size(GAMES));

constexpr int PLAYERS = 2;
constexpr size_t AUDIO_LIMIT = HODL_SAMPLE_RATE * 2; // one second of stereo samples

// Everything shared between the host's threads and the emulator thread.
struct shared_state
{
    std::atomic<hodl_state> state{ HODL_STOPPED };
    std::atomic<bool> stop_requested{ false };
    std::atomic<bool> pause_requested{ false };
    std::atomic<uint32_t> buttons[PLAYERS]{};
    std::atomic<int> trackball_x[PLAYERS]{};
    std::atomic<int> trackball_y[PLAYERS]{};

    std::mutex frame_lock;
    std::vector<uint32_t> frame;
    int width = 0, height = 0;
    uint64_t frame_number = 0;

    std::mutex audio_lock;
    std::deque<int16_t> audio;

    std::mutex text_lock;
    std::string error;
    std::vector<hodl_control> controls;
};

shared_state g;
std::thread *g_thread = nullptr; // a pointer, so ending the process cannot trip over it

void set_error(std::string text)
{
    std::lock_guard<std::mutex> lock(g.text_lock);
    g.error = std::move(text);
}

// Collects MAME's error messages instead of letting them go to a console.
class message_catcher : public osd_output
{
public:
    message_catcher() { osd_output::push(this); }
    ~message_catcher() { osd_output::pop(this); }

    virtual void output_callback(osd_output_channel channel, util::format_argument_pack<char> const &args) override
    {
        if (channel != OSD_OUTPUT_CHANNEL_ERROR)
            return;
        std::ostringstream text;
        util::stream_format(text, args);
        std::lock_guard<std::mutex> lock(m_lock);
        if (m_text.size() < 4000)
            m_text += text.str();
    }

    std::string text()
    {
        std::lock_guard<std::mutex> lock(m_lock);
        return m_text;
    }

private:
    std::mutex m_lock;
    std::string m_text;
};

class no_font : public osd_font
{
public:
    virtual bool open(std::string const &, std::string const &, int &) override { return false; }
    virtual void close() override { }
    virtual bool get_bitmap(char32_t, bitmap_argb32 &, std::int32_t &, std::int32_t &, std::int32_t &) override { return false; }
};

uint32_t bit_for(ioport_type type)
{
    switch (type)
    {
    case IPT_JOYSTICK_UP:    return HODL_UP;
    case IPT_JOYSTICK_DOWN:  return HODL_DOWN;
    case IPT_JOYSTICK_LEFT:  return HODL_LEFT;
    case IPT_JOYSTICK_RIGHT: return HODL_RIGHT;
    case IPT_BUTTON1:        return HODL_BUTTON1;
    case IPT_BUTTON2:        return HODL_BUTTON2;
    case IPT_BUTTON3:        return HODL_BUTTON3;
    case IPT_BUTTON4:        return HODL_BUTTON4;
    case IPT_BUTTON5:        return HODL_BUTTON5;
    case IPT_BUTTON6:        return HODL_BUTTON6;
    case IPT_START1:         return HODL_START1;
    case IPT_START2:         return HODL_START2;
    case IPT_COIN1:          return HODL_COIN1;
    case IPT_COIN2:          return HODL_COIN2;
    default:                 return 0;
    }
}

class host_osd : public osd_interface
{
public:
    virtual ~host_osd() override { }

    virtual void init(running_machine &machine) override
    {
        m_machine = &machine;
        m_target = machine.render().target_alloc();
        // Hand over the game's own pixels; the host gives the screen its shape. Otherwise
        // a 4:3 picture is squeezed into the pixel grid with black bars beside it.
        m_target->set_keepaspect(false);
        machine.render().set_ui_target(*m_target);

        // One virtual mouse per player drives the trackball games.
        for (int player = 0; player < PLAYERS; player++)
        {
            std::string const name = util::string_format("HODL trackball %d", player + 1);
            osd::input_device &device = machine.input().add_device(DEVICE_CLASS_MOUSE, name, name, nullptr);
            device.add_item("X", "X", ITEM_ID_XAXIS, &read_axis, &m_axis[player][0]);
            device.add_item("Y", "Y", ITEM_ID_YAXIS, &read_axis, &m_axis[player][1]);
        }
    }

    virtual void update(bool skip_redraw) override
    {
        if (g.stop_requested)
        {
            m_machine->schedule_exit();
            return;
        }
        if (m_machine->phase() != machine_phase::RUNNING)
            return;

        if (!m_controls_listed)
            list_controls();

        bool const pause = g.pause_requested;
        if (pause != m_paused)
        {
            if (pause)
                m_machine->pause();
            else
                m_machine->resume();
            m_paused = pause;
        }

        if (!skip_redraw)
            draw();
        g.state = HODL_RUNNING;
    }

    virtual void input_update(bool relative_reset) override
    {
        if (relative_reset)
        {
            for (int player = 0; player < PLAYERS; player++)
            {
                m_axis[player][0] = g.trackball_x[player].exchange(0) * osd::input_device::RELATIVE_PER_PIXEL;
                m_axis[player][1] = g.trackball_y[player].exchange(0) * osd::input_device::RELATIVE_PER_PIXEL;
            }
        }
        for (auto const &entry : m_digital)
            entry.field->set_value((g.buttons[entry.player].load() & entry.bit) ? 1 : 0);
    }

    virtual void check_osd_inputs() override { }
    virtual void set_verbose(bool) override { }
    virtual void init_debugger() override { }
    virtual void wait_for_debugger(device_t &, bool) override { }

    virtual bool no_sound() override { return false; }
    virtual bool sound_external_per_channel_volume() override { return false; }
    virtual bool sound_split_streams_per_source() override { return false; }
    virtual uint32_t sound_get_generation() override { return 1; }

    virtual osd::audio_info sound_get_information() override
    {
        osd::audio_info info;
        info.m_generation = 1;
        info.m_default_sink = 1;
        info.m_default_source = 0;
        info.m_nodes.resize(1);
        auto &node = info.m_nodes[0];
        node.m_name = node.m_display_name = "hodl";
        node.m_id = 1;
        node.m_rate = osd::audio_rate_range{ HODL_SAMPLE_RATE, HODL_SAMPLE_RATE, HODL_SAMPLE_RATE };
        node.m_port_names = { "FL", "FR" };
        node.m_port_positions = { osd::channel_position::FL(), osd::channel_position::FR() };
        node.m_sinks = 2;
        node.m_sources = 0;
        return info;
    }

    virtual uint32_t sound_stream_sink_open(uint32_t, std::string, uint32_t) override { return 1; }
    virtual uint32_t sound_stream_source_open(uint32_t, std::string, uint32_t) override { return 0; }
    virtual void sound_stream_close(uint32_t) override { }

    virtual void sound_stream_sink_update(uint32_t, const int16_t *buffer, int samples_this_frame) override
    {
        std::lock_guard<std::mutex> lock(g.audio_lock);
        g.audio.insert(g.audio.end(), buffer, buffer + size_t(samples_this_frame) * 2);
        // A host that falls behind loses the oldest sound, not the newest.
        if (g.audio.size() > AUDIO_LIMIT)
            g.audio.erase(g.audio.begin(), g.audio.begin() + (g.audio.size() - AUDIO_LIMIT));
    }

    virtual void sound_stream_source_update(uint32_t, int16_t *, int) override { }
    virtual void sound_stream_set_volumes(uint32_t, const std::vector<float> &) override { }
    virtual void sound_begin_update() override { }
    virtual void sound_end_update() override { }

    virtual void customize_input_type_list(std::vector<input_type_entry> &) override { }
    virtual void add_audio_to_recording(const int16_t *, int) override { }
    virtual std::vector<ui::menu_item> get_slider_list() override { return {}; }
    virtual osd_font::ptr font_alloc() override { return std::make_unique<no_font>(); }
    virtual bool get_font_families(std::string const &, std::vector<std::pair<std::string, std::string> > &) override { return false; }
    virtual bool execute_command(const char *) override { return false; }
    virtual std::unique_ptr<osd::midi_input_port> create_midi_input(std::string_view) override { return nullptr; }
    virtual std::unique_ptr<osd::midi_output_port> create_midi_output(std::string_view) override { return nullptr; }
    virtual std::vector<osd::midi_port_info> list_midi_ports() override { return {}; }
    virtual std::unique_ptr<osd::network_device> open_network_device(int, osd::network_handler &) override { return nullptr; }
    virtual std::vector<osd::network_device_info> list_network_devices() override { return {}; }

private:
    struct digital_entry { ioport_field *field; int player; uint32_t bit; };

    static s32 read_axis(void *, void *item) { return *static_cast<s32 const *>(item); }

    void list_controls()
    {
        std::vector<hodl_control> controls;
        for (auto const &port : m_machine->ioport().ports())
        {
            for (ioport_field &field : port.second->fields())
            {
                // Cocktail-table copies and switched-off fields are not controls to offer.
                if (field.cocktail() || !field.enabled() || field.player() >= PLAYERS)
                    continue;
                uint32_t const bit = bit_for(field.type());
                bool const trackball = field.type() == IPT_TRACKBALL_X || field.type() == IPT_TRACKBALL_Y;
                if (!bit && !trackball)
                    continue;

                int player = field.player();
                if (field.type() == IPT_START2 || field.type() == IPT_COIN2)
                    player = 0; // cabinet buttons, whatever player MAME files them under
                if (bit)
                    m_digital.push_back({ &field, player, bit });

                hodl_control control{};
                control.player = player;
                control.button = bit;
                control.trackball = trackball ? 1 : 0;
                std::strncpy(control.label, field.name().c_str(), sizeof(control.label) - 1);
                bool const known = std::any_of(controls.begin(), controls.end(), [&control] (hodl_control const &c) {
                    return c.player == control.player && c.button == control.button && std::strcmp(c.label, control.label) == 0; });
                if (!known)
                    controls.push_back(control);
            }
        }
        m_controls_listed = true;
        std::lock_guard<std::mutex> lock(g.text_lock);
        g.controls = std::move(controls);
    }

    void draw()
    {
        s32 width = 0, height = 0;
        m_target->compute_minimum_size(width, height);
        if (width <= 0 || height <= 0 || width > 2048 || height > 2048)
            return;
        m_target->set_bounds(width, height);
        m_pixels.assign(size_t(width) * height, 0);

        render_primitive_list &primitives = m_target->get_primitives();
        primitives.acquire_lock();
        software_renderer<u32, 0,0,0, 16,8,0>::draw_primitives(primitives, m_pixels.data(), width, height, width);
        primitives.release_lock();
        for (uint32_t &pixel : m_pixels)
            pixel |= 0xff000000u;

        std::lock_guard<std::mutex> lock(g.frame_lock);
        g.frame.swap(m_pixels);
        g.width = width;
        g.height = height;
        g.frame_number++;
    }

    running_machine *m_machine = nullptr;
    render_target *m_target = nullptr;
    std::vector<uint32_t> m_pixels;
    std::vector<digital_entry> m_digital;
    s32 m_axis[PLAYERS][2] = {};
    bool m_controls_listed = false;
    bool m_paused = false;
};

built_in_game const *find_game(const char *name)
{
    if (name)
        for (built_in_game const &game : GAMES)
            if (std::strcmp(game.name, name) == 0)
                return &game;
    return nullptr;
}

hodl_status audit(const char *game, const char *rom_dir)
{
    message_catcher messages;
    try
    {
        osd_options options;
        options.set_value(OPTION_MEDIAPATH, rom_dir, OPTION_PRIORITY_CMDLINE);
        driver_enumerator drivers(options, game);
        if (!drivers.next())
            return HODL_ERR_UNKNOWN_GAME;
        media_auditor auditor(drivers);
        media_auditor::summary const result = auditor.audit_media(AUDIT_VALIDATE_FAST);
        util::archive_file::cache_clear();

        switch (result)
        {
        case media_auditor::CORRECT:
        case media_auditor::BEST_AVAILABLE:
        case media_auditor::NONE_NEEDED:
            return HODL_OK;
        case media_auditor::INCORRECT:
            set_error(std::string("ROM files for ") + game + " do not match the expected ones");
            return HODL_ERR_BAD_FILES;
        default:
            set_error(std::string("ROM files for ") + game + " were not found");
            return HODL_ERR_MISSING_FILES;
        }
    }
    catch (std::exception const &error)
    {
        set_error(error.what());
        return HODL_ERR_FAILED;
    }
}

void emulate(std::vector<std::string> args)
{
    message_catcher messages;
    int result = EMU_ERR_FATALERROR;
    try
    {
        osd_options options;
        host_osd *osd = new host_osd;
        result = emulator_info::start_frontend(options, *osd, args);
        delete osd;
    }
    catch (std::exception const &error)
    {
        set_error(error.what());
    }
    catch (...)
    {
        set_error("the emulator stopped on an unknown error");
    }

    bool const failed = result != EMU_ERR_NONE;
    if (failed && !messages.text().empty())
        set_error(messages.text());
    else if (failed)
        set_error("the emulator ended with code " + std::to_string(result));
    g.state = failed ? HODL_FAILED : HODL_STOPPED;
}

void join_thread()
{
    if (g_thread)
    {
        g_thread->join();
        delete g_thread;
        g_thread = nullptr;
    }
}

bool running()
{
    hodl_state const state = g.state;
    return state == HODL_STARTING || state == HODL_RUNNING;
}

} // anonymous namespace


extern "C" {

HODL_API uint32_t hodl_api_version(void) { return HODL_API_VERSION; }

HODL_API int hodl_game_count(void) { return GAME_COUNT; }

HODL_API hodl_status hodl_get_game(int index, hodl_game *out)
{
    if (!out || index < 0 || index >= GAME_COUNT)
        return HODL_ERR_ARGUMENT;
    *out = hodl_game{ GAMES[index].name, GAMES[index].title, GAMES[index].maker, GAMES[index].year };
    return HODL_OK;
}

HODL_API hodl_status hodl_check_files(const char *game, const char *rom_dir)
{
    if (!rom_dir || !*rom_dir)
        return HODL_ERR_ARGUMENT;
    if (!find_game(game))
        return HODL_ERR_UNKNOWN_GAME;
    if (running())
        return HODL_ERR_BUSY;
    return audit(game, rom_dir);
}

HODL_API hodl_status hodl_start(const hodl_config *config)
{
    if (!config || config->struct_size < sizeof(hodl_config) || !config->rom_dir || !*config->rom_dir
            || !config->save_dir || !*config->save_dir)
        return HODL_ERR_ARGUMENT;
    if (!find_game(config->game))
        return HODL_ERR_UNKNOWN_GAME;
    if (running())
        return HODL_ERR_BUSY;
    join_thread();
    set_error("");

    if (!(config->flags & HODL_SKIP_FILE_CHECK))
    {
        hodl_status const files = audit(config->game, config->rom_dir);
        if (files != HODL_OK)
            return files;
    }

    g.stop_requested = false;
    g.pause_requested = false;
    for (int player = 0; player < PLAYERS; player++)
    {
        g.buttons[player] = 0;
        g.trackball_x[player] = 0;
        g.trackball_y[player] = 0;
    }
    {
        std::lock_guard<std::mutex> lock(g.frame_lock);
        g.frame.clear();
        g.width = g.height = 0;
        g.frame_number = 0;
    }
    {
        std::lock_guard<std::mutex> lock(g.audio_lock);
        g.audio.clear();
    }
    {
        std::lock_guard<std::mutex> lock(g.text_lock);
        g.controls.clear();
    }

    std::string const save = config->save_dir;
    std::vector<std::string> args{
        "hodlarcade", config->game,
        "-noreadconfig", "-skip_gameinfo", "-noplugins", "-nodebug",
        "-video", "none", "-mouse", "-samplerate", std::to_string(HODL_SAMPLE_RATE),
        "-rompath", config->rom_dir,
        "-samplepath", std::string(config->rom_dir) + "/samples",
        "-homepath", save,
        "-cfg_directory", save + "/cfg",
        "-nvram_directory", save + "/nvram",
        "-state_directory", save + "/sta",
        "-snapshot_directory", save + "/snap",
        "-diff_directory", save + "/diff",
        "-input_directory", save + "/inp",
        "-comment_directory", save + "/comments",
        "-share_directory", save + "/share" };
    if (config->flags & HODL_UNTHROTTLED)
        args.emplace_back("-nothrottle");

    try
    {
        g.state = HODL_STARTING;
        g_thread = new std::thread(emulate, std::move(args));
    }
    catch (std::exception const &error)
    {
        g.state = HODL_STOPPED;
        set_error(error.what());
        return HODL_ERR_FAILED;
    }
    return HODL_OK;
}

HODL_API hodl_state hodl_get_state(void) { return g.state; }

HODL_API void hodl_stop(void)
{
    g.stop_requested = true;
    join_thread();
    g.state = HODL_STOPPED;
}

HODL_API void hodl_set_paused(int paused) { g.pause_requested = paused != 0; }

HODL_API void hodl_set_buttons(int player, uint32_t buttons)
{
    if (player >= 0 && player < PLAYERS)
        g.buttons[player] = buttons;
}

HODL_API void hodl_move_trackball(int player, int dx, int dy)
{
    if (player >= 0 && player < PLAYERS)
    {
        g.trackball_x[player] += dx;
        g.trackball_y[player] += dy;
    }
}

HODL_API int hodl_control_count(void)
{
    std::lock_guard<std::mutex> lock(g.text_lock);
    return int(g.controls.size());
}

HODL_API hodl_status hodl_get_control(int index, hodl_control *out)
{
    std::lock_guard<std::mutex> lock(g.text_lock);
    if (!out || index < 0 || index >= int(g.controls.size()))
        return HODL_ERR_ARGUMENT;
    *out = g.controls[index];
    return HODL_OK;
}

HODL_API uint64_t hodl_copy_frame(void *bgra, size_t capacity, int *width, int *height)
{
    std::lock_guard<std::mutex> lock(g.frame_lock);
    if (g.frame_number == 0)
        return 0;
    if (width)
        *width = g.width;
    if (height)
        *height = g.height;
    size_t const bytes = g.frame.size() * sizeof(uint32_t);
    if (bgra && capacity >= bytes)
        std::memcpy(bgra, g.frame.data(), bytes);
    return g.frame_number;
}

HODL_API size_t hodl_read_audio(int16_t *samples, size_t max_frames)
{
    if (!samples)
        return 0;
    std::lock_guard<std::mutex> lock(g.audio_lock);
    size_t const frames = std::min(max_frames, g.audio.size() / 2);
    std::copy_n(g.audio.begin(), frames * 2, samples);
    g.audio.erase(g.audio.begin(), g.audio.begin() + frames * 2);
    return frames;
}

HODL_API size_t hodl_get_error(char *text, size_t capacity)
{
    std::lock_guard<std::mutex> lock(g.text_lock);
    if (text && capacity)
    {
        size_t const length = std::min(capacity - 1, g.error.size());
        std::memcpy(text, g.error.data(), length);
        text[length] = 0;
    }
    return g.error.size();
}

} // extern "C"
