/* Minimal libretro frontend. Exercise the public ABI without linking against the core. */
#define RETRO_IMPORT_SYMBOLS
#include "libretro.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
typedef HMODULE library_t;
typedef FARPROC symbol_t;
#else
#include <dlfcn.h>
typedef void* library_t;
typedef void* symbol_t;
#endif

#define CHECK(expr)                                                                                \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #expr);                       \
            exit(EXIT_FAILURE);                                                                    \
        }                                                                                          \
    } while (0)

static struct {
    unsigned(RETRO_CALLCONV* api_version)(void);
    void(RETRO_CALLCONV* get_system_info)(struct retro_system_info*);
    void(RETRO_CALLCONV* get_system_av_info)(struct retro_system_av_info*);
    void(RETRO_CALLCONV* set_environment)(retro_environment_t);
    void(RETRO_CALLCONV* set_video_refresh)(retro_video_refresh_t);
    void(RETRO_CALLCONV* set_audio_sample)(retro_audio_sample_t);
    void(RETRO_CALLCONV* set_audio_sample_batch)(retro_audio_sample_batch_t);
    void(RETRO_CALLCONV* set_input_poll)(retro_input_poll_t);
    void(RETRO_CALLCONV* set_input_state)(retro_input_state_t);
    void(RETRO_CALLCONV* init)(void);
    void(RETRO_CALLCONV* deinit)(void);
    void(RETRO_CALLCONV* set_controller_port_device)(unsigned, unsigned);
    bool(RETRO_CALLCONV* load_game)(const struct retro_game_info*);
    void(RETRO_CALLCONV* unload_game)(void);
    unsigned(RETRO_CALLCONV* get_region)(void);
    void(RETRO_CALLCONV* reset)(void);
    void(RETRO_CALLCONV* run)(void);
    size_t(RETRO_CALLCONV* serialize_size)(void);
    bool(RETRO_CALLCONV* serialize)(void*, size_t);
    bool(RETRO_CALLCONV* unserialize)(const void*, size_t);
} core;

static symbol_t lookup(library_t library, const char* name) {
#ifdef _WIN32
    symbol_t symbol = GetProcAddress(library, name);
#else
    symbol_t symbol = dlsym(library, name);
#endif
    if (!symbol) {
        fprintf(stderr, "Missing libretro entry point: %s\n", name);
        exit(EXIT_FAILURE);
    }
    return symbol;
}

static library_t open_core(const char* path) {
#ifdef _WIN32
    library_t library = LoadLibraryA(path);
    if (!library) {
        fprintf(stderr, "LoadLibraryA(%s) failed: %lu\n", path, GetLastError());
        exit(EXIT_FAILURE);
    }
#else
    library_t library = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!library) {
        fprintf(stderr, "dlopen(%s) failed: %s\n", path, dlerror());
        exit(EXIT_FAILURE);
    }
#endif

    /* Copy the pointer representation without a non-ISO object-to-function pointer cast. */
#define LOAD(name)                                                                                 \
    do {                                                                                           \
        symbol_t symbol = lookup(library, "retro_" #name);                                         \
        _Static_assert(sizeof(core.name) == sizeof(symbol), "incompatible pointer sizes");         \
        memcpy(&core.name, &symbol, sizeof(symbol));                                               \
    } while (0)
    LOAD(api_version);
    LOAD(get_system_info);
    LOAD(get_system_av_info);
    LOAD(set_environment);
    LOAD(set_video_refresh);
    LOAD(set_audio_sample);
    LOAD(set_audio_sample_batch);
    LOAD(set_input_poll);
    LOAD(set_input_state);
    LOAD(init);
    LOAD(deinit);
    LOAD(set_controller_port_device);
    LOAD(load_game);
    LOAD(unload_game);
    LOAD(get_region);
    LOAD(reset);
    LOAD(run);
    LOAD(serialize_size);
    LOAD(serialize);
    LOAD(unserialize);
#undef LOAD

    /* Required API v1 entry points that this demo doesn't use. */
    lookup(library, "retro_load_game_special");
    lookup(library, "retro_cheat_reset");
    lookup(library, "retro_cheat_set");
    lookup(library, "retro_get_memory_data");
    lookup(library, "retro_get_memory_size");
    return library;
}

