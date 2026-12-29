#include "demo_audio.hpp"
#include "demo_scene.hpp"
#include "presets.hpp"

#include "mojo8/mojo8.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

using sandbox::PresetId;
using sandbox::SandboxPreset;

struct Mojo8Deleter {
    void operator()(mojo8_context_t* ctx) const noexcept {
        mojo8_destroy(ctx);
    }
};

using Mojo8Ptr = std::unique_ptr<mojo8_context_t, Mojo8Deleter>;

/*
 * A save slot for the active preset. MOJO-8 serializes its own state only, so the host adds the
 * song position. The scene needs nothing extra: it derives everything from the frame count.
 */
struct SaveSlot {
    std::vector<uint8_t> state; /* Empty while there is no save. */
    sandbox::ChiptunePlayer music;
};

struct SandboxHost {
    Mojo8Ptr ctx;
    SDL_Texture* texture = nullptr;
    SDL_AudioStream* audio_stream = nullptr;
    std::vector<uint8_t> index_buffer; /* Palette indices rendered by MOJO-8. */
    std::vector<uint32_t> framebuffer; /* XRGB8888 pixels converted by the host. */
    std::vector<int16_t> audio_buffer; /* PCM for one song tick. */
    sandbox::DemoScene scene;
    sandbox::ChiptunePlayer music;
    uint16_t width = 0;
    uint16_t height = 0;
    SandboxPreset active_preset{};
    SaveSlot save_slot;
    std::string notice;         /* Short message in the window title. */
    uint64_t notice_end_ms = 0; /* SDL_GetTicks() time at which `notice` disappears. */
    bool muted = false;

    void release_media() noexcept {
        if (audio_stream != nullptr) {
            SDL_DestroyAudioStream(audio_stream);
            audio_stream = nullptr;
        }
        if (texture != nullptr) {
            SDL_DestroyTexture(texture);
            texture = nullptr;
        }
    }

    bool load_preset(SDL_Window* window, SDL_Renderer* renderer, PresetId preset_id) {
        release_media();
        save_slot.state.clear(); /* A state only fits the config it was saved with. */
        notice.clear();

        SandboxPreset preset = sandbox::make_preset(preset_id);
        preset.config.video.on_scanline = sandbox::DemoScene::on_scanline;
        preset.config.video.callback_user_data = &scene;

        mojo8_context_t* raw_ctx = nullptr;
        if (mojo8_create(&preset.config, &raw_ctx) != MOJO8_OK) {
            std::fprintf(stderr, "Failed to create mojo8 context for %s\n", preset.name);
            return false;
        }
        ctx.reset(raw_ctx);
        active_preset = std::move(preset);

        if (!scene.load(ctx.get(), preset_id, active_preset)) {
            std::fprintf(stderr, "Failed to load the demo scene for %s\n", active_preset.name);
            return false;
        }

        if (!music.load(ctx.get())) {
            std::fprintf(stderr, "Failed to load the demo song for %s\n", active_preset.name);
            return false;
        }

        mojo8_audio_set_muted(ctx.get(), muted);

        mojo8_video_get_size(ctx.get(), &width, &height);
        const size_t pixel_count = static_cast<size_t>(width) * static_cast<size_t>(height);
        index_buffer.assign(pixel_count, 0U);
        framebuffer.assign(pixel_count, 0U);

        texture = SDL_CreateTexture(
            renderer,
            SDL_PIXELFORMAT_XRGB8888,
            SDL_TEXTUREACCESS_STREAMING,
            static_cast<int>(width),
            static_cast<int>(height)
        );
        if (texture == nullptr) {
            std::fprintf(stderr, "SDL_CreateTexture failed: %s\n", SDL_GetError());
            return false;
        }
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
        SDL_SetRenderLogicalPresentation(
            renderer,
            static_cast<int>(width),
            static_cast<int>(height),
            SDL_LOGICAL_PRESENTATION_LETTERBOX
        );

        const mojo8_audio_config_t& audio = active_preset.config.audio;
        SDL_AudioSpec spec{};
        spec.format = SDL_AUDIO_S16;
        spec.channels = static_cast<int>(audio.output_channels);
        spec.freq = static_cast<int>(audio.sample_rate);

        audio_stream = SDL_OpenAudioDeviceStream(
            SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
            &spec,
            nullptr,
            nullptr
        );
        if (audio_stream == nullptr) {
            std::fprintf(stderr, "SDL_OpenAudioDeviceStream failed: %s\n", SDL_GetError());
            return false;
        }
        if (!SDL_ResumeAudioStreamDevice(audio_stream)) {
            std::fprintf(stderr, "SDL_ResumeAudioStreamDevice failed: %s\n", SDL_GetError());
            return false;
        }

        update_title(window);
        return true;
    }

