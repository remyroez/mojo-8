/*
 * MOJO-8 as a libretro core. It runs the same presets, scene, and song as the SDL3 sandbox; the
 * libretro frontend (such as RetroArch) replaces SDL for video, audio, input, and pacing.
 */

#include "libretro.h"

#include "demo_audio.hpp"
#include "demo_scene.hpp"
#include "presets.hpp"

#include "mojo8/mojo8.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using sandbox::ChiptunePlayer;
using sandbox::PresetId;
using sandbox::SandboxPreset;

/* ---- Frontend ---- */

/* Callbacks the frontend installs before it loads the core's content. */
struct Frontend {
    retro_environment_t environment = nullptr;
    retro_video_refresh_t video_refresh = nullptr;
    retro_audio_sample_batch_t audio_sample_batch = nullptr;
    retro_input_poll_t input_poll = nullptr;
    retro_input_state_t input_state = nullptr;
};

Frontend g_frontend;

bool environment(unsigned cmd, void* data) {
    return g_frontend.environment != nullptr && g_frontend.environment(cmd, data);
}

/* For commands that hand data to the frontend, which only reads it despite the `void*`. */
bool environment_set(unsigned cmd, const void* data) {
    return environment(cmd, const_cast<void*>(data));
}

void log_error(const char* text) {
    retro_log_callback log{};
    if (environment(RETRO_ENVIRONMENT_GET_LOG_INTERFACE, &log) && log.log != nullptr) {
        log.log(RETRO_LOG_ERROR, "[MOJO-8] %s\n", text);
    } else {
        std::fprintf(stderr, "[MOJO-8] %s\n", text);
    }
}

/* Shows a short on-screen message. Frontends without support for it ignore the request. */
void show_message(const char* text) {
    constexpr unsigned k_message_frames = 90U;
    const retro_message message{.msg = text, .frames = k_message_frames};
    environment_set(RETRO_ENVIRONMENT_SET_MESSAGE, &message);
}

/* ---- Presets and options ---- */

/* In save-state order: a preset's index is the `preset_id` stored in save states. */
constexpr std::array k_preset_ids = {PresetId::Console8, PresetId::Handheld8, PresetId::Master8};
constexpr size_t k_preset_count = k_preset_ids.size();

constexpr const char* k_preset_option = "mojo8_preset";

/* The first value is the default. The values match SandboxPreset::name. */
constexpr std::array<retro_variable, 2> k_variables = {{
    {k_preset_option, "Hardware Preset; Console-8|Handheld-8|Master-8"},
    {nullptr, nullptr},
}};

constexpr retro_input_descriptor describe_button(unsigned id, const char* description) {
    return {0U, RETRO_DEVICE_JOYPAD, 0U, id, description};
}

constexpr std::array<retro_input_descriptor, 5> k_input_descriptors = {{
    describe_button(RETRO_DEVICE_ID_JOYPAD_L, "Previous Preset"),
    describe_button(RETRO_DEVICE_ID_JOYPAD_R, "Next Preset"),
    describe_button(RETRO_DEVICE_ID_JOYPAD_SELECT, "Next Preset"),
    describe_button(RETRO_DEVICE_ID_JOYPAD_START, "Toggle Mute"),
    {0U, 0U, 0U, 0U, nullptr},
}};

/* ---- Save-state encoding ---- */

/*
 * Save-state layout, little-endian regardless of the platform:
 *
 *   header   magic "M8LR", u32 version, u8 preset_id, u8 reserved[3] (0), u64 body_size
 *   song     ChiptunePlayer::Snapshot, field by field
 *   body     u32 CRC-32 of the header and song, then the bytes from mojo8_state_save()
 *   padding  zeros up to retro_serialize_size()
 *
 * The MOJO-8 state carries its own CRC, so every byte is either covered by a checksum or known to
 * be zero.
 */
constexpr std::array<uint8_t, 4> k_state_magic = {'M', '8', 'L', 'R'};
constexpr uint32_t k_state_version = 1U;
constexpr size_t k_state_header_size = 4U + 4U + 1U + 3U + 8U;
constexpr size_t k_state_song_size = 4U + (1U + 4U) * 2U + (4U + 1U + 1U + 1U + 4U + 1U);
constexpr size_t k_state_crc_offset = k_state_header_size + k_state_song_size;
constexpr size_t k_state_prefix_size = k_state_crc_offset + 4U; /* Everything before MOJO-8's. */