enum preset { CONSOLE, HANDHELD, MASTER };
static const struct {
    unsigned width, height;
    const char* name;
} presets[] = {{256, 240, "Console-8"}, {160, 144, "Handheld-8"}, {256, 192, "Master-8"}};

enum { AUDIO_FRAMES = 735, NO_BUTTON = RETRO_DEVICE_ID_JOYPAD_R3 + 1 };
/* M8LR v1 stores the CRC after the header and song, as the first four bytes of the body. */
enum { CRC_OFFSET = 20 + 26, STATE_PREFIX = CRC_OFFSET + 4 };
typedef struct {
    uint8_t video[256 * 240 * sizeof(uint32_t)];
    int16_t pcm[AUDIO_FRAMES * 2];
} frame_t;

/* libretro callbacks have no user data. */
static struct {
    bool registering, no_game, variables, descriptors;
    unsigned environment_calls;
    bool loading;
    enum retro_pixel_format accept;
    unsigned format_attempts;
    const char* option;
    bool updated;
    size_t state_size;

    bool running, polled, video_sent, geometry_sent;
    enum preset expected;
    unsigned button;
    size_t audio_frames;
    frame_t frame;
} host;

static void check_geometry(const struct retro_game_geometry* geometry, enum preset preset) {
    CHECK(geometry->base_width == presets[preset].width);
    CHECK(geometry->base_height == presets[preset].height);
    CHECK(geometry->max_width == 256 && geometry->max_height == 240);
    CHECK(geometry->aspect_ratio == (float)geometry->base_width / (float)geometry->base_height);
}

static void check_descriptors(const struct retro_input_descriptor* descriptors) {
    unsigned mask = 0;
    for (size_t i = 0; i < 4; ++i) {
        const struct retro_input_descriptor* d = &descriptors[i];
        CHECK(d->description && *d->description);
        CHECK(d->port == 0 && d->device == RETRO_DEVICE_JOYPAD && d->index == 0);
        CHECK(d->id <= RETRO_DEVICE_ID_JOYPAD_R3);
        mask |= 1U << d->id;
    }
    CHECK(descriptors[4].description == NULL);
    CHECK(mask == ((1U << RETRO_DEVICE_ID_JOYPAD_L) | (1U << RETRO_DEVICE_ID_JOYPAD_R) |
                   (1U << RETRO_DEVICE_ID_JOYPAD_SELECT) | (1U << RETRO_DEVICE_ID_JOYPAD_START)));
}

static bool RETRO_CALLCONV environment(unsigned cmd, void* data) {
    ++host.environment_calls;
    switch (cmd) {
    case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME:
        CHECK(host.registering && data && *(const bool*)data);
        host.no_game = true;
        return true;
    case RETRO_ENVIRONMENT_SET_VARIABLES: {
        const struct retro_variable* vars = data;
        CHECK(vars && vars[0].key && strcmp(vars[0].key, "mojo8_preset") == 0);
        CHECK(vars[0].value && strstr(vars[0].value, "; Console-8|Handheld-8|Master-8"));
        CHECK(!vars[1].key && !vars[1].value);
        host.variables = true;
        return true;
    }
    case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
        CHECK(data);
        check_descriptors(data);
        host.descriptors = true;
        return true;
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
        CHECK(host.loading && data && host.format_attempts < 2);
        const enum retro_pixel_format format = *(const enum retro_pixel_format*)data;
        CHECK(format == (host.format_attempts == 0 ? RETRO_PIXEL_FORMAT_XRGB8888
                                                   : RETRO_PIXEL_FORMAT_RGB565));
        ++host.format_attempts;
        return format == host.accept;
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
        CHECK(host.running && data);
        *(bool*)data = host.updated;
        return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        struct retro_variable* var = data;
        CHECK(var && var->key && strcmp(var->key, "mojo8_preset") == 0);
        var->value = host.option;
        host.updated = false;
        return true;
    }
    case RETRO_ENVIRONMENT_SET_GEOMETRY:
        CHECK(host.running && !host.video_sent && !host.geometry_sent && data);
        check_geometry(data, host.expected);
        host.geometry_sent = true;
        return true;
    default:
        return false;
    }
}

