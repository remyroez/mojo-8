#include "demo_audio.hpp"
#include "demo_scene.hpp"
#include "presets.hpp"

#include "mojo8/mojo8.h"

#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#endif

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#ifdef __EMSCRIPTEN__
/* Hooks into the page (web/shell.html). Each one does nothing if the page does not define it. */

EM_JS_DEPS(mojo8_sandbox, "$UTF8ToString");

/* Tells the page to refresh its controls. `notice` is the short message to show, or "". */
EM_JS(void, mojo8_js_sync_ui, (const char* notice), {
    if (typeof window.mojo8SyncUI === 'function') window.mojo8SyncUI(UTF8ToString(notice));
});

/* Tells the page that the app has ended and will not run again. */
EM_JS(void, mojo8_js_stopped, (int failed), {
    if (typeof window.mojo8Stopped === 'function') window.mojo8Stopped(failed !== 0);
});

/* Browsers keep Web Audio suspended until the user interacts with the page. */
EM_JS(void, mojo8_js_unlock_audio, (void), {
    const context = Module['SDL3'] && Module['SDL3'].audioContext;
    if (context && context.state !== 'running') context.resume().catch(() => {});
});
#endif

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
    PresetId active_preset_id = PresetId::Console8;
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
        active_preset_id = preset_id;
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

    /* Duration of one emulated video frame. */
    uint64_t step_ns() const {
        return (1000000000ULL * active_preset.target_fps_den) / active_preset.target_fps_num;
    }

    /* Advances the emulation by one video frame. The song advances in queue_audio() instead. */
    void step() {
        mojo8_step_frame(ctx.get());
        scene.update(ctx.get());
    }

    /* MOJO-8 renders palette indices; the host turns them into RGB and uploads them. */
    bool render_frame() {
        mojo8_video_render(ctx.get(), index_buffer.data(), width);
        convert_indices();
        const size_t pitch = static_cast<size_t>(width) * sizeof(uint32_t);
        if (!SDL_UpdateTexture(texture, nullptr, framebuffer.data(), static_cast<int>(pitch))) {
            std::fprintf(stderr, "SDL_UpdateTexture failed: %s\n", SDL_GetError());
            return false;
        }
        return true;
    }

    /*
     * Tops up the SDL audio queue. The song advances with the audio it renders, not with the
     * display. Each call renders at most a full queue (4 ticks, about 67 ms), so sound keeps up
     * with displays somewhat below 60 Hz but gaps if a video frame takes longer than the queue.
     * Returns false if audio can no longer be rendered or queued.
     */
    bool queue_audio() {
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

    void toggle_mute(SDL_Window* window) {
        muted = !muted;
        mojo8_audio_set_muted(ctx.get(), muted);
        update_title(window);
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

    /* Returns true if the context now holds the saved state, so the picture must be redrawn. */
    bool load_state(SDL_Window* window) {
        if (save_slot.state.empty()) {
            show_notice(window, "NO SAVED STATE");
            return false;
        }
        const mojo8_status_t status =
            mojo8_state_load(ctx.get(), save_slot.state.data(), save_slot.state.size());
        if (status != MOJO8_OK) {
            std::fprintf(stderr, "mojo8_state_load failed: %d\n", static_cast<int>(status));
            show_notice(window, "LOAD FAILED");
            return false;
        }
        music = save_slot.music;
        scene.update(ctx.get()); /* Refreshes the scroll position the scene keeps on the host. */
        /* Drop audio rendered before the load so that the restored song is heard at once. */
        if (!SDL_ClearAudioStream(audio_stream)) {
            /* The load itself succeeded; the old audio just plays to its end first. */
            std::fprintf(stderr, "Warning: SDL_ClearAudioStream failed: %s\n", SDL_GetError());
            show_notice(window, "STATE LOADED, AUDIO NOT CLEARED");
            return true;
        }
        show_notice(window, "STATE LOADED");
        return true;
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
#ifdef __EMSCRIPTEN__
        mojo8_js_sync_ui(notice.c_str());
#endif
    }
};

/* Everything the app owns. SDL passes it to every callback, so there is no global state. */
struct AppState {
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    SandboxHost host;
    uint64_t last_ticks_ns = 0; /* SDL_GetTicksNS() at the previous iteration. */
    uint64_t step_accum_ns = 0; /* Elapsed time not yet covered by emulated frames. */
    bool has_rendered_frame = false; /* The texture holds a picture of the active preset. */
#ifdef __EMSCRIPTEN__
    bool failed = false; /* A page button hit a fatal error; the next iteration ends the app. */
#endif

    /*
     * Discards elapsed time, so a slow preset switch is not followed by a burst of frames.
     * Starting half a step in keeps the small timing jitter of a 60 Hz display away from the step
     * boundary, where it would make refreshes alternate between zero and two steps.
     */
    void reset_timing() {
        step_accum_ns = host.step_ns() / 2U;
        last_ticks_ns = SDL_GetTicksNS();
    }

    bool render_frame() {
        has_rendered_frame = host.render_frame();
        return has_rendered_frame;
    }

    /*
     * Loads a preset and draws its first frame, so the texture is never presented empty.
     * A failure leaves the host without usable media, so the app must end.
     */
    bool switch_preset(PresetId preset_id) {
        has_rendered_frame = false;
        if (!host.load_preset(window, renderer, preset_id)) {
            return false;
        }
        host.step();
        if (!render_frame()) {
            return false;
        }
        reset_timing();
        return true;
    }

    /* Returns false on a fatal error. A state that does not load is not fatal. */
    bool load_state() {
        return !host.load_state(window) || render_frame();
    }
};

#ifdef __EMSCRIPTEN__
/* Page buttons call into the app from outside the SDL callbacks, so they need a global. */
static AppState* g_web_app = nullptr;

/*
 * Resumes audio after a user gesture. The device itself is never paused; what usually needs
 * resuming is the browser's audio context, and only a user gesture may do that.
 */
void web_unlock_audio(AppState& state) {
    SDL_AudioStream* stream = state.host.audio_stream;
    if (stream == nullptr) {
        return;
    }
    if (SDL_AudioStreamDevicePaused(stream) && !SDL_ResumeAudioStreamDevice(stream)) {
        std::fprintf(stderr, "Warning: SDL_ResumeAudioStreamDevice failed: %s\n", SDL_GetError());
    }
    mojo8_js_unlock_audio();
}
#endif

SDL_AppResult handle_key(AppState& state, SDL_Keycode key) {
    bool ok = true;
    switch (key) {
    case SDLK_ESCAPE:
#ifndef __EMSCRIPTEN__
        return SDL_APP_SUCCESS;
#else
        break; /* A page has nothing to return to, so Esc must not end the app. */
#endif
    case SDLK_1:
        ok = state.switch_preset(PresetId::Console8);
        break;
    case SDLK_2:
        ok = state.switch_preset(PresetId::Handheld8);
        break;
    case SDLK_3:
        ok = state.switch_preset(PresetId::Master8);
        break;
    case SDLK_M:
        state.host.toggle_mute(state.window);
        break;
    case SDLK_F5:
        state.host.save_state(state.window);
        break;
    case SDLK_F8:
        ok = state.load_state();
        break;
    default:
        break;
    }
    return ok ? SDL_APP_CONTINUE : SDL_APP_FAILURE;
}

}  // namespace

