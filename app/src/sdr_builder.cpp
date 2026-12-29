// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "sdr_builder.hpp"
#include "aa_proto.hpp"
#include "car_config.hpp"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace nbt {

// The phone shows the make on its exit icon. An own vehicle id per make, so the phone keeps separate per-car settings. These
// strings identify the car to the phone: with others it would treat a known car as a new one.
SdrIdentity::SdrIdentity()
    : carModel("iDrive"), carYear("2018"), huModel("NBT Evo ID6"), swBuild("nbt-aad"), swVersion("1.9.122") {
    const CarMake make = nbt::carMake();
    carMake = huMake = carMakeName(make);
    vehicleId = make == MAKE_MINI ? "8d4f1b26-3e7a-4c95-a0b2-6c1e9f73d548"
              : make == MAKE_ROLLS_ROYCE ? "c27a9e14-6b3d-4f81-9d5c-2e8b7a40f619"
              : "3b9e7d52-1c4f-4a8e-b6d0-5f2a9c81e4b3";
}

bool parseBtAddress(const char* s, std::string* out) {
    if (out) out->clear();
    if (!s) return false;
    char hex[12];
    int n = 0;
    for (const char* p = s; *p; ++p) {
        char c = *p;
        if (c == ':' || c == '-' || c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        if (c >= 'a' && c <= 'f') c = (char)(c - 'a' + 'A');
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'))) return false;
        if (n >= 12) return false;
        hex[n++] = c;
    }
    if (n != 12) return false;
    if (out) {
        char buf[18];
        snprintf(buf, sizeof(buf), "%c%c:%c%c:%c%c:%c%c:%c%c:%c%c", hex[0], hex[1], hex[2], hex[3], hex[4], hex[5],
                 hex[6], hex[7], hex[8], hex[9], hex[10], hex[11]);
        *out = buf;
    }
    return true;
}

namespace {

// A small file whole, 0-terminated; false when unreadable or empty.
bool readText(const char* path, char* out, size_t n) {
    if (!out || n < 2) return false;
    out[0] = 0;
    FILE* f = fopen(path, "r");
    if (!f) return false;
    size_t k = fread(out, 1, n - 1, f);
    fclose(f);
    out[k] = 0;
    while (k && (out[k - 1] == 10 || out[k - 1] == 13 || out[k - 1] == 32 || out[k - 1] == 9)) out[--k] = 0;
    return k > 0;
}

std::string rooted(const char* root, const char* path) {
    if (root && *root) return std::string(root) + path;
    return std::string(path);
}

} // namespace

bool btAddrPathFromConfig(const char* cfg, char* out, size_t n) {
    if (out && n) out[0] = 0;
    if (!cfg || !out || n < 2) return false;
    for (const char* p = cfg; *p;) {
        const char* eol = strchr(p, '\n');
        const size_t len = eol ? (size_t)(eol - p) : strlen(p);
        for (size_t i = 0; i + 12 <= len; ++i) {
            if (memcmp(p + i, "BT_ADDR_FILE", 12) != 0) continue;
            const char* q = p + i + 12;
            const char* end = p + len;
            while (q < end && (*q == ' ' || *q == '\t' || *q == '=')) ++q;
            size_t k = 0;
            while (q < end && *q != ' ' && *q != '\t' && *q != '\r' && *q != ';' && k + 1 < n) out[k++] = *q++;
            out[k] = 0;
            if (k > 1 && out[0] == '/') return true;
            out[0] = 0;
            break;
        }
        if (!eol) break;
        p = eol + 1;
    }
    return false;
}

// The HU's own adapter address, from the file its Bluetooth stack keeps it in. pss_config.cfg first (it names the
// path, so another partition layout still works), then the fixed locations.
bool huBtAddress(std::string* addr, std::string* source, const char* root) {
    if (addr) addr->clear();
    if (source) source->clear();
    static const char* const kKnown[] = {
        "/var/opt/conn/bdaddr.txt",
        "/fs/sda1/opt/conn/bdaddr.txt",
        "/fs/sda0/opt/conn/bdaddr.txt",
        "/opt/conn/bdaddr.txt",
    };
    std::string tries[1 + sizeof(kKnown) / sizeof(kKnown[0])];
    int ntry = 0;
    char cfg[16384];
    if (readText(rooted(root, "/var/opt/conn/pss_config.cfg").c_str(), cfg, sizeof(cfg))) {
        char fromCfg[200];
        if (btAddrPathFromConfig(cfg, fromCfg, sizeof(fromCfg))) tries[ntry++] = rooted(root, fromCfg);
    }
    for (size_t i = 0; i < sizeof(kKnown) / sizeof(kKnown[0]); ++i) tries[ntry++] = rooted(root, kKnown[i]);

    for (int i = 0; i < ntry; ++i) {
        char text[64];
        if (!readText(tries[i].c_str(), text, sizeof(text))) continue;
        std::string a;
        if (!parseBtAddress(text, &a)) {
            printf("[SDR] %s ignored: '%s' is not a Bluetooth address (AA:BB:CC:DD:EE:FF)\n", tries[i].c_str(), text);
            continue;
        }
        if (addr) *addr = a;
        if (source) *source = tries[i];
        return true;
    }
    return false;
}

// The car's Bluetooth adapter address: NBT_BT_ADDR, else the one the head unit itself uses (huBtAddress). A value that is
// not an address is logged and dropped: advertising a typo as the car's adapter would send the phone after a device that
// does not exist.
void SdrIdentity::loadEnv() {
    std::string bt;
    const char* env = getenv("NBT_BT_ADDR");
    if (env && *env) {
        if (parseBtAddress(env, &bt)) {
            btAdapterAddress = bt;
        } else {
            printf("[SDR] NBT_BT_ADDR='%s' ignored: not a Bluetooth address (AA:BB:CC:DD:EE:FF)\n", env);
        }
    }
    if (btAdapterAddress.empty()) {
        std::string a, src;
        if (huBtAddress(&a, &src, 0)) {
            btAdapterAddress = a;
            printf("[SDR] car Bluetooth address from %s: %s\n", src.c_str(), a.c_str());
        }
    }
}

namespace {

// ---- the reference manifest -------------------------------------------------------------------------------------

template <size_t N>
std::vector<int> listOf(const int (&values)[N]) {
    return std::vector<int>(values, values + N);
}

// What the phone is offered, not what it gets: of these the session sends night mode, driving status and GPS satellites, and
// only acknowledges the others.
AaChannel sensorChannel() {
    static const int kSensors[] = {
        SENSOR_LOCATION, SENSOR_COMPASS, SENSOR_CAR_SPEED, SENSOR_ODOMETER, SENSOR_FUEL_LEVEL, SENSOR_PARKING_BRAKE,
        SENSOR_GEAR, SENSOR_NIGHT_MODE, SENSOR_DRIVING_STATUS, SENSOR_ACCELEROMETER, SENSOR_GPS_SATELLITE
    };
    static const int kFuelTypes[] = { FUEL_UNLEADED };
    AaChannel c(AA_CH_SENSORS, AaChannel::SENSOR_SOURCE);
    c.sensors.sensors = listOf(kSensors);
    c.sensors.locationCharacterization = LOCATION_RAW_GPS_ONLY;
    c.sensors.fuelTypes = listOf(kFuelTypes);
    return c;
}

AaChannel videoChannel(int id, int resolution, int marginWidth, int marginHeight, const VideoInsets& insets,
                       int dpi, int displayId, int displayType) {
    enum { VIEWING_DISTANCE_MM = 500, PIXEL_ASPECT_RATIO_1_TO_1 = 10000 };
    AaChannel c(id, AaChannel::VIDEO_SINK);
    VideoConfig& v = c.videoSink.config;
    v.resolution = resolution;
    v.fps = VIDEO_FPS_30;
    v.marginWidth = marginWidth;
    v.marginHeight = marginHeight;
    v.dpi = dpi;
    v.decoderAdditionalDepth = 0;
    v.viewingDistanceMm = VIEWING_DISTANCE_MM;
    v.pixelAspectRatioE4 = PIXEL_ASPECT_RATIO_1_TO_1;
    v.realDensity = dpi;
    v.codec = CODEC_VIDEO_H264;
    v.insets = insets;
    v.uiTheme = UI_THEME_AUTOMATIC;
    c.videoSink.displayId = displayId;
    c.videoSink.displayType = displayType;
    return c;
}

enum { DISPLAY_ID_MAIN = 0, DISPLAY_ID_AUX = 1, DISPLAY_ID_CLUSTER = 2 };

AaChannel keysOnlyInputChannel(int id, int displayId) {
    AaChannel c(id, AaChannel::INPUT_SOURCE);
    c.input.displayId = displayId;
    return c;
}

AaChannel mainInputChannel() {
    static const int kKeycodes[] = {
        AAK_SOFT_LEFT, AAK_SOFT_RIGHT, AAK_HOME, AAK_BACK, AAK_CALL, AAK_ENDCALL,
        AAK_0, AAK_1, AAK_2, AAK_3, AAK_4, AAK_5, AAK_6, AAK_7, AAK_8, AAK_9,
        AAK_STAR, AAK_POUND,
        AAK_DPAD_UP, AAK_DPAD_DOWN, AAK_DPAD_LEFT, AAK_DPAD_RIGHT, AAK_DPAD_CENTER,
        AAK_PLUS, AAK_SEARCH,
        AAK_MEDIA_PLAY_PAUSE, AAK_MEDIA_NEXT, AAK_MEDIA_PREVIOUS, AAK_MEDIA_PLAY, AAK_MEDIA_PAUSE,
        AAK_DPAD_UP_LEFT, AAK_DPAD_DOWN_LEFT, AAK_DPAD_UP_RIGHT, AAK_DPAD_DOWN_RIGHT,
        AAK_ROTARY_CONTROLLER, AAK_MEDIA, AAK_NAVIGATION, AAK_TEL,
        AAK_UNKNOWN_65541, AAK_UNKNOWN_65542, AAK_UNKNOWN_65543
    };
    AaChannel c(AA_CH_MAIN_INPUT, AaChannel::INPUT_SOURCE);
    c.input.keycodes = listOf(kKeycodes);
    c.input.hasTouchScreen = true;
    c.input.touchScreen.width = kCanvasWidth;    // the whole video canvas, hidden rows included
    c.input.touchScreen.height = kCanvasHeight;
    c.input.touchScreen.type = TOUCH_SCREEN_TYPE_DHU;
    c.input.hasTouchPad = true;
    c.input.touchPad.width = 240;
    c.input.touchPad.height = 240;
    c.input.touchPad.uiNavigation = 1;
    c.input.touchPad.physicalWidthMm = 55;
    c.input.touchPad.physicalHeightMm = 55;
    c.input.touchPad.uiAbsolute = 0;
    c.input.touchPad.tapAsSelect = 1;
    c.input.touchPad.sensitivity = 5;
    c.input.displayId = DISPLAY_ID_MAIN;
    return c;
}

AaChannel audioSinkChannel(int id, int audioType) {
    AaChannel c(id, AaChannel::AUDIO_SINK);
    c.audioSink.codec = CODEC_AUDIO_PCM;
    c.audioSink.audioType = audioType;
    return c;
}

AaChannel navStatusChannel() {
    AaChannel c(AA_CH_NAV_STATUS, AaChannel::NAV_STATUS);
    c.navStatus.minimumIntervalMs = 500;
    c.navStatus.type = NAV_STATUS_TYPE_DHU;
    c.navStatus.imageWidth = 100;
    c.navStatus.imageHeight = 100;
    c.navStatus.imageColourDepthBits = 16;
    return c;
}

// ---- protobuf ---------------------------------------------------------------------------------------------------

using proto::ProtoWriter;

ProtoWriter encode(const AaAudioConfig& c) {
    enum { F_SAMPLE_RATE = 1, F_BIT_DEPTH = 2, F_CHANNEL_COUNT = 3 };
    ProtoWriter w;
    w.unsignedInteger(F_SAMPLE_RATE, c.sample_rate);
    w.unsignedInteger(F_BIT_DEPTH, c.bits);
    w.unsignedInteger(F_CHANNEL_COUNT, c.channels);
    return w;
}

ProtoWriter encode(const SensorService& s) {
    enum { F_SENSOR = 1, F_LOCATION_CHARACTERIZATION = 2, F_FUEL_TYPE = 3 };
    enum { F_SENSOR_TYPE = 1 };
    ProtoWriter w;
    for (size_t i = 0; i < s.sensors.size(); ++i) {
        ProtoWriter sensor;
        sensor.integer(F_SENSOR_TYPE, s.sensors[i]);
        w.message(F_SENSOR, sensor);
    }
    w.integer(F_LOCATION_CHARACTERIZATION, s.locationCharacterization);
    w.repeated(F_FUEL_TYPE, s.fuelTypes);
    return w;
}

ProtoWriter encode(const AudioSinkService& s) {
    enum { F_CODEC = 1, F_AUDIO_TYPE = 2, F_AUDIO_CONFIG = 3 };
    ProtoWriter w;
    w.integer(F_CODEC, s.codec);
    w.integer(F_AUDIO_TYPE, s.audioType);
    for (size_t i = 0; i < s.configs.size(); ++i) w.message(F_AUDIO_CONFIG, encode(s.configs[i]));
    return w;
}

ProtoWriter encode(const VideoInsets& i) {
    enum { F_TOP = 1, F_BOTTOM = 2, F_LEFT = 3, F_RIGHT = 4 };
    ProtoWriter w;
    w.integer(F_TOP, i.top);
    w.integer(F_BOTTOM, i.bottom);
    w.integer(F_LEFT, i.left);
    w.integer(F_RIGHT, i.right);
    return w;
}

ProtoWriter encode(const VideoConfig& v) {
    enum {
        F_RESOLUTION = 1, F_FPS = 2, F_MARGIN_WIDTH = 3, F_MARGIN_HEIGHT = 4, F_DPI = 5, F_DECODER_ADDITIONAL_DEPTH = 6,
        F_VIEWING_DISTANCE = 7, F_PIXEL_ASPECT_RATIO = 8, F_REAL_DENSITY = 9, F_CODEC = 10, F_ADDITIONAL_CONFIG = 11
    };
    enum { F_DISPLAY_INSETS = 1, F_ADDITIONAL_INSETS_2 = 2, F_ADDITIONAL_INSETS_3 = 3, F_THEME = 4 };
    ProtoWriter additional;
    additional.message(F_DISPLAY_INSETS, encode(v.insets));
    additional.message(F_ADDITIONAL_INSETS_2, ProtoWriter());
    additional.message(F_ADDITIONAL_INSETS_3, ProtoWriter());
    additional.integer(F_THEME, v.uiTheme);
    ProtoWriter w;
    w.integer(F_RESOLUTION, v.resolution);
    w.integer(F_FPS, v.fps);
    w.integer(F_MARGIN_WIDTH, v.marginWidth);
    w.integer(F_MARGIN_HEIGHT, v.marginHeight);
    w.integer(F_DPI, v.dpi);
    w.integer(F_DECODER_ADDITIONAL_DEPTH, v.decoderAdditionalDepth);
    w.integer(F_VIEWING_DISTANCE, v.viewingDistanceMm);
    w.integer(F_PIXEL_ASPECT_RATIO, v.pixelAspectRatioE4);
    w.integer(F_REAL_DENSITY, v.realDensity);
    w.integer(F_CODEC, v.codec);
    w.message(F_ADDITIONAL_CONFIG, additional);
    return w;
}

ProtoWriter encode(const VideoSinkService& s) {
    enum { F_VIDEO_CONFIG = 4, F_DISPLAY_ID = 6, F_DISPLAY_TYPE = 7, F_UNKNOWN_8 = 8 };
    ProtoWriter w;
    w.message(F_VIDEO_CONFIG, encode(s.config));
    w.integer(F_DISPLAY_ID, s.displayId);
    w.integer(F_DISPLAY_TYPE, s.displayType);
    if (s.hasUnknown8) w.integer(F_UNKNOWN_8, s.unknown8);
    return w;
}

ProtoWriter encode(const TouchScreenConfig& t) {
    enum { F_WIDTH = 1, F_HEIGHT = 2, F_TYPE = 3, F_UNKNOWN_4 = 4 };
    ProtoWriter w;
    w.integer(F_WIDTH, t.width);
    w.integer(F_HEIGHT, t.height);
    w.integer(F_TYPE, t.type);
    w.integer(F_UNKNOWN_4, t.unknown4);
    return w;
}

ProtoWriter encode(const TouchPadConfig& t) {
    enum {
        F_WIDTH = 1, F_HEIGHT = 2, F_UI_NAVIGATION = 3, F_PHYSICAL_WIDTH = 4, F_PHYSICAL_HEIGHT = 5, F_UI_ABSOLUTE = 6,
        F_TAP_AS_SELECT = 7, F_SENSITIVITY = 8
    };
    ProtoWriter w;
    w.integer(F_WIDTH, t.width);
    w.integer(F_HEIGHT, t.height);
    w.integer(F_UI_NAVIGATION, t.uiNavigation);
    w.integer(F_PHYSICAL_WIDTH, t.physicalWidthMm);
    w.integer(F_PHYSICAL_HEIGHT, t.physicalHeightMm);
    w.integer(F_UI_ABSOLUTE, t.uiAbsolute);
    w.integer(F_TAP_AS_SELECT, t.tapAsSelect);
    w.integer(F_SENSITIVITY, t.sensitivity);
    return w;
}

ProtoWriter encode(const InputSourceService& s) {
    enum { F_KEYCODES = 1, F_TOUCH_SCREEN = 2, F_TOUCH_PAD = 3, F_DISPLAY_ID = 5 };
    ProtoWriter w;
    if (!s.keycodes.empty()) w.packed(F_KEYCODES, s.keycodes);
    if (s.hasTouchScreen) w.message(F_TOUCH_SCREEN, encode(s.touchScreen));
    if (s.hasTouchPad) w.message(F_TOUCH_PAD, encode(s.touchPad));
    w.integer(F_DISPLAY_ID, s.displayId);
    return w;
}

ProtoWriter encode(const MicrophoneService& s) {
    enum { F_CODEC = 1, F_AUDIO_CONFIG = 2 };
    ProtoWriter w;
    w.integer(F_CODEC, s.codec);
    w.message(F_AUDIO_CONFIG, encode(s.config));
    return w;
}

ProtoWriter encode(const NavStatusService& s) {
    enum { F_MINIMUM_INTERVAL = 1, F_TYPE = 2, F_IMAGE_OPTIONS = 3 };
    enum { F_IMAGE_WIDTH = 1, F_IMAGE_HEIGHT = 2, F_IMAGE_COLOUR_DEPTH = 3 };
    ProtoWriter image;
    image.integer(F_IMAGE_WIDTH, s.imageWidth);
    image.integer(F_IMAGE_HEIGHT, s.imageHeight);
    image.integer(F_IMAGE_COLOUR_DEPTH, s.imageColourDepthBits);
    ProtoWriter w;
    w.integer(F_MINIMUM_INTERVAL, s.minimumIntervalMs);
    w.integer(F_TYPE, s.type);
    w.message(F_IMAGE_OPTIONS, image);
    return w;
}

ProtoWriter encode(const VendorExtensionService& s) {
    enum { F_NAME = 1, F_PACKAGE = 2 };
    ProtoWriter w;
    w.string(F_NAME, s.name);
    w.string(F_PACKAGE, s.package);
    return w;
}

ProtoWriter encode(const AaChannel& c) {
    enum {
        F_ID = 1, F_SENSOR_SOURCE = 2, F_MEDIA_SINK = 3, F_INPUT_SOURCE = 4, F_MICROPHONE = 5, F_BLUETOOTH = 6,
        F_NAV_STATUS = 8, F_MEDIA_PLAYBACK = 9, F_PHONE_STATUS = 10, F_VENDOR_EXTENSION = 12
    };
    enum { F_BLUETOOTH_ADDRESS = 1 };
    ProtoWriter w;
    w.integer(F_ID, c.id);
    switch (c.service) {
    case AaChannel::SENSOR_SOURCE:    w.message(F_SENSOR_SOURCE, encode(c.sensors)); break;
    case AaChannel::AUDIO_SINK:       w.message(F_MEDIA_SINK, encode(c.audioSink)); break;
    case AaChannel::VIDEO_SINK:       w.message(F_MEDIA_SINK, encode(c.videoSink)); break;
    case AaChannel::INPUT_SOURCE:     w.message(F_INPUT_SOURCE, encode(c.input)); break;
    case AaChannel::MICROPHONE:       w.message(F_MICROPHONE, encode(c.microphone)); break;
    case AaChannel::NAV_STATUS:       w.message(F_NAV_STATUS, encode(c.navStatus)); break;
    case AaChannel::MEDIA_PLAYBACK:   w.message(F_MEDIA_PLAYBACK, ProtoWriter()); break;
    case AaChannel::PHONE_STATUS:     w.message(F_PHONE_STATUS, ProtoWriter()); break;
    case AaChannel::VENDOR_EXTENSION: w.message(F_VENDOR_EXTENSION, encode(c.vendorExtension)); break;
    case AaChannel::BLUETOOTH: {
        ProtoWriter bluetooth;
        bluetooth.string(F_BLUETOOTH_ADDRESS, c.bluetoothAddress);
        w.message(F_BLUETOOTH, bluetooth);
        break;
    }
    }
    return w;
}

ProtoWriter encode(const PingConfig& p) {
    enum { F_UNKNOWN_1 = 1, F_UNKNOWN_2 = 2, F_UNKNOWN_3 = 3, F_UNKNOWN_4 = 4 };
    ProtoWriter w;
    w.integer(F_UNKNOWN_1, p.unknown1);
    w.integer(F_UNKNOWN_2, p.unknown2);
    w.integer(F_UNKNOWN_3, p.unknown3);
    w.integer(F_UNKNOWN_4, p.unknown4);
    return w;
}

// HeadUnitInfo carries copies of the identity strings.
ProtoWriter encodeHeadUnitInfo(const SdrIdentity& id) {
    enum {
        F_CAR_MAKE = 1, F_CAR_MODEL = 2, F_CAR_YEAR = 3, F_VEHICLE_ID = 4, F_HU_MAKE = 5, F_HU_MODEL = 6, F_SW_BUILD = 7,
        F_SW_VERSION = 8
    };
    ProtoWriter w;
    w.string(F_CAR_MAKE, id.carMake);
    w.string(F_CAR_MODEL, id.carModel);
    w.string(F_CAR_YEAR, id.carYear);
    w.string(F_VEHICLE_ID, id.vehicleId);
    w.string(F_HU_MAKE, id.huMake);
    w.string(F_HU_MODEL, id.huModel);
    w.string(F_SW_BUILD, id.swBuild);
    w.string(F_SW_VERSION, id.swVersion);
    return w;
}

int driverPosition() {
    const char* side = getenv("NBT_DRIVER_SIDE");
    const bool right = side && strcmp(side, "right") == 0;
    if (side && *side && !right && strcmp(side, "left") != 0) printf("[SDR] NBT_DRIVER_SIDE='%s' ignored: use left or right.\n", side);
    printf("[SDR] driver's side: %s\n", right ? "right" : "left");
    return right ? DRIVER_POSITION_RIGHT : DRIVER_POSITION_LEFT;
}

// NBT_VID_DPI: how large the phone draws ("Picture size" in Settings).
int mainVideoDpi() {
    enum { DEFAULT_DPI = 140 };
    const char* e = getenv("NBT_VID_DPI");
    const int dpi = e && *e ? atoi(e) : DEFAULT_DPI;
    return dpi > 0 ? dpi : DEFAULT_DPI;
}

} // namespace

ServiceDiscovery sessionManifest(const SdrIdentity& id) {
    static const int kClusterKeycodes[] = { AAK_DPAD_CENTER, AAK_ROTARY_CONTROLLER };
    enum { CLUSTER_VIDEO_DPI = 200, AUX_VIDEO_DPI = 160, AUX_VIDEO_MARGIN_WIDTH = 442,
           MAIN_VIDEO_MARGIN_WIDTH = 1280, MAIN_VIDEO_MARGIN_HEIGHT = 480 };

    ServiceDiscovery m;
    m.identity = id;
    m.driverPosition = driverPosition();
    m.ping.unknown1 = 3000;
    m.ping.unknown2 = 1000;
    m.ping.unknown3 = 200;
    m.ping.unknown4 = 5;

    m.channels.push_back(sensorChannel());
    m.channels.push_back(videoChannel(AA_CH_CLUSTER_VIDEO, VIDEO_800X480, 0, 0, VideoInsets(), CLUSTER_VIDEO_DPI,
                                      DISPLAY_ID_CLUSTER, DISPLAY_CLUSTER));
    AaChannel clusterInput = keysOnlyInputChannel(AA_CH_CLUSTER_INPUT, DISPLAY_ID_CLUSTER);
    clusterInput.input.keycodes = listOf(kClusterKeycodes);
    m.channels.push_back(clusterInput);
    AaChannel auxVideo = videoChannel(AA_CH_AUX_VIDEO, VIDEO_800X480, AUX_VIDEO_MARGIN_WIDTH, 0,
                                      VideoInsets(0, 0, 221, 221), AUX_VIDEO_DPI, DISPLAY_ID_AUX, DISPLAY_AUXILIARY);
    auxVideo.videoSink.hasUnknown8 = true;
    auxVideo.videoSink.unknown8 = AAK_NAVIGATION;
    m.channels.push_back(auxVideo);
    m.channels.push_back(keysOnlyInputChannel(AA_CH_AUX_INPUT, DISPLAY_ID_AUX));
    // The phone keeps its controls inside the part of its canvas the panel shows: the top 480 of 720 rows, 1:1; with
    // "MINI screen" on also 40 px off the left and right edge.
    const int dpi = mainVideoDpi(), side = sideMargin();
    m.channels.push_back(videoChannel(AA_CH_MAIN_VIDEO, VIDEO_1280X720, MAIN_VIDEO_MARGIN_WIDTH, MAIN_VIDEO_MARGIN_HEIGHT,
                                      VideoInsets(0, kCanvasHeight - kPanelHeight, side, side), dpi, DISPLAY_ID_MAIN, DISPLAY_MAIN));
    printf("[SDR] main video: %dx%d, %d rows hidden, %d px free left and right, DPI %d\n", kCanvasWidth, kCanvasHeight,
           kCanvasHeight - kPanelHeight, side, dpi);
    m.channels.push_back(mainInputChannel());

    // The sound goes over Bluetooth. Without a media sink the phone plays music over A2DP; without this sink or the
    // microphone it refuses the session. As SYSTEM_AUDIO, not GUIDANCE, it mixes the spoken directions into its own sound.
    AaChannel speech = audioSinkChannel(AA_CH_GUIDANCE_AUDIO, AUDIO_TYPE_SYSTEM);
    speech.audioSink.configs.push_back(AaAudioConfig(16000, 16, 1));
    speech.audioSink.configs.push_back(AaAudioConfig(48000, 16, 1));
    m.channels.push_back(speech);

    m.channels.push_back(navStatusChannel());
    m.channels.push_back(AaChannel(AA_CH_PHONE_STATUS, AaChannel::PHONE_STATUS));
    m.channels.push_back(AaChannel(AA_CH_MEDIA_PLAYBACK, AaChannel::MEDIA_PLAYBACK));
    AaChannel vendor(AA_CH_VENDOR_EXTENSION, AaChannel::VENDOR_EXTENSION);
    vendor.vendorExtension.name = "com.example.android.projection.protocol.EchoVendorExtension";
    vendor.vendorExtension.package = "com.example.echovendor";
    m.channels.push_back(vendor);
    AaChannel microphone(AA_CH_MICROPHONE, AaChannel::MICROPHONE);
    microphone.microphone.codec = CODEC_AUDIO_PCM;
    microphone.microphone.config = AaAudioConfig(16000, 16, 1);
    m.channels.push_back(microphone);

    if (!id.btAdapterAddress.empty()) {
        AaChannel bluetooth(AA_CH_BLUETOOTH, AaChannel::BLUETOOTH);
        bluetooth.bluetoothAddress = id.btAdapterAddress;
        m.trailingChannels.push_back(bluetooth);
    }
    return m;
}

std::vector<uint8_t> serializeManifest(const ServiceDiscovery& m) {
    enum {
        F_CHANNEL = 1, F_CAR_MAKE = 2, F_CAR_MODEL = 3, F_CAR_YEAR = 4, F_VEHICLE_ID = 5, F_DRIVER_POSITION = 6,
        F_HU_MAKE = 7, F_HU_MODEL = 8, F_SW_BUILD = 9, F_SW_VERSION = 10, F_SESSION_CONFIGURATION = 13,
        F_DISPLAY_NAME = 14, F_PROBE_FOR_SUPPORT = 15, F_CONNECTION_CONFIGURATION = 16, F_HEAD_UNIT_INFO = 17
    };
    enum { F_PING_CONFIGURATION = 1 };
    ProtoWriter w;
    for (size_t i = 0; i < m.channels.size(); ++i) w.message(F_CHANNEL, encode(m.channels[i]));
    w.string(F_CAR_MAKE, m.identity.carMake);
    w.string(F_CAR_MODEL, m.identity.carModel);
    w.string(F_CAR_YEAR, m.identity.carYear);
    w.string(F_VEHICLE_ID, m.identity.vehicleId);
    w.integer(F_DRIVER_POSITION, m.driverPosition);
    w.string(F_HU_MAKE, m.identity.huMake);
    w.string(F_HU_MODEL, m.identity.huModel);
    w.string(F_SW_BUILD, m.identity.swBuild);
    w.string(F_SW_VERSION, m.identity.swVersion);
    w.integer(F_SESSION_CONFIGURATION, m.sessionConfiguration);
    w.string(F_DISPLAY_NAME, m.displayName);
    w.integer(F_PROBE_FOR_SUPPORT, m.probeForSupport);
    ProtoWriter connection;
    connection.message(F_PING_CONFIGURATION, encode(m.ping));
    w.message(F_CONNECTION_CONFIGURATION, connection);
    w.message(F_HEAD_UNIT_INFO, encodeHeadUnitInfo(m.identity));
    for (size_t i = 0; i < m.trailingChannels.size(); ++i) w.message(F_CHANNEL, encode(m.trailingChannels[i]));
    return w.bytes();
}

} // namespace nbt