static void RETRO_CALLCONV poll_input(void) {
    CHECK(host.running);
    host.polled = true;
}

static int16_t RETRO_CALLCONV input_state(unsigned port, unsigned device, unsigned index,
                                          unsigned id) {
    CHECK(host.running && host.polled);
    CHECK(port == 0 && device == RETRO_DEVICE_JOYPAD && index == 0);
    return id == host.button ? 1 : 0;
}

static void RETRO_CALLCONV video(const void* data, unsigned width, unsigned height, size_t pitch) {
    const size_t pixel = host.accept == RETRO_PIXEL_FORMAT_RGB565 ? 2U : 4U;
    CHECK(host.running && !host.video_sent && data);
    CHECK(width == presets[host.expected].width && height == presets[host.expected].height);
    CHECK(pitch == width * pixel && pitch * height <= sizeof(host.frame.video));
    /* A solid color (including opaque black) would compare equal shifted by one pixel. */
    CHECK(memcmp(data, (const uint8_t*)data + pixel, pitch * height - pixel) != 0);
    memcpy(host.frame.video, data, pitch * height);
    host.video_sent = true;
}

static void RETRO_CALLCONV audio_sample(int16_t left, int16_t right) {
    (void)left;
    (void)right;
    CHECK(0 && "expected batch audio");
}

static size_t RETRO_CALLCONV audio_batch(const int16_t* data, size_t frames) {
    CHECK(host.running && data && frames == AUDIO_FRAMES && host.audio_frames == 0);
    memcpy(host.frame.pcm, data, sizeof(host.frame.pcm));
    host.audio_frames = frames;
    return frames;
}

static void check_av(enum preset preset) {
    struct retro_system_av_info av = {0};
    core.get_system_av_info(&av);
    check_geometry(&av.geometry, preset);
    CHECK(av.timing.fps == 60.0 && av.timing.sample_rate == 44100.0);
    CHECK(core.serialize_size() == host.state_size);
}

static void step(unsigned button, enum preset preset, bool geometry_change, bool muted) {
    static const int16_t silence[AUDIO_FRAMES * 2] = {0};
    host.button = button;
    host.expected = preset;
    host.polled = host.video_sent = host.geometry_sent = false;
    host.audio_frames = 0;
    host.running = true;
    core.run();
    host.running = false;
    CHECK(host.polled && host.video_sent && host.audio_frames == AUDIO_FRAMES);
    CHECK(host.geometry_sent == geometry_change);
    CHECK((memcmp(host.frame.pcm, silence, sizeof(silence)) == 0) == muted);
    check_av(preset);
}

static void start_session(enum retro_pixel_format format, enum preset initial) {
    host.no_game = host.variables = host.descriptors = false;
    host.registering = true;
    core.set_environment(environment);
    host.registering = false;
    CHECK(host.no_game && host.variables && host.descriptors);
    core.set_video_refresh(video);
    core.set_audio_sample(audio_sample);
    core.set_audio_sample_batch(audio_batch);
    core.set_input_poll(poll_input);
    core.set_input_state(input_state);
    core.init();

    host.accept = format;
    host.format_attempts = 0;
    host.option = presets[initial].name;
    host.updated = false;
    host.loading = true;
    const bool loaded = core.load_game(NULL);
    host.loading = false;
    CHECK(host.format_attempts == (format == RETRO_PIXEL_FORMAT_XRGB8888 ? 1U : 2U));
    if (format == RETRO_PIXEL_FORMAT_UNKNOWN) {
        CHECK(!loaded && core.serialize_size() == 0);
        return;
    }
    CHECK(loaded && core.get_region() == RETRO_REGION_NTSC);
    core.set_controller_port_device(0, RETRO_DEVICE_JOYPAD);
    host.state_size = core.serialize_size();
    CHECK(host.state_size > STATE_PREFIX);
    check_av(initial);
}