    /*
     * Tops up the SDL audio queue. The song advances with the audio it renders, not with the
     * display. Each call renders at most a full queue (4 ticks, about 67 ms), so sound keeps up
     * with displays somewhat below 60 Hz but gaps if a video frame takes longer than the queue.
     * Returns false if audio can no longer be rendered or queued.
     */
    bool pump_audio() {
        constexpr int k_queued_ticks = 4;

        const mojo8_audio_config_t& audio = active_preset.config.audio;
        const size_t frames_per_tick = static_cast<size_t>(audio.sample_rate) *
                                       active_preset.target_fps_den / active_preset.target_fps_num;
        audio_buffer.resize(frames_per_tick * audio.output_channels);
        const int tick_bytes = static_cast<int>(audio_buffer.size() * sizeof(int16_t));
        const int target_bytes = tick_bytes * k_queued_ticks;

        for (int tick = 0; tick < k_queued_ticks; ++tick) {
            const int queued_bytes = SDL_GetAudioStreamQueued(audio_stream);
            if (queued_bytes < 0) {
                std::fprintf(stderr, "SDL_GetAudioStreamQueued failed: %s\n", SDL_GetError());
                return false;
            }
            if (queued_bytes >= target_bytes) {
                break;
            }
            music.tick(ctx.get());
            if (mojo8_audio_render(ctx.get(), audio_buffer.data(), frames_per_tick) != MOJO8_OK) {
                std::fprintf(stderr, "mojo8_audio_render failed\n");
                return false;
            }
            if (!SDL_PutAudioStreamData(audio_stream, audio_buffer.data(), tick_bytes)) {
                std::fprintf(stderr, "SDL_PutAudioStreamData failed: %s\n", SDL_GetError());
                return false;
            }
        }
        return true;
    }

    void save_state(SDL_Window* window) {
        save_slot.state.resize(mojo8_state_size(ctx.get()));
        const mojo8_status_t status = mojo8_state_save(
            ctx.get(), save_slot.state.data(), save_slot.state.size(), nullptr
        );
        if (status != MOJO8_OK) {
            std::fprintf(stderr, "mojo8_state_save failed: %d\n", static_cast<int>(status));
            save_slot.state.clear();
            show_notice(window, "SAVE FAILED");
            return;
        }
        save_slot.music = music;
        show_notice(window, "STATE SAVED");
    }

    void load_state(SDL_Window* window) {
        if (save_slot.state.empty()) {
            show_notice(window, "NO SAVED STATE");
            return;
        }
        const mojo8_status_t status =
            mojo8_state_load(ctx.get(), save_slot.state.data(), save_slot.state.size());
        if (status != MOJO8_OK) {
            std::fprintf(stderr, "mojo8_state_load failed: %d\n", static_cast<int>(status));
            show_notice(window, "LOAD FAILED");
            return;
        }
        music = save_slot.music;
        /* Drop audio rendered before the load so that the restored song is heard at once. */
        if (!SDL_ClearAudioStream(audio_stream)) {
            /* The load itself succeeded; the old audio just plays to its end first. */
            std::fprintf(stderr, "Warning: SDL_ClearAudioStream failed: %s\n", SDL_GetError());
            show_notice(window, "STATE LOADED, AUDIO NOT CLEARED");
            return;
        }
        show_notice(window, "STATE LOADED");
    }