/* SDL calls SDL_AppQuit() even if this fails, so all cleanup happens there. */
SDL_AppResult SDL_AppInit(void** appstate, int /*argc*/, char* /*argv*/[]) {
    auto* state = new AppState;
    *appstate = state;

    SDL_SetAppMetadata(
        "MOJO-8 SDL3 Sandbox", mojo8_version_string(), "io.github.remyroez.mojo8.sandbox"
    );
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return SDL_APP_FAILURE;
    }
    if (!SDL_CreateWindowAndRenderer(
            "MOJO-8 SDL3 Sandbox",
            256 * 3,
            240 * 3,
            SDL_WINDOW_RESIZABLE,
            &state->window,
            &state->renderer
        )) {
        std::fprintf(stderr, "SDL_CreateWindowAndRenderer failed: %s\n", SDL_GetError());
        return SDL_APP_FAILURE;
    }
    SDL_SetRenderVSync(state->renderer, 1);

    if (!state->switch_preset(PresetId::Console8)) {
        return SDL_APP_FAILURE;
    }
#ifdef __EMSCRIPTEN__
    g_web_app = state;
    mojo8_js_sync_ui("");
#endif
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void* appstate, SDL_Event* event) {
    auto& state = *static_cast<AppState*>(appstate);
    if (event->type == SDL_EVENT_QUIT) {
        return SDL_APP_SUCCESS;
    }
    if (event->type == SDL_EVENT_KEY_DOWN && !event->key.repeat) {
        const SDL_AppResult result = handle_key(state, event->key.key);
#ifdef __EMSCRIPTEN__
        web_unlock_audio(state); /* After the key, because a preset switch reopens the device. */
#endif
        return result;
    }
    return SDL_APP_CONTINUE;
}