static void test_controls(void) {
    const unsigned buttons[] = {RETRO_DEVICE_ID_JOYPAD_R, RETRO_DEVICE_ID_JOYPAD_SELECT,
                                RETRO_DEVICE_ID_JOYPAD_L};
    const enum preset destinations[] = {HANDHELD, MASTER, HANDHELD};
    for (size_t i = 0; i < sizeof(buttons) / sizeof(buttons[0]); ++i) {
        step(buttons[i], destinations[i], true, false);
        step(buttons[i], destinations[i], false, false);
        step(NO_BUTTON, destinations[i], false, false);
    }
    host.option = presets[MASTER].name;
    host.updated = true;
    step(NO_BUTTON, MASTER, true, false);
    CHECK(!host.updated);
    step(NO_BUTTON, MASTER, false, false);
    step(RETRO_DEVICE_ID_JOYPAD_R, CONSOLE, true, false);
    step(NO_BUTTON, CONSOLE, false, false);
}

static uint8_t* save_state(void) {
    uint8_t* state = malloc(host.state_size);
    CHECK(state && core.serialize(state, host.state_size));
    return state;
}

static void check_rejected(const void* data, size_t size, const uint8_t* before) {
    CHECK(!core.unserialize(data, size));
    uint8_t* after = save_state();
    CHECK(memcmp(before, after, host.state_size) == 0);
    free(after);
}

/* Keep malformed-field tests reaching the parser after the wrapper checksum check. */
static void write_wrapper_crc(uint8_t* state) {
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < CRC_OFFSET; ++i) {
        crc ^= state[i];
        for (unsigned bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ ((crc & 1U) ? 0xEDB88320U : 0U);
        }
    }
    for (unsigned i = 0; i < 4; ++i) {
        state[CRC_OFFSET + i] = (uint8_t)(~crc >> (8 * i));
    }
}

static void test_invalid_states(const uint8_t* saved) {
    const size_t size = host.state_size;
    uint64_t body_size = 0;
    for (unsigned i = 0; i < 8; ++i) {
        body_size |= (uint64_t)saved[12 + i] << (8 * i);
    }
    CHECK(body_size > 4 && body_size <= size - CRC_OFFSET);
    const size_t end = CRC_OFFSET + (size_t)body_size;
    for (size_t i = end; i < size; ++i) {
        CHECK(saved[i] == 0);
    }
    uint8_t* before = save_state();
    CHECK(memcmp(before, saved, size) != 0);
    uint8_t* bad = malloc(size);
    CHECK(bad && !core.serialize(bad, size - 1));
    CHECK(!core.serialize(NULL, size));
    check_rejected(NULL, size, before);
    check_rejected(saved, STATE_PREFIX - 1, before);
    check_rejected(saved, end - 1, before);

    if (saved[8] == HANDHELD || saved[8] == MASTER) {
        CHECK(end < size);
        check_rejected(saved, size - 1, before); /* Only the last padding byte is missing. */
        memcpy(bad, saved, size);
        bad[size - 1] ^= 1U;
        check_rejected(bad, size, before);
    }

    memcpy(bad, saved, size);
    write_wrapper_crc(bad);
    CHECK(memcmp(bad, saved, STATE_PREFIX) == 0);
    bad[20] ^= 1U; /* An otherwise valid song tick (13 becomes 12 on Console-8). */
    check_rejected(bad, size, before);
    memcpy(bad, saved, size);
    bad[CRC_OFFSET] ^= 1U;
    check_rejected(bad, size, before);
    memcpy(bad, saved, size);
    bad[end - 1] ^= 1U; /* Embedded MOJO-8 payload, covered by its own CRC. */
    check_rejected(bad, size, before);

    const size_t fields[] = {
        0,  /* magic */
        4,  /* wrapper version */
        8,  /* invalid preset */
        9,  /* reserved byte */
        12, /* incorrect body size */
        24, /* invalid melody note */
        45, /* invalid noise playing flag */
    };
    for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i) {
        memcpy(bad, saved, size);
        bad[fields[i]] ^= 0x80U;
        write_wrapper_crc(bad);
        check_rejected(bad, size, before);
    }
    free(bad);
    free(before);
}

