#include "presets.hpp"

#include "mojo8/mojo8.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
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

struct SandboxHost {
    Mojo8Ptr ctx;
    SDL_Texture* texture = nullptr;
    SDL_AudioStream* audio_stream = nullptr;
    std::vector<uint8_t> index_buffer;   /* Palette indices (core output, then demo). */
    std::vector<uint32_t> framebuffer;   /* XRGB8888 pixels converted by the host. */
    uint16_t width = 0;
    uint16_t height = 0;
    SandboxPreset active_preset{};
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

        SandboxPreset preset = sandbox::make_preset(preset_id);

        mojo8_context_t* raw_ctx = nullptr;
        if (mojo8_create(&preset.config, &raw_ctx) != MOJO8_OK) {
            std::fprintf(stderr, "Failed to create mojo8 context for %s\n", preset.name);
            return false;
        }
        ctx.reset(raw_ctx);
        active_preset = std::move(preset);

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
        SDL_ResumeAudioStreamDevice(audio_stream);

        update_title(window);
        return true;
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
        title += " | [1] Console-8  [2] Handheld-8  [3] Master-8  [M] Mute";
        SDL_SetWindowTitle(window, title.c_str());
    }
};

void update_demo_chiptune(mojo8_context_t* ctx) {
    /* Simple C-major 8-bit arpeggio demonstrating duty-cycle pulse synthesis. */
    static constexpr std::array<uint32_t, 8> k_lead_hz = {
        262U, 330U, 392U, 523U, 392U, 330U, 294U, 392U
    };
    static constexpr std::array<uint32_t, 4> k_bass_hz = {
        131U, 131U, 147U, 196U
    };

    const uint64_t frame = mojo8_get_frame_count(ctx);
    const size_t step = static_cast<size_t>((frame / 10U) % k_lead_hz.size());
    const size_t bass_step = static_cast<size_t>((frame / 20U) % k_bass_hz.size());

    const mojo8_config_t* config = mojo8_get_config(ctx);
    if (config->audio.pulse_channels >= 1U) {
        mojo8_audio_set_pulse(ctx, 0U, k_lead_hz[step], MOJO8_DUTY_25, 6U);
    }
    if (config->audio.pulse_channels >= 2U) {
        mojo8_audio_set_pulse(ctx, 1U, k_bass_hz[bass_step], MOJO8_DUTY_50, 4U);
    }
}

/*
 * Sandbox-only test picture that visualizes a preset's video constraints.
 * Every returned index is reduced modulo `palette_size`, so it is valid for any size in [1, 256].
 */
uint8_t demo_pixel_index(
    const mojo8_video_config_t& v,
    uint64_t frame_count,
    uint32_t x,
    uint32_t y
) {
    const uint32_t pal_size = v.palette_size;
    const uint32_t width = v.width;
    const uint32_t tile_w = v.tile_width;
    const uint32_t tile_h = v.tile_height;
    const auto wrap = [pal_size](uint32_t index) {
        return static_cast<uint8_t>(index % pal_size);
    };

    /* Top band: palette swatch preview, 16 colors per row */
    const uint32_t swatch_h = tile_h * 4U;
    if (y < swatch_h) {
        if (pal_size <= 4U) {
            return wrap((x * pal_size) / width);
        }
        const uint32_t rows = (pal_size + 15U) / 16U;
        const uint32_t col = (x * 16U) / width;
        const uint32_t row = (y * rows) / swatch_h;
        return wrap((row * 16U) + col);
    }

    /* Simulated row of hardware-limited sprites (max_sprites_per_scanline) */
    const uint32_t sprite_band_y = v.height / 2U;
    if (y >= sprite_band_y && y < sprite_band_y + tile_h) {
        const uint32_t dy = y - sprite_band_y;
        const uint32_t base_x = static_cast<uint32_t>((frame_count * 2U) % width);
        for (uint32_t s = 0; s < v.max_sprites_per_scanline; ++s) {
            const uint32_t obj_x = (base_x + (s * tile_w * 2U)) % width;
            const uint32_t dx = (x + width - obj_x) % width;
            if (dx < tile_w) {
                const bool border =
                    dx == 0U || dy == 0U || dx == tile_w - 1U || dy == tile_h - 1U;
                if (pal_size <= 4U) {
                    return wrap(border ? 0U : 3U);
                }
                return wrap(border ? 0x20U : 0x16U + ((s % 6U) * 2U));
            }
        }
    }

    /* Background: scrolling tile grid & attribute-cell checkerboard */
    const uint32_t scroll = static_cast<uint32_t>(frame_count % width);
    const uint32_t sx = (x + scroll) % width;
    const uint32_t attr_x = sx / v.attribute_cell_width;
    const uint32_t attr_y = y / v.attribute_cell_height;
    const uint32_t attr_sum = attr_x + attr_y;
    const bool tile_edge = (sx % tile_w) == 0U || (y % tile_h) == 0U;

    if (pal_size <= 4U) {
        return wrap(tile_edge ? 1U : (((attr_sum & 1U) != 0U) ? 2U : 3U));
    }
    if (tile_edge) {
        return wrap(0x0FU);
    }

    static constexpr std::array<uint32_t, 4> k_attr_colors = {0x01U, 0x11U, 0x02U, 0x0CU};
    uint32_t color = k_attr_colors[attr_sum & 3U];
    if ((((sx / tile_w) + (y / tile_h)) & 1U) != 0U) {
        color += 0x10U;
    }
    return wrap(color);
}