/*
 * Runs once per display refresh, whatever its rate. The emulation runs at the preset's own rate:
 * a refresh runs as many emulated frames as real time calls for, which may be none.
 */
SDL_AppResult SDL_AppIterate(void* appstate) {
    constexpr uint32_t k_max_steps = 4U;

    auto& state = *static_cast<AppState*>(appstate);
    SandboxHost& host = state.host;
#ifdef __EMSCRIPTEN__
    if (state.failed) {
        return SDL_APP_FAILURE;
    }
#endif

    host.expire_notice(state.window);

    const uint64_t step_ns = host.step_ns();
    const uint64_t now_ns = SDL_GetTicksNS();
    const uint64_t dt_ns = now_ns - state.last_ticks_ns;
    state.last_ticks_ns = now_ns;
    /* After a long pause (such as a background tab), carry on instead of catching up. */
    state.step_accum_ns += std::min(dt_ns, k_max_steps * step_ns);

    uint32_t steps = 0U;
    while (state.step_accum_ns >= step_ns && steps < k_max_steps) {
        host.step();
        state.step_accum_ns -= step_ns;
        ++steps;
    }
    if ((steps > 0U || !state.has_rendered_frame) && !state.render_frame()) {
        return SDL_APP_FAILURE;
    }

    if (!host.queue_audio()) {
        return SDL_APP_FAILURE;
    }

    SDL_SetRenderDrawColor(state.renderer, 12, 12, 16, 255);
    SDL_RenderClear(state.renderer);
    SDL_RenderTexture(state.renderer, host.texture, nullptr, nullptr);
    SDL_RenderPresent(state.renderer);
    return SDL_APP_CONTINUE;
}

/* SDL calls SDL_Quit() after this returns. */
void SDL_AppQuit(void* appstate, [[maybe_unused]] SDL_AppResult result) {
#ifdef __EMSCRIPTEN__
    g_web_app = nullptr;
    mojo8_js_stopped(result == SDL_APP_FAILURE ? 1 : 0);
#endif
    auto* state = static_cast<AppState*>(appstate);
    if (state == nullptr) {
        return;
    }
    state->host.release_media();
    SDL_DestroyRenderer(state->renderer);
    SDL_DestroyWindow(state->window);
    delete state;
}

#ifdef __EMSCRIPTEN__
/*
 * Functions for the page's buttons. JavaScript calls them as Module._mojo8_web_*() between SDL
 * callbacks, inside the click, which is what lets them unlock audio. All are safe to call before
 * the app has started and after it has ended.
 */
extern "C" {

EMSCRIPTEN_KEEPALIVE void mojo8_web_select_preset(int index) {
    if (g_web_app == nullptr || g_web_app->failed || index < 0 || index > 2) {
        return;
    }
    if (!g_web_app->switch_preset(static_cast<PresetId>(index))) {
        g_web_app->failed = true;
        return;
    }
    web_unlock_audio(*g_web_app);
}

EMSCRIPTEN_KEEPALIVE void mojo8_web_toggle_mute(void) {
    if (g_web_app == nullptr || g_web_app->failed) {
        return;
    }
    g_web_app->host.toggle_mute(g_web_app->window);
    web_unlock_audio(*g_web_app);
}

EMSCRIPTEN_KEEPALIVE void mojo8_web_save_state(void) {
    if (g_web_app == nullptr || g_web_app->failed) {
        return;
    }
    g_web_app->host.save_state(g_web_app->window);
    web_unlock_audio(*g_web_app);
}

EMSCRIPTEN_KEEPALIVE void mojo8_web_load_state(void) {
    if (g_web_app == nullptr || g_web_app->failed) {
        return;
    }
    if (!g_web_app->load_state()) {
        g_web_app->failed = true;
        return;
    }
    web_unlock_audio(*g_web_app);
}

EMSCRIPTEN_KEEPALIVE int mojo8_web_get_preset_index(void) {
    return g_web_app != nullptr ? static_cast<int>(g_web_app->host.active_preset_id) : 0;
}

EMSCRIPTEN_KEEPALIVE int mojo8_web_is_muted(void) {
    return g_web_app != nullptr && g_web_app->host.muted ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE int mojo8_web_has_saved_state(void) {
    return g_web_app != nullptr && !g_web_app->host.save_slot.state.empty() ? 1 : 0;
}

}  // extern "C"
#endif