static void test_rewind(void) {
    /* Start mid-step, then cross multiple sequencer events in the reference run. */
    enum { WARMUP = 13, FRAMES = 10 };
    static frame_t reference[FRAMES];
    core.reset();
    for (unsigned i = 0; i < WARMUP; ++i) {
        step(NO_BUTTON, CONSOLE, false, false);
    }
    uint8_t* saved = save_state();
    CHECK(memcmp(saved, "M8LR", 4) == 0 && saved[8] == CONSOLE);
    CHECK(saved[20] == WARMUP && !saved[21] && !saved[22] && !saved[23]);
    for (unsigned i = 0; i < FRAMES; ++i) {
        step(NO_BUTTON, CONSOLE, false, false);
        reference[i] = host.frame;
    }

    /* Exercise rejection both on the active context and from a different preset. */
    test_invalid_states(saved);
    const enum preset away[] = {HANDHELD, MASTER};
    for (size_t i = 0; i < sizeof(away) / sizeof(away[0]); ++i) {
        const unsigned button =
            away[i] == HANDHELD ? RETRO_DEVICE_ID_JOYPAD_R : RETRO_DEVICE_ID_JOYPAD_L;
        step(button, away[i], true, false);
        uint8_t* other = save_state();
        CHECK(other[8] == away[i]);
        test_invalid_states(saved);
        step(button, away[i], false, false); /* Failed loads must preserve the held button. */
        test_invalid_states(other);
        CHECK(core.unserialize(other, host.state_size)); /* Intact padded states must still load. */
        free(other);
        step(NO_BUTTON, away[i], false, false);
        CHECK(core.unserialize(saved, host.state_size));
        for (unsigned j = 0; j < FRAMES; ++j) {
            step(NO_BUTTON, CONSOLE, j == 0, false);
            CHECK(memcmp(host.frame.video, reference[j].video, sizeof(host.frame.video)) == 0);
            CHECK(memcmp(host.frame.pcm, reference[j].pcm, sizeof(host.frame.pcm)) == 0);
        }
    }

    step(RETRO_DEVICE_ID_JOYPAD_START, CONSOLE, false, true);
    step(RETRO_DEVICE_ID_JOYPAD_START, CONSOLE, false, true);
    step(NO_BUTTON, CONSOLE, false, true);
    core.reset();
    step(NO_BUTTON, CONSOLE, false, true);
    step(RETRO_DEVICE_ID_JOYPAD_R, HANDHELD, true, true);
    CHECK(core.unserialize(saved, host.state_size));
    step(NO_BUTTON, CONSOLE, true, true);
    CHECK(memcmp(host.frame.video, reference[0].video, sizeof(host.frame.video)) == 0);
    step(RETRO_DEVICE_ID_JOYPAD_START, CONSOLE, false, false);
    step(NO_BUTTON, CONSOLE, false, false);
    free(saved);
}

static void test_reinit_without_callbacks(void) {
    /* Loading forces pixel format negotiation, so a retained environment callback is observable. */
    const unsigned calls = host.environment_calls;
    core.init();
    CHECK(!core.load_game(NULL));
    CHECK(core.serialize_size() == 0);
    core.deinit();
    CHECK(host.environment_calls == calls);
}

int main(int argc, char** argv) {
    CHECK(argc == 2);
    library_t library = open_core(argv[1]);
    static struct retro_system_info info;
    CHECK(core.api_version() == 1);
    core.get_system_info(&info);
    CHECK(info.library_name && *info.library_name);
    CHECK(info.library_version && *info.library_version);

    start_session(RETRO_PIXEL_FORMAT_XRGB8888, CONSOLE);
    step(NO_BUTTON, CONSOLE, false, false);
    test_controls();
    test_rewind();
    core.unload_game();
    CHECK(core.serialize_size() == 0);
    core.deinit();
    test_reinit_without_callbacks();

    start_session(RETRO_PIXEL_FORMAT_UNKNOWN, CONSOLE);
    core.deinit();

    start_session(RETRO_PIXEL_FORMAT_RGB565, HANDHELD);
    step(NO_BUTTON, HANDHELD, false, false);
    core.unload_game();
    core.deinit();

#ifdef _WIN32
    CHECK(FreeLibrary(library));
#else
    CHECK(dlclose(library) == 0);
#endif
    return EXIT_SUCCESS;
}