/* CRC-32 as in IEEE 802.3, zlib, and PNG. */
uint32_t crc32(const uint8_t* data, size_t size) {
    uint32_t crc = 0xFFFFFFFFU;
    for (size_t i = 0U; i < size; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1U) ^ ((crc & 1U) != 0U ? 0xEDB88320U : 0U);
        }
    }
    return ~crc;
}

/* Both are used only after checking that the buffer holds `k_state_prefix_size` bytes. */

class ByteWriter {
public:
    explicit ByteWriter(uint8_t* out) : out_(out) {}

    void u8(uint8_t value) {
        *out_++ = value;
    }
    void u32(uint32_t value) {
        little_endian(value, 4U);
    }
    void u64(uint64_t value) {
        little_endian(value, 8U);
    }

private:
    void little_endian(uint64_t value, size_t bytes) {
        for (size_t i = 0U; i < bytes; ++i) {
            u8(static_cast<uint8_t>(value >> (8U * i)));
        }
    }

    uint8_t* out_;
};

class ByteReader {
public:
    explicit ByteReader(const uint8_t* in) : in_(in) {}

    uint8_t u8() {
        return *in_++;
    }
    uint32_t u32() {
        return static_cast<uint32_t>(little_endian(4U));
    }
    uint64_t u64() {
        return little_endian(8U);
    }

private:
    uint64_t little_endian(size_t bytes) {
        uint64_t value = 0U;
        for (size_t i = 0U; i < bytes; ++i) {
            value |= static_cast<uint64_t>(u8()) << (8U * i);
        }
        return value;
    }

    const uint8_t* in_;
};

void write_song(ByteWriter& out, const ChiptunePlayer::Snapshot& song) {
    out.u32(song.tick);
    out.u8(song.melody.note);
    out.u32(song.melody.age);
    out.u8(song.harmony.note);
    out.u32(song.harmony.age);
    out.u32(song.noise.rate_hz);
    out.u8(static_cast<uint8_t>(song.noise.mode));
    out.u8(song.noise.volume);
    out.u8(song.noise.decay);
    out.u32(song.noise.age);
    out.u8(song.noise.playing ? 1U : 0U);
}

/* Returns false if a field holds a value that write_song() never produces. */
bool read_song(ByteReader& in, ChiptunePlayer::Snapshot& song) {
    song.tick = in.u32();
    song.melody.note = in.u8();
    song.melody.age = in.u32();
    song.harmony.note = in.u8();
    song.harmony.age = in.u32();
    song.noise.rate_hz = in.u32();
    const uint8_t mode = in.u8();
    song.noise.mode = mode == 0U ? MOJO8_NOISE_LONG : MOJO8_NOISE_SHORT;
    song.noise.volume = in.u8();
    song.noise.decay = in.u8();
    song.noise.age = in.u32();
    const uint8_t playing = in.u8();
    song.noise.playing = playing != 0U;
    return mode <= 1U && playing <= 1U && ChiptunePlayer::is_valid(song);
}

/* ---- Machine: one preset with its MOJO-8 context, scene, and song ---- */

struct Mojo8Deleter {
    void operator()(mojo8_context_t* ctx) const noexcept {
        mojo8_destroy(ctx);
    }
};

struct Machine {
    SandboxPreset preset{};
    std::unique_ptr<mojo8_context_t, Mojo8Deleter> ctx;
    sandbox::DemoScene scene;
    ChiptunePlayer song;

    Machine() = default;
    /* The context points to `scene`, so a machine must stay where it is. */
    Machine(const Machine&) = delete;
    Machine& operator=(const Machine&) = delete;

    bool create(PresetId id) {
        preset = sandbox::make_preset(id);
        preset.config.video.on_scanline = sandbox::DemoScene::on_scanline;
        preset.config.video.callback_user_data = &scene;

        /* libretro audio is always interleaved stereo. */
        if (preset.config.audio.output_channels != 2U) {
            return false;
        }
        mojo8_context_t* raw_ctx = nullptr;
        if (mojo8_create(&preset.config, &raw_ctx) != MOJO8_OK) {
            return false;
        }
        ctx.reset(raw_ctx);
        return load_demo(id);
    }

