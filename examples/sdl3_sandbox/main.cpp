#include "mojo8/mojo8.h"

#include <SDL3/SDL.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace {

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
    std::vector<uint32_t> framebuffer;
    uint16_t width = 0;
    uint16_t height = 0;
    mojo8_preset_t active_preset = MOJO8_PRESET_FES_NES;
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

    bool load_preset(SDL_Window* window, SDL_Renderer* renderer, mojo8_preset_t preset) {
        release_media();

        mojo8_config_t cfg{};
        if (mojo8_config_init_default(&cfg, preset) != MOJO8_OK) {
            std::fprintf(stderr, "Failed to initialize mojo8 preset %d\n", static_cast<int>(preset));
            return false;
        }

        mojo8_context_t* raw_ctx = nullptr;
        if (mojo8_create(&cfg, &raw_ctx) != MOJO8_OK) {
            std::fprintf(stderr, "Failed to create mojo8 context\n");
            return false;
        }
        ctx.reset(raw_ctx);
        active_preset = preset;

        mojo8_video_set_demo_pattern(ctx.get(), true);
        mojo8_audio_set_muted(ctx.get(), muted);

        mojo8_video_get_size(ctx.get(), &width, &height);
        framebuffer.assign(static_cast<size_t>(width) * static_cast<size_t>(height), 0U);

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

        const mojo8_profile_t* profile = mojo8_get_profile(ctx.get());
        SDL_AudioSpec spec{};
        spec.format = SDL_AUDIO_S16;
        spec.channels = static_cast<int>(profile->audio.output_channels);
        spec.freq = static_cast<int>(profile->audio.sample_rate);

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

    void update_title(SDL_Window* window) const {
        const mojo8_profile_t* profile = mojo8_get_profile(ctx.get());
        std::string title = "MOJO-8 SDL3 Sandbox — ";
        title += (profile != nullptr && profile->name != nullptr) ? profile->name : "Custom";
        title += " (" + std::to_string(width) + "x" + std::to_string(height) + ")";
        title += muted ? " [MUTED]" : " [AUDIO ON]";
        title += " | [1] FES-NES  [2] Handheld-8  [3] Master-8  [M] Mute";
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

    const mojo8_profile_t* profile = mojo8_get_profile(ctx);
    if (profile->audio.pulse_channels >= 1U) {
        mojo8_audio_set_pulse(ctx, 0U, k_lead_hz[step], MOJO8_DUTY_25, 6U);
    }
    if (profile->audio.pulse_channels >= 2U) {
        mojo8_audio_set_pulse(ctx, 1U, k_bass_hz[bass_step], MOJO8_DUTY_50, 4U);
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
    if (!host.load_preset(window, renderer, MOJO8_PRESET_FES_NES)) {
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
                    host.load_preset(window, renderer, MOJO8_PRESET_FES_NES);
                    break;
                case SDLK_2:
                    host.load_preset(window, renderer, MOJO8_PRESET_HANDHELD_8);
                    break;
                case SDLK_3:
                    host.load_preset(window, renderer, MOJO8_PRESET_MASTER_8);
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

        /* Render hardware-constrained framebuffer into host buffer. */
        const size_t stride = static_cast<size_t>(host.width) * sizeof(uint32_t);
        mojo8_video_render(
            host.ctx.get(),
            host.framebuffer.data(),
            stride,
            MOJO8_PIXEL_FORMAT_XRGB8888
        );
        SDL_UpdateTexture(host.texture, nullptr, host.framebuffer.data(), static_cast<int>(stride));

        /* Keep ~3 frames of PCM audio queued in the SDL3 audio stream. */
        const mojo8_profile_t* profile = mojo8_get_profile(host.ctx.get());
        const size_t frames_per_tick =
            static_cast<size_t>(profile->audio.sample_rate) /
            static_cast<size_t>(profile->video.target_fps_num);
        const size_t channels = static_cast<size_t>(profile->audio.output_channels);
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