    void show_notice(SDL_Window* window, const char* text) {
        constexpr uint64_t k_notice_ms = 1500U;
        notice = text;
        notice_end_ms = SDL_GetTicks() + k_notice_ms;
        update_title(window);
    }

    void expire_notice(SDL_Window* window) {
        if (!notice.empty() && SDL_GetTicks() >= notice_end_ms) {
            notice.clear();
            update_title(window);
        }
    }

    /* Converts the palette-index framebuffer to XRGB8888 through the host-owned palette. */
    void convert_indices() {
        const auto& palette = active_preset.master_palette;
        std::transform(
            index_buffer.begin(),
            index_buffer.end(),
            framebuffer.begin(),
            [&palette](uint8_t idx) { return 0xFF000000U | palette[idx]; }
        );
    }

    void update_title(SDL_Window* window) const {
        std::string title = "MOJO-8 SDL3 Sandbox — ";
        title += active_preset.name;
        title += " (" + std::to_string(width) + "x" + std::to_string(height) + ")";
        title += muted ? " [MUTED]" : " [AUDIO ON]";
        if (!notice.empty()) {
            title += " [" + notice + "]";
        }
        title += " | [1] Console-8  [2] Handheld-8  [3] Master-8  [M] Mute  [F5] Save  [F8] Load";
        SDL_SetWindowTitle(window, title.c_str());
    }
};

}  // namespace

int main() {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer(
            "MOJO-8 SDL3 Sandbox",
            256 * 3,
            240 * 3,
            SDL_WINDOW_RESIZABLE,
            &window,
            &renderer
        )) {
        std::fprintf(stderr, "SDL_CreateWindowAndRenderer failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_SetRenderVSync(renderer, 1);

    SandboxHost host;
    if (!host.load_preset(window, renderer, PresetId::Console8)) {
        host.release_media();
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    bool running = true;
    int exit_code = 0;
    /* A failed switch leaves the host without usable media, so it ends the program. */
    const auto switch_preset = [&](PresetId preset_id) {
        if (!host.load_preset(window, renderer, preset_id)) {
            running = false;
            exit_code = 1;
        }
    };

    while (running) {
        SDL_Event event;
        while (running && SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) {
                running = false;
            } else if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                switch (event.key.key) {
                case SDLK_ESCAPE:
                    running = false;
                    break;
                case SDLK_1:
                    switch_preset(PresetId::Console8);
                    break;
                case SDLK_2:
                    switch_preset(PresetId::Handheld8);
                    break;
                case SDLK_3:
                    switch_preset(PresetId::Master8);
                    break;
                case SDLK_M:
                    host.muted = !host.muted;
                    mojo8_audio_set_muted(host.ctx.get(), host.muted);
                    host.update_title(window);
                    break;
                case SDLK_F5:
                    host.save_state(window);
                    break;
                case SDLK_F8:
                    host.load_state(window);
                    break;
                default:
                    break;
                }
            }
        }

        if (!running) {
            break;
        }

        host.expire_notice(window);

        mojo8_step_frame(host.ctx.get());
        host.scene.update(host.ctx.get());

        /* MOJO-8 renders palette indices; the host turns them into RGB. */
        mojo8_video_render(host.ctx.get(), host.index_buffer.data(), host.width);
        host.convert_indices();
        const size_t pitch = static_cast<size_t>(host.width) * sizeof(uint32_t);
        SDL_UpdateTexture(host.texture, nullptr, host.framebuffer.data(), static_cast<int>(pitch));

        if (!host.pump_audio()) {
            exit_code = 1;
            break;
        }

        SDL_SetRenderDrawColor(renderer, 12, 12, 16, 255);
        SDL_RenderClear(renderer);
        SDL_RenderTexture(renderer, host.texture, nullptr, nullptr);
        SDL_RenderPresent(renderer);
    }

    host.release_media();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return exit_code;
}