    /* Restarts the demo from the power-on state. */
    bool restart(PresetId id) {
        return mojo8_reset(ctx.get()) == MOJO8_OK && load_demo(id);
    }

    size_t width() const {
        return preset.config.video.width;
    }
    size_t height() const {
        return preset.config.video.height;
    }

    /* PCM frames per video frame: 735 in every preset. */
    size_t audio_frames() const {
        return static_cast<size_t>(preset.config.audio.sample_rate) * preset.target_fps_den /
               preset.target_fps_num;
    }

private:
    bool load_demo(PresetId id) {
        return scene.load(ctx.get(), id, preset) && song.load(ctx.get());
    }
};

/* ---- Core ---- */

/*
 * Everything that exists while content is loaded.
 *
 * All presets are created up front. This gives the largest state size, and a save state of another
 * preset can load straight into that preset's own context: no allocation, and nothing to undo if
 * the state is rejected.
 */
class Core {
public:
    bool load() {
        size_t max_pixels = 0U;
        size_t max_audio_frames = 0U;
        size_t max_mojo8_size = 0U;
        for (size_t i = 0U; i < k_preset_count; ++i) {
            Machine& machine = machines_[i];
            if (!machine.create(k_preset_ids[i])) {
                log_error("Failed to set up a hardware preset.");
                return false;
            }
            max_width_ = std::max(max_width_, machine.width());
            max_height_ = std::max(max_height_, machine.height());
            max_pixels = std::max(max_pixels, machine.width() * machine.height());
            max_audio_frames = std::max(max_audio_frames, machine.audio_frames());
            max_mojo8_size = std::max(max_mojo8_size, mojo8_state_size(machine.ctx.get()));
        }
        serialize_size_ = k_state_prefix_size + max_mojo8_size;

        if (!negotiate_pixel_format()) {
            log_error("The frontend supports neither XRGB8888 nor RGB565.");
            return false;
        }
        index_buffer_.resize(max_pixels);
        if (rgb565_) {
            framebuffer_rgb565_.resize(max_pixels);
        } else {
            framebuffer_xrgb8888_.resize(max_pixels);
        }
        audio_buffer_.resize(max_audio_frames * 2U);

        active_ = preset_option().value_or(0U);
        return true;
    }

    void reset() {
        if (!restart(active_)) {
            log_error("Failed to reset the demo.");
        }
    }

    void run() {
        apply_option_change();
        handle_input();
        if (geometry_changed_) {
            /* libretro allows this only inside retro_run(), so unserialize() cannot do it. */
            const retro_game_geometry current = geometry();
            environment_set(RETRO_ENVIRONMENT_SET_GEOMETRY, &current);
            geometry_changed_ = false;
        }

        Machine& machine = active();
        mojo8_step_frame(machine.ctx.get());
        machine.scene.update(machine.ctx.get());
        output_video(machine);
        output_audio(machine);
    }

    retro_system_av_info av_info() const {
        const SandboxPreset& preset = active().preset;
        retro_system_av_info info{};
        info.geometry = geometry();
        info.timing.fps = static_cast<double>(preset.target_fps_num) /
                          static_cast<double>(preset.target_fps_den);
        info.timing.sample_rate = static_cast<double>(preset.config.audio.sample_rate);
        return info;
    }

    /* The largest state of any preset, so it stays the same when the preset changes. */
    size_t serialize_size() const {
        return serialize_size_;
    }

    bool serialize(void* data, size_t size) const {
        if (data == nullptr || size < serialize_size_) {
            return false;
        }
        const Machine& machine = active();
        auto* const bytes = static_cast<uint8_t*>(data);
        const size_t mojo8_size = mojo8_state_size(machine.ctx.get());

        ByteWriter out(bytes);
        for (const uint8_t byte : k_state_magic) {
            out.u8(byte);
        }
        out.u32(k_state_version);
        out.u8(static_cast<uint8_t>(active_));
        for (int i = 0; i < 3; ++i) {
            out.u8(0U); /* Reserved. */
        }
        out.u64(k_state_prefix_size - k_state_crc_offset + mojo8_size);
        write_song(out, machine.song.snapshot());
        out.u32(crc32(bytes, k_state_crc_offset));

        uint8_t* const mojo8_state = bytes + k_state_prefix_size;
        if (mojo8_state_save(machine.ctx.get(), mojo8_state, mojo8_size, nullptr) != MOJO8_OK) {
            return false;
        }
        std::fill(mojo8_state + mojo8_size, bytes + serialize_size_, uint8_t{0U});
        return true;
    }

