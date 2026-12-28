// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Prints every protobuf message the daemon's code can build on its own, for tests/test_schema.py to decode:
//   MSG TAB <proto file> TAB <message type> TAB <label> TAB <body in hex>
// The marker tells these from the log lines the manifest code prints. The manifest follows the NBT_ settings in the
// environment, so the test runs this once per setting.
#include "aa_control_msgs.hpp"
#include "aa_sensor_msg.hpp"
#include "aa_media_msgs.hpp"
#include "sdr_builder.hpp"
#include "wireless_setup.hpp"

#include <stdio.h>

using namespace nbt;

static void show(const char* file, const char* type, const char* label, const std::vector<uint8_t>& message, size_t header) {
    printf("MSG\t%s\t%s\t%s\t", file, type, label);
    for (size_t i = header; i < message.size(); ++i) printf("%02x", message[i]);
    printf("\n");
}

static void manifests() {
    static const char* const kFile = "aa_manifest.proto";
    static const char* const kType = "nbt.manifest.ServiceDiscoveryResponse";
    SdrIdentity identity;
    identity.loadEnv();
    show(kFile, kType, "session manifest", serializeManifest(sessionManifest(identity)), 0);
}

static void control() {
    enum { MESSAGE_ID_BYTES = 2 };
    show("aa_session.proto", "nbt.session.ByeByeRequest", "quit", aaByeByeRequest(AA_BYE_REASON_QUIT), MESSAGE_ID_BYTES);
}

static void media() {
    static const char* const kFile = "aa_session.proto";
    enum { MESSAGE_ID_BYTES = 2 };
    const uint64_t times[2] = { 150, 1793707200000000000ull };
    show(kFile, "nbt.session.MediaAck", "ack", aaMediaAck(3, 1, NULL, 0), MESSAGE_ID_BYTES);
    show(kFile, "nbt.session.MediaAck", "ack with times", aaMediaAck(300, 2, times, 2), MESSAGE_ID_BYTES);
}

static void sensors() {
    static const char* const kFile = "aa_session.proto";
    static const char* const kType = "nbt.session.SensorEvent";
    enum { MESSAGE_ID_BYTES = 2 };
    std::vector<uint8_t> event;
    buildSatelliteEvent(0, event);
    show(kFile, kType, "no satellites", event, MESSAGE_ID_BYTES);
    buildSatelliteEvent(7, event);
    show(kFile, kType, "satellites", event, MESSAGE_ID_BYTES);
}

static void wireless() {
    static const char* const kFile = "aa_wireless.proto";
    enum { FRAME_HEADER_BYTES = 4 };
    ApInfo ap;
    ap.ssid = "NBT-AP";
    ap.key = "secret";
    ap.bssid = "AA:BB:CC:DD:EE:FF";
    show(kFile, "nbt.wireless.WifiStartRequest", "start request", wpp::buildStartRequest("192.168.1.1", 5277), FRAME_HEADER_BYTES);
    show(kFile, "nbt.wireless.WifiInfoResponse", "info response", wpp::buildInfoResponse(ap), FRAME_HEADER_BYTES);
}

static void showNav(const char* type, const char* label, const std::vector<uint8_t>& body) {
    show("aa_nav.proto", type, label, body, 0);
}

// The phone sends these: written here the way id4_cluster.cpp reads them.
static void nav() {
    using proto::ProtoWriter;
    ProtoWriter status;
    status.integer(1, 1);
    showNav("nbt.nav.NavigationStatus", "status", status.bytes());

    ProtoWriter maneuver, road, cue, step, destination, state;
    maneuver.integer(1, 32); maneuver.integer(2, 3); maneuver.integer(3, 90);
    road.string(1, "RING RD");
    cue.string(1, "Take the 3rd exit");
    step.message(1, maneuver); step.message(2, road); step.message(4, cue);
    destination.string(1, "MAIN ST 1");
    state.message(1, step); state.message(2, destination);
    showNav("nbt.nav.NavigationState", "roundabout", state.bytes());

    ProtoWriter toStep, stepDistance, toEnd, endDistance, position;
    toStep.integer(1, 100); toStep.string(2, "100"); toStep.integer(3, 1);
    stepDistance.message(1, toStep); stepDistance.integer(2, 30);
    toEnd.integer(1, 5000); toEnd.string(2, "5.0"); toEnd.integer(3, 2);
    endDistance.message(1, toEnd); endDistance.string(2, "12:30"); endDistance.integer(3, 600);
    position.message(1, stepDistance); position.message(2, endDistance); position.message(3, road);
    showNav("nbt.nav.NavigationCurrentPosition", "position", position.bytes());

    ProtoWriter turn, distance;
    turn.string(1, "ELM ST"); turn.integer(2, 1); turn.integer(3, 4); turn.integer(5, 2); turn.integer(6, 90);
    distance.integer(1, 300); distance.integer(2, 20); distance.integer(3, 200000); distance.integer(4, 6);
    showNav("nbt.nav.NextTurnEvent", "older phones: turn", turn.bytes());
    showNav("nbt.nav.NextTurnDistanceEvent", "older phones: distance", distance.bytes());
}

int main() {
    manifests();
    control();
    media();
    sensors();
    wireless();
    nav();
    return 0;
}