/* Fills a tightly packed `width * height` index buffer with the demo pattern. */
void render_demo_pattern(const mojo8_context_t* ctx, std::vector<uint8_t>& indices) {
    const mojo8_video_config_t& video = mojo8_get_config(ctx)->video;
    const uint64_t frame_count = mojo8_get_frame_count(ctx);
    for (uint32_t y = 0; y < video.height; ++y) {
        for (uint32_t x = 0; x < video.width; ++x) {
            indices[static_cast<size_t>(y) * video.width + x] =
                demo_pixel_index(video, frame_count, x, y);
        }
    }
}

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

    std::vector<int16_t> audio_buf;
    bool running = true;

    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) {
                running = false;
            } else if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                switch (event.key.key) {
                case SDLK_ESCAPE:
                    running = false;
                    break;
                case SDLK_1:
                    host.load_preset(window, renderer, PresetId::Console8);
                    break;
                case SDLK_2:
                    host.load_preset(window, renderer, PresetId::Handheld8);
                    break;
                case SDLK_3:
                    host.load_preset(window, renderer, PresetId::Master8);
                    break;
                case SDLK_M:
                    host.muted = !host.muted;
                    mojo8_audio_set_muted(host.ctx.get(), host.muted);
                    host.update_title(window);
                    break;
                default:
                    break;
                }
            }
        }

        mojo8_step_frame(host.ctx.get());
        update_demo_chiptune(host.ctx.get());

        /* MOJO-8 renders palette indices; the host turns them into RGB. */
        mojo8_video_render(host.ctx.get(), host.index_buffer.data(), host.width);
        /* The core output is still blank, so draw the sandbox's demo pattern over it. */
        render_demo_pattern(host.ctx.get(), host.index_buffer);
        host.convert_indices();
        const size_t pitch = static_cast<size_t>(host.width) * sizeof(uint32_t);
        SDL_UpdateTexture(host.texture, nullptr, host.framebuffer.data(), static_cast<int>(pitch));

        /* Keep ~3 frames of PCM audio queued in the SDL3 audio stream. */
        const mojo8_audio_config_t& audio = host.active_preset.config.audio;
        const size_t frames_per_tick =
            static_cast<size_t>(audio.sample_rate) *
            static_cast<size_t>(host.active_preset.target_fps_den) /
            static_cast<size_t>(host.active_preset.target_fps_num);
        const size_t channels = static_cast<size_t>(audio.output_channels);
        const int target_bytes =
            static_cast<int>(frames_per_tick * channels * sizeof(int16_t) * 3U);

        if (SDL_GetAudioStreamQueued(host.audio_stream) < target_bytes) {
            audio_buf.resize(frames_per_tick * channels);
            if (mojo8_audio_render(host.ctx.get(), audio_buf.data(), frames_per_tick) == MOJO8_OK) {
                SDL_PutAudioStreamData(
                    host.audio_stream,
                    audio_buf.data(),
                    static_cast<int>(audio_buf.size() * sizeof(int16_t))
                );
            }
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
    return 0;
}