    /* Either restores the whole state or changes nothing. */
    bool unserialize(const void* data, size_t size) {
        if (data == nullptr || size < serialize_size_) {
            return false;
        }
        const auto* const bytes = static_cast<const uint8_t*>(data);
        if (ByteReader(bytes + k_state_crc_offset).u32() != crc32(bytes, k_state_crc_offset)) {
            return false;
        }

        /* The checks below also reject states with a valid CRC that this core never writes. */
        ByteReader in(bytes);
        bool header_ok = true;
        for (const uint8_t byte : k_state_magic) {
            header_ok = in.u8() == byte && header_ok;
        }
        header_ok = in.u32() == k_state_version && header_ok;
        const size_t preset = in.u8();
        for (int i = 0; i < 3; ++i) {
            header_ok = in.u8() == 0U && header_ok;
        }
        const uint64_t body_size = in.u64();
        if (!header_ok || preset >= k_preset_count) {
            return false;
        }

        Machine& machine = machines_[preset];
        const size_t mojo8_size = mojo8_state_size(machine.ctx.get());
        if (body_size != k_state_prefix_size - k_state_crc_offset + mojo8_size) {
            return false;
        }
        const uint8_t* const mojo8_state = bytes + k_state_prefix_size;
        if (!std::all_of(mojo8_state + mojo8_size, bytes + serialize_size_, [](uint8_t byte) {
                return byte == 0U;
            })) {
            return false;
        }
        ChiptunePlayer::Snapshot song;
        if (!read_song(in, song)) {
            return false;
        }

        /* Atomic, and the last step that can fail. */
        if (mojo8_state_load(machine.ctx.get(), mojo8_state, mojo8_size) != MOJO8_OK) {
            return false;
        }
        machine.song.restore(song);
        machine.scene.sync(machine.ctx.get());
        activate(preset);
        return true;
    }

private:
    Machine& active() {
        return machines_[active_];
    }
    const Machine& active() const {
        return machines_[active_];
    }

    retro_game_geometry geometry() const {
        const size_t width = active().width();
        const size_t height = active().height();
        return {
            .base_width = static_cast<unsigned>(width),
            .base_height = static_cast<unsigned>(height),
            .max_width = static_cast<unsigned>(max_width_),
            .max_height = static_cast<unsigned>(max_height_),
            .aspect_ratio = static_cast<float>(width) / static_cast<float>(height),
        };
    }

    bool negotiate_pixel_format() {
        for (const retro_pixel_format format :
             {RETRO_PIXEL_FORMAT_XRGB8888, RETRO_PIXEL_FORMAT_RGB565}) {
            if (environment_set(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &format)) {
                rgb565_ = format == RETRO_PIXEL_FORMAT_RGB565;
                return true;
            }
        }
        return false;
    }

    /* ---- Preset selection ---- */

    /* The preset chosen in the core options, if the frontend supports them. */
    std::optional<size_t> preset_option() const {
        retro_variable variable{.key = k_preset_option, .value = nullptr};
        if (!environment(RETRO_ENVIRONMENT_GET_VARIABLE, &variable) || variable.value == nullptr) {
            return std::nullopt;
        }
        const std::string_view value = variable.value;
        for (size_t i = 0U; i < k_preset_count; ++i) {
            if (value == machines_[i].preset.name) {
                return i;
            }
        }
        return std::nullopt;
    }

    void apply_option_change() {
        bool updated = false;
        if (!environment(RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE, &updated) || !updated) {
            return;
        }
        const std::optional<size_t> preset = preset_option();
        if (preset.has_value() && *preset != active_) {
            switch_preset(*preset);
        }
    }

    /* Makes a machine the active one. Mute belongs to the player, so it carries over. */
    void activate(size_t preset) {
        geometry_changed_ = geometry_changed_ || preset != active_;
        active_ = preset;
        mojo8_audio_set_muted(active().ctx.get(), muted_);
    }

    /* Starts a preset from the beginning. */
    bool restart(size_t preset) {
        if (!machines_[preset].restart(k_preset_ids[preset])) {
            return false;
        }
        activate(preset);
        return true;
    }

    void switch_preset(size_t preset) {
        if (!restart(preset)) {
            log_error("Failed to switch the hardware preset.");
            return;
        }
        std::array<char, 64> text{};
        std::snprintf(
            text.data(),
            text.size(),
            "%s (%zux%zu)",
            active().preset.name,
            active().width(),
            active().height()
        );
        show_message(text.data());
    }

    /* ---- Input ---- */

    void handle_input() {
        g_frontend.input_poll();
        const bool previous = pressed(RETRO_DEVICE_ID_JOYPAD_L);
        const bool next_r = pressed(RETRO_DEVICE_ID_JOYPAD_R);
        const bool next_select = pressed(RETRO_DEVICE_ID_JOYPAD_SELECT);
        const bool mute = pressed(RETRO_DEVICE_ID_JOYPAD_START);

        const bool next = next_r || next_select;
        if (previous != next) {
            const size_t step = next ? 1U : k_preset_count - 1U;
            switch_preset((active_ + step) % k_preset_count);
        }
        if (mute) {
            muted_ = !muted_;
            mojo8_audio_set_muted(active().ctx.get(), muted_);
            show_message(muted_ ? "Sound off" : "Sound on");
        }
    }

    /* True on the frame a button goes down. Call exactly once per frame for each button. */
    bool pressed(unsigned id) {
        const bool down = g_frontend.input_state(0U, RETRO_DEVICE_JOYPAD, 0U, id) != 0;
        const bool was_down = std::exchange(held_[id], down);
        return down && !was_down;
    }

    /* ---- Output ---- */

    void output_video(Machine& machine) {
        const size_t width = machine.width();
        const size_t height = machine.height();
        mojo8_video_render(machine.ctx.get(), index_buffer_.data(), width);

        /* The palette belongs to the host, so the host turns the indices into colors. */
        const sandbox::MasterPalette& palette = machine.preset.master_palette;
        const auto pixel_count = static_cast<std::ptrdiff_t>(width * height);
        const auto indices_end = index_buffer_.begin() + pixel_count;
        const void* pixels = nullptr;
        size_t pixel_size = 0U;
        if (rgb565_) {
            std::transform(
                index_buffer_.begin(),
                indices_end,
                framebuffer_rgb565_.begin(),
                [&palette](uint8_t index) { return to_rgb565(palette[index]); }
            );
            pixels = framebuffer_rgb565_.data();
            pixel_size = sizeof(uint16_t);
        } else {
            std::transform(
                index_buffer_.begin(),
                indices_end,
                framebuffer_xrgb8888_.begin(),
                [&palette](uint8_t index) { return 0xFF000000U | palette[index]; }
            );
            pixels = framebuffer_xrgb8888_.data();
            pixel_size = sizeof(uint32_t);
        }
        g_frontend.video_refresh(
            pixels, static_cast<unsigned>(width), static_cast<unsigned>(height), width * pixel_size
        );
    }

    static uint16_t to_rgb565(uint32_t rgb) {
        const uint32_t r = (rgb >> 19U) & 0x1FU;
        const uint32_t g = (rgb >> 10U) & 0x3FU;
        const uint32_t b = (rgb >> 3U) & 0x1FU;
        return static_cast<uint16_t>((r << 11U) | (g << 5U) | b);
    }

    /* One song tick and exactly one video frame of PCM, so the frontend can sync to either. */
    void output_audio(Machine& machine) {
        machine.song.tick(machine.ctx.get());
        size_t frames = machine.audio_frames();
        const int16_t* pcm = audio_buffer_.data();
        if (mojo8_audio_render(machine.ctx.get(), audio_buffer_.data(), frames) != MOJO8_OK) {
            std::fill(audio_buffer_.begin(), audio_buffer_.end(), int16_t{0});
        }
        /* A frontend may take fewer frames than offered. */
        while (frames > 0U) {
            const size_t taken = g_frontend.audio_sample_batch(pcm, frames);
            if (taken == 0U || taken > frames) {
                break;
            }
            pcm += taken * 2U;
            frames -= taken;
        }
    }

    std::array<Machine, k_preset_count> machines_;
    size_t active_ = 0U; /* Index into `machines_` and `k_preset_ids`. */
    bool muted_ = false;
    bool geometry_changed_ = false; /* The frontend does not know the current size yet. */
    bool rgb565_ = false;
    std::array<bool, RETRO_DEVICE_ID_JOYPAD_R3 + 1U> held_{};

    size_t max_width_ = 0U;
    size_t max_height_ = 0U;
    size_t serialize_size_ = 0U;

    /* Sized for the largest preset, so switching presets never reallocates them. */
    std::vector<uint8_t> index_buffer_;
    std::vector<uint32_t> framebuffer_xrgb8888_;
    std::vector<uint16_t> framebuffer_rgb565_;
    std::vector<int16_t> audio_buffer_;
};

/* The libretro API passes no user data, so this is global. Null while nothing is loaded. */
std::unique_ptr<Core> g_core;

/*
 * Runs `action` and logs any exception. Every entry point that can throw goes through here, because
 * an exception must not unwind into the frontend, which is usually written in C.
 * Returns false if there was an exception.
 */
template <typename Action>
bool guard(Action&& action) {
    try {
        action();
        return true;
    } catch (const std::exception& error) {
        log_error(error.what());
    } catch (...) {
        log_error("Unknown exception.");
    }
    return false;
}

}  // namespace

/* ---- libretro API ---- */

unsigned retro_api_version(void) {
    return RETRO_API_VERSION;
}

void retro_get_system_info(struct retro_system_info* info) {
    *info = {};
    info->library_name = "MOJO-8 Sandbox";
    info->library_version = mojo8_version_string();
    info->valid_extensions = "";
    info->need_fullpath = false;
    info->block_extract = false;
}

void retro_set_environment(retro_environment_t cb) {
    g_frontend.environment = cb;
    constexpr bool supports_no_game = true;
    environment_set(RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME, &supports_no_game);
    environment_set(RETRO_ENVIRONMENT_SET_VARIABLES, k_variables.data());
    environment_set(RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS, k_input_descriptors.data());
}

void retro_set_video_refresh(retro_video_refresh_t cb) {
    g_frontend.video_refresh = cb;
}

void retro_set_audio_sample(retro_audio_sample_t) {
    /* Unused: the core submits whole frames through the batch callback. */
}

void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) {
    g_frontend.audio_sample_batch = cb;
}

void retro_set_input_poll(retro_input_poll_t cb) {
    g_frontend.input_poll = cb;
}

void retro_set_input_state(retro_input_state_t cb) {
    g_frontend.input_state = cb;
}

void retro_init(void) {}

/* A frontend may keep the library loaded and initialize it again, so leave no stale callbacks. */
void retro_deinit(void) {
    g_core.reset();
    g_frontend = Frontend{};
}

void retro_set_controller_port_device(unsigned, unsigned) {}

/* `game` is null when the core starts without content. The demo ignores any content it gets. */
bool retro_load_game(const struct retro_game_info*) {
    g_core.reset();
    guard([] {
        auto core = std::make_unique<Core>();
        if (core->load()) {
            g_core = std::move(core);
        }
    });
    return g_core != nullptr;
}

bool retro_load_game_special(unsigned, const struct retro_game_info*, size_t) {
    return false;
}

void retro_unload_game(void) {
    g_core.reset();
}

void retro_get_system_av_info(struct retro_system_av_info* info) {
    *info = g_core != nullptr ? g_core->av_info() : retro_system_av_info{};
}

unsigned retro_get_region(void) {
    return RETRO_REGION_NTSC;
}

void retro_reset(void) {
    if (g_core != nullptr) {
        guard([] { g_core->reset(); });
    }
}

void retro_run(void) {
    if (g_core != nullptr) {
        guard([] { g_core->run(); });
    }
}

size_t retro_serialize_size(void) {
    return g_core != nullptr ? g_core->serialize_size() : 0U;
}

bool retro_serialize(void* data, size_t size) {
    return g_core != nullptr && g_core->serialize(data, size);
}

bool retro_unserialize(const void* data, size_t size) {
    return g_core != nullptr && g_core->unserialize(data, size);
}

void retro_cheat_reset(void) {}

void retro_cheat_set(unsigned, bool, const char*) {}

void* retro_get_memory_data(unsigned) {
    return nullptr;
}

size_t retro_get_memory_size(unsigned) {
    return 0U;
}
