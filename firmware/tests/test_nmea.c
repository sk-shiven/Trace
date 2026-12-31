#include "../core/nmea.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    int sentence_count;
    TraceNmeaKind last_kind;
    TraceGpsFix last_fix;
    int ubx_count;
    uint8_t ubx_class;
    uint8_t ubx_id;
    uint16_t ubx_len;
    uint8_t ubx_payload[TRACE_UBX_PAYLOAD_MAX];
} Capture;

static void on_sentence(void *ctx, const TraceGpsFix *fix, TraceNmeaKind kind) {
    Capture *cap = (Capture *)ctx;
    cap->sentence_count++;
    cap->last_kind = kind;
    cap->last_fix = *fix;
}

static void on_ubx(void *ctx, uint8_t msg_class, uint8_t msg_id,
                   const uint8_t *payload, uint16_t len) {
    Capture *cap = (Capture *)ctx;
    cap->ubx_count++;
    cap->ubx_class = msg_class;
    cap->ubx_id = msg_id;
    cap->ubx_len = len;
    if (len <= sizeof(cap->ubx_payload)) {
        memcpy(cap->ubx_payload, payload, len);
    }
}

/* Build `$<body>*hh` from a body that has no leading '$' or checksum. */
static void build_sentence(const char *body, char *out, size_t out_size) {
    uint8_t checksum = 0u;
    size_t len = strlen(body);
    static const char hex[] = "0123456789ABCDEF";

    assert(len + 5u < out_size);
    for (size_t i = 0u; i < len; i++) {
        checksum ^= (uint8_t)body[i];
    }
    out[0] = '$';
    memcpy(&out[1], body, len);
    out[len + 1u] = '*';
    out[len + 2u] = hex[(checksum >> 4) & 0x0Fu];
    out[len + 3u] = hex[checksum & 0x0Fu];
    out[len + 4u] = '\0';
}

static void feed_text(TraceNmeaParser *parser, const char *text) {
    trace_nmea_feed(parser, (const uint8_t *)text, strlen(text));
}

static void feed_sentence(TraceNmeaParser *parser, const char *body) {
    char line[160];
    build_sentence(body, line, sizeof(line));
    feed_text(parser, line);
    feed_text(parser, "\r\n");
}

static void test_gga_fix_and_metadata(void) {
    TraceNmeaParser parser;
    Capture cap;
    memset(&cap, 0, sizeof(cap));
    trace_nmea_init(&parser, &cap);
    parser.on_sentence = on_sentence;

    feed_sentence(&parser,
                  "GPGGA,123519.00,4807.0380,N,01131.0000,E,1,08,0.9,545.4,M,46.9,M,,");

    assert(cap.sentence_count == 1);
    assert(cap.last_kind == TRACE_NMEA_KIND_GGA);
    assert(cap.last_fix.has_position);
    assert(cap.last_fix.fix_quality == 1u);
    assert(cap.last_fix.satellites == 8u);
    assert(cap.last_fix.hdop_x10 == 9u);
    assert(cap.last_fix.altitude_m == 545);
    /* 48 deg 07.0380' -> 481173000, 11 deg 31.0000' -> 115166667 */
    assert(cap.last_fix.lat_e7 == 481173000);
    assert(cap.last_fix.lon_e7 == 115166667);
    assert(!cap.last_fix.has_timestamp);
    assert(parser.stats.sentences_ok == 1u);
    assert(parser.stats.sentences_bad == 0u);
    printf("[PASS] test_gga_fix_and_metadata\n");
}

static void test_gga_without_fix_has_no_position(void) {
    TraceNmeaParser parser;
    Capture cap;
    memset(&cap, 0, sizeof(cap));
    trace_nmea_init(&parser, &cap);
    parser.on_sentence = on_sentence;

    feed_sentence(&parser, "GPGGA,123519.00,,,,,0,00,99.9,,,,,,");

    assert(cap.last_fix.fix_quality == 0u);
    assert(!cap.last_fix.has_position);
    assert(cap.last_fix.hdop_x10 == 99u);
    printf("[PASS] test_gga_without_fix_has_no_position\n");
}

static void test_rmc_timestamp_and_motion(void) {
    TraceNmeaParser parser;
    Capture cap;
    memset(&cap, 0, sizeof(cap));
    trace_nmea_init(&parser, &cap);
    parser.on_sentence = on_sentence;

    /* 2025-01-01 00:00:00 UTC == 1735689600 */
    feed_sentence(&parser, "GPRMC,000000.00,A,4807.0380,N,01131.0000,E,6.2,84.4,010125,,,A");

    assert(cap.last_kind == TRACE_NMEA_KIND_RMC);
    assert(cap.last_fix.has_position);
    assert(cap.last_fix.has_timestamp);
    assert(cap.last_fix.timestamp_unix == 1735689600u);
    /* 6.2 knots -> 319 cm/s, 84.4 deg -> 8440 centi-degrees */
    assert(cap.last_fix.speed_cm_s == 319u);
    assert(cap.last_fix.course_cdeg == 8440u);
    printf("[PASS] test_rmc_timestamp_and_motion\n");
}

static void test_rmc_void_status_clears_position(void) {
    TraceNmeaParser parser;
    Capture cap;
    memset(&cap, 0, sizeof(cap));
    trace_nmea_init(&parser, &cap);
    parser.on_sentence = on_sentence;

    feed_sentence(&parser, "GPRMC,000000.00,A,4807.0380,N,01131.0000,E,6.2,84.4,010125,,,A");
    assert(cap.last_fix.has_position);

    feed_sentence(&parser, "GPRMC,000100.00,V,,,,,,,010125,,,N");
    assert(!cap.last_fix.has_position);
    assert(cap.last_fix.timestamp_unix == 1735689600u);
    printf("[PASS] test_rmc_void_status_clears_position\n");
}

static void test_southern_and_western_hemispheres(void) {
    TraceNmeaParser parser;
    Capture cap;
    memset(&cap, 0, sizeof(cap));
    trace_nmea_init(&parser, &cap);
    parser.on_sentence = on_sentence;

    feed_sentence(&parser, "GPGGA,120000.00,3352.0000,S,15112.0000,W,1,05,1.2,10.0,M,,M,,");

    assert(cap.last_fix.lat_e7 < 0);
    assert(cap.last_fix.lon_e7 < 0);
    assert(cap.last_fix.lat_e7 == -338666667);
    assert(cap.last_fix.lon_e7 == -1512000000);
    printf("[PASS] test_southern_and_western_hemispheres\n");
}

static void test_leap_day_timestamp(void) {
    TraceNmeaParser parser;
    Capture cap;
    memset(&cap, 0, sizeof(cap));
    trace_nmea_init(&parser, &cap);
    parser.on_sentence = on_sentence;

    /* 2024-02-29 12:00:00 UTC == 1709208000 */
    feed_sentence(&parser, "GNRMC,120000.00,A,4807.0380,N,01131.0000,E,0.0,0.0,290224,,,A");
    assert(cap.last_fix.timestamp_unix == 1709208000u);
    printf("[PASS] test_leap_day_timestamp\n");
}

static void test_gsa_sets_3d_fix(void) {
    TraceNmeaParser parser;
    Capture cap;
    memset(&cap, 0, sizeof(cap));
    trace_nmea_init(&parser, &cap);
    parser.on_sentence = on_sentence;

    feed_sentence(&parser, "GPGSA,A,2,01,02,03,04,,,,,,,,,3.1,1.2,2.8");
    assert(cap.last_kind == TRACE_NMEA_KIND_GSA);
    assert(!cap.last_fix.fix_3d);

    feed_sentence(&parser, "GPGSA,A,3,01,02,03,04,05,,,,,,,,,2.1,0.9,1.8");
    assert(cap.last_fix.fix_3d);
    printf("[PASS] test_gsa_sets_3d_fix\n");
}

static void test_bad_checksum_is_rejected(void) {
    TraceNmeaParser parser;
    Capture cap;
    memset(&cap, 0, sizeof(cap));
    trace_nmea_init(&parser, &cap);
    parser.on_sentence = on_sentence;

    feed_text(&parser, "$GPGGA,123519.00,4807.0380,N,01131.0000,E,1,08,0.9,545.4,M,46.9,M,,*00\r\n");

    assert(cap.sentence_count == 0);
    assert(parser.stats.sentences_bad == 1u);
    assert(parser.stats.sentences_ok == 0u);
    assert(!parser.fix.has_position);
    printf("[PASS] test_bad_checksum_is_rejected\n");
}

static void test_missing_checksum_is_rejected(void) {
    TraceNmeaParser parser;
    Capture cap;
    memset(&cap, 0, sizeof(cap));
    trace_nmea_init(&parser, &cap);
    parser.on_sentence = on_sentence;

    feed_text(&parser, "$GPGGA,123519.00,4807.0380,N,01131.0000,E,1,08,0.9,545.4,M,46.9,M,,\r\n");

    assert(cap.sentence_count == 0);
    assert(parser.stats.sentences_bad == 1u);
    printf("[PASS] test_missing_checksum_is_rejected\n");
}

static void test_byte_at_a_time_feed(void) {
    TraceNmeaParser parser;
    Capture cap;
    char line[160];
    memset(&cap, 0, sizeof(cap));
    trace_nmea_init(&parser, &cap);
    parser.on_sentence = on_sentence;

    build_sentence("GNGGA,101010.00,4807.0380,N,01131.0000,E,1,09,0.8,512.0,M,46.9,M,,", line,
                   sizeof(line));
    for (size_t i = 0u; i < strlen(line); i++) {
        trace_nmea_feed(&parser, (const uint8_t *)&line[i], 1u);
    }
    feed_text(&parser, "\r\n");

    assert(cap.sentence_count == 1);
    assert(cap.last_fix.has_position);
    assert(cap.last_fix.satellites == 9u);
    printf("[PASS] test_byte_at_a_time_feed\n");
}

static void test_talker_variants_are_accepted(void) {
    static const char *const bodies[] = {
        "GNGGA,120000.00,1000.0000,N,02000.0000,E,1,06,1.0,100.0,M,,M,,",
        "GLGGA,120000.00,1000.0000,N,02000.0000,E,1,06,1.0,100.0,M,,M,,",
        "GAGGA,120000.00,1000.0000,N,02000.0000,E,1,06,1.0,100.0,M,,M,,",
        "BDGGA,120000.00,1000.0000,N,02000.0000,E,1,06,1.0,100.0,M,,M,,",
    };
    TraceNmeaParser parser;
    Capture cap;
    memset(&cap, 0, sizeof(cap));
    trace_nmea_init(&parser, &cap);
    parser.on_sentence = on_sentence;

    for (size_t i = 0u; i < sizeof(bodies) / sizeof(bodies[0]); i++) {
        feed_sentence(&parser, bodies[i]);
    }
    assert(cap.sentence_count == 4);
    assert(parser.stats.sentences_ok == 4u);
    assert(cap.last_fix.lat_e7 == 100000000);
    assert(cap.last_fix.lon_e7 == 200000000);
    printf("[PASS] test_talker_variants_are_accepted\n");
}

static void test_unrelated_sentences_are_ignored_but_valid(void) {
    TraceNmeaParser parser;
    Capture cap;
    memset(&cap, 0, sizeof(cap));
    trace_nmea_init(&parser, &cap);
    parser.on_sentence = on_sentence;

    feed_sentence(&parser, "GPGSV,3,1,11,01,05,040,45,02,15,120,40,03,25,200,38,04,35,280,30");
    feed_sentence(&parser, "GPVTG,84.4,T,,M,6.2,N,11.5,K,A");

    assert(cap.sentence_count == 0);
    assert(parser.stats.sentences_ok == 2u);
    assert(parser.stats.sentences_bad == 0u);
    printf("[PASS] test_unrelated_sentences_are_ignored_but_valid\n");
}

static void test_overlong_line_resyncs_on_next_sentence(void) {
    TraceNmeaParser parser;
    Capture cap;
    char long_body[200];
    memset(&cap, 0, sizeof(cap));
    trace_nmea_init(&parser, &cap);
    parser.on_sentence = on_sentence;

    /* A sentence far longer than the line buffer must be dropped whole, not
       truncated into a half-parsed fix. */
    long_body[0] = '$';
    memset(&long_body[1], 'A', sizeof(long_body) - 3u);
    long_body[sizeof(long_body) - 2u] = '*';
    long_body[sizeof(long_body) - 1u] = '\0';
    feed_text(&parser, long_body);
    feed_text(&parser, "\r\n");
    assert(parser.stats.sentences_bad == 1u);
    assert(cap.sentence_count == 0);

    feed_sentence(&parser, "GPGGA,120000.00,1000.0000,N,02000.0000,E,1,06,1.0,100.0,M,,M,,");
    assert(cap.sentence_count == 1);
    assert(parser.stats.sentences_ok == 1u);
    printf("[PASS] test_overlong_line_resyncs_on_next_sentence\n");
}

static void build_ubx(uint8_t msg_class, uint8_t msg_id, const uint8_t *payload,
                      uint16_t len, uint8_t *out, size_t out_size) {
    uint8_t ck_a = 0u;
    uint8_t ck_b = 0u;
    size_t n = 0u;

    assert((size_t)len + 8u <= out_size);
    out[n++] = 0xB5u;
    out[n++] = 0x62u;
    out[n++] = msg_class;
    out[n++] = msg_id;
    out[n++] = (uint8_t)(len & 0xFFu);
    out[n++] = (uint8_t)((len >> 8) & 0xFFu);
    for (uint16_t i = 0u; i < len; i++) {
        out[n++] = payload[i];
    }
    for (size_t i = 2u; i < n; i++) {
        ck_a = (uint8_t)(ck_a + out[i]);
        ck_b = (uint8_t)(ck_b + ck_a);
    }
    out[n++] = ck_a;
    out[n++] = ck_b;
    assert(n <= out_size);
}

static void test_ubx_frames_are_framed_and_verified(void) {
    TraceNmeaParser parser;
    Capture cap;
    uint8_t frame[64];
    const uint8_t payload[4] = {0xDEu, 0xADu, 0xBEu, 0xEFu};

    memset(&cap, 0, sizeof(cap));
    trace_nmea_init(&parser, &cap);
    parser.on_ubx = on_ubx;

    build_ubx(0x01u, 0x07u, payload, 4u, frame, sizeof(frame));
    trace_nmea_feed(&parser, frame, 12u);
    assert(cap.ubx_count == 1);
    assert(cap.ubx_class == 0x01u);
    assert(cap.ubx_id == 0x07u);
    assert(cap.ubx_len == 4u);
    assert(memcmp(cap.ubx_payload, payload, 4u) == 0);
    assert(parser.stats.ubx_frames_ok == 1u);
    assert(parser.stats.ubx_frames_bad == 0u);

    /* Corrupt the checksum: the frame must be rejected, not delivered. */
    frame[11] ^= 0xFFu;
    trace_nmea_feed(&parser, frame, 12u);
    assert(cap.ubx_count == 1);
    assert(parser.stats.ubx_frames_bad == 1u);
    printf("[PASS] test_ubx_frames_are_framed_and_verified\n");
}

static void test_ubx_between_sentences_does_not_break_nmea(void) {
    TraceNmeaParser parser;
    Capture cap;
    uint8_t frame[32];
    const uint8_t payload[2] = {0x11u, 0x22u};

    memset(&cap, 0, sizeof(cap));
    trace_nmea_init(&parser, &cap);
    parser.on_sentence = on_sentence;
    parser.on_ubx = on_ubx;

    build_ubx(0x0Au, 0x04u, payload, 2u, frame, sizeof(frame));
    feed_text(&parser, "noise");
    trace_nmea_feed(&parser, frame, 10u);
    feed_sentence(&parser, "GPGGA,120000.00,1000.0000,N,02000.0000,E,1,06,1.0,100.0,M,,M,,");

    assert(cap.ubx_count == 1);
    assert(cap.sentence_count == 1);
    assert(cap.last_fix.has_position);
    assert(parser.stats.sentences_bad == 0u);
    printf("[PASS] test_ubx_between_sentences_does_not_break_nmea\n");
}

static void test_ubx_zero_length_payload_is_delivered(void) {
    TraceNmeaParser parser;
    Capture cap;
    uint8_t frame[8];

    memset(&cap, 0, sizeof(cap));
    trace_nmea_init(&parser, &cap);
    parser.on_ubx = on_ubx;

    /* A frame with no payload still ends in two checksum bytes. The parser
       must go straight to them instead of waiting for payload that will
       never arrive. */
    build_ubx(0x05u, 0x01u, NULL, 0u, frame, sizeof(frame));
    trace_nmea_feed(&parser, frame, 8u);
    parser.on_sentence = on_sentence;
    assert(cap.ubx_count == 1);
    assert(cap.ubx_class == 0x05u);
    assert(cap.ubx_id == 0x01u);
    assert(cap.ubx_len == 0u);
    assert(parser.stats.ubx_frames_ok == 1u);
    assert(parser.stats.ubx_frames_bad == 0u);
    assert(parser.ubx_state == 0u);

    /* Back in NMEA mode: the sentence that follows still parses. */
    feed_sentence(&parser, "GPGGA,120000.00,1000.0000,N,02000.0000,E,1,06,1.0,100.0,M,,M,,");
    assert(cap.sentence_count == 1);
    printf("[PASS] test_ubx_zero_length_payload_is_delivered\n");
}

static void test_ubx_oversize_payload_is_rejected(void) {
    TraceNmeaParser parser;
    Capture cap;
    uint8_t payload[300];
    uint8_t frame[320];

    memset(&cap, 0, sizeof(cap));
    memset(payload, 0x5Au, sizeof(payload));
    trace_nmea_init(&parser, &cap);
    parser.on_sentence = on_sentence;
    parser.on_ubx = on_ubx;

    /* Longer than the payload buffer: the frame is drained and counted, and
       no part of it reaches the callback. */
    build_ubx(0x01u, 0x07u, payload, (uint16_t)sizeof(payload), frame, sizeof(frame));
    trace_nmea_feed(&parser, frame, sizeof(payload) + 8u);
    assert(cap.ubx_count == 0);
    assert(parser.stats.ubx_frames_ok == 0u);
    assert(parser.stats.ubx_frames_bad == 1u);
    assert(parser.ubx_state == 0u);

    feed_sentence(&parser, "GPGGA,120000.00,1000.0000,N,02000.0000,E,1,06,1.0,100.0,M,,M,,");
    assert(cap.sentence_count == 1);
    assert(parser.stats.sentences_bad == 0u);
    printf("[PASS] test_ubx_oversize_payload_is_rejected\n");
}

static void test_interrupted_sentence_before_ubx_is_dropped(void) {
    TraceNmeaParser parser;
    Capture cap;
    char line[160];
    uint8_t frame[16];
    const uint8_t payload[2] = {0x01u, 0x02u};
    size_t split;

    memset(&cap, 0, sizeof(cap));
    trace_nmea_init(&parser, &cap);
    parser.on_sentence = on_sentence;
    parser.on_ubx = on_ubx;

    /* A sentence cut in half by a UBX frame must not be glued back together
       around it: the stale remainder would otherwise parse as a valid
       sentence carrying the wrong fields. */
    build_sentence("GPGGA,120000.00,1000.0000,N,02000.0000,E,1,06,1.0,100.0,M,,M,,",
                   line, sizeof(line));
    split = 20u;
    trace_nmea_feed(&parser, (const uint8_t *)line, split);
    build_ubx(0x0Au, 0x04u, payload, 2u, frame, sizeof(frame));
    trace_nmea_feed(&parser, frame, 10u);
    trace_nmea_feed(&parser, (const uint8_t *)&line[split], strlen(line) - split);
    feed_text(&parser, "\r\n");

    assert(cap.ubx_count == 1);
    assert(cap.sentence_count == 0);
    assert(parser.stats.sentences_ok == 0u);
    assert(parser.stats.sentences_bad == 0u);

    /* The next whole sentence is unaffected. */
    feed_sentence(&parser, "GPGGA,120000.00,1000.0000,N,02000.0000,E,1,06,1.0,100.0,M,,M,,");
    assert(cap.sentence_count == 1);
    printf("[PASS] test_interrupted_sentence_before_ubx_is_dropped\n");
}

static void test_gga_with_empty_fix_quality_clears_previous_fix(void) {
    TraceNmeaParser parser;
    Capture cap;

    memset(&cap, 0, sizeof(cap));
    trace_nmea_init(&parser, &cap);
    parser.on_sentence = on_sentence;

    feed_sentence(&parser, "GPGGA,120000.00,1000.0000,N,02000.0000,E,1,06,1.0,100.0,M,,M,,");
    assert(cap.last_fix.has_position);
    assert(cap.last_fix.fix_quality == 1u);

    /* Empty quality indicator: the module has no fix, so the earlier position
       must not survive in the accumulated state. */
    feed_sentence(&parser, "GPGGA,120001.00,1000.0000,N,02000.0000,E,,,,,,M,,M,,");
    assert(!cap.last_fix.has_position);
    assert(cap.last_fix.fix_quality == 0u);
    printf("[PASS] test_gga_with_empty_fix_quality_clears_previous_fix\n");
}

static void test_fix_to_point_requires_position_and_time(void) {
    TraceGpsFix fix;
    GpsPoint point;

    memset(&fix, 0, sizeof(fix));
    memset(&point, 0, sizeof(point));
    assert(!trace_gps_fix_to_point(&fix, &point));

    fix.has_position = true;
    assert(!trace_gps_fix_to_point(&fix, &point));

    fix.has_timestamp = true;
    fix.timestamp_unix = 1735689600u;
    fix.lat_e7 = 481173000;
    fix.lon_e7 = 115166667;
    assert(trace_gps_fix_to_point(&fix, &point));
    assert(point.timestamp_unix == 1735689600u);
    assert(point.lat_e7 == 481173000);
    assert(point.lon_e7 == 115166667);
    printf("[PASS] test_fix_to_point_requires_position_and_time\n");
}

static void test_end_to_end_uart_stream(void) {
    TraceNmeaParser parser;
    Capture cap;
    char gga[160];
    char rmc[160];
    char gsa[160];
    char stream[512];

    memset(&cap, 0, sizeof(cap));
    trace_nmea_init(&parser, &cap);
    parser.on_sentence = on_sentence;

    build_sentence("GNGGA,120000.00,4807.0380,N,01131.0000,E,1,09,0.8,512.0,M,46.9,M,,", gga,
                   sizeof(gga));
    build_sentence("GNRMC,120000.00,A,4807.0380,N,01131.0000,E,6.2,84.4,290224,,,A", rmc,
                   sizeof(rmc));
    build_sentence("GNGSA,A,3,01,02,03,04,05,,,,,,,,,2.1,0.9,1.8", gsa, sizeof(gsa));

    snprintf(stream, sizeof(stream), "%s\r\n%s\r\n%s\r\n", gga, rmc, gsa);
    trace_nmea_feed(&parser, (const uint8_t *)stream, strlen(stream));

    assert(cap.sentence_count == 3);
    assert(parser.stats.sentences_ok == 3u);
    assert(parser.stats.sentences_bad == 0u);
    assert(parser.fix.has_position);
    assert(parser.fix.has_timestamp);
    assert(parser.fix.fix_3d);
    assert(parser.fix.timestamp_unix == 1709208000u);
    assert(parser.fix.satellites == 9u);

    GpsPoint point;
    assert(trace_gps_fix_to_point(&parser.fix, &point));
    assert(point.timestamp_unix == 1709208000u);
    printf("[PASS] test_end_to_end_uart_stream\n");
}

int main(void) {
    test_gga_fix_and_metadata();
    test_gga_without_fix_has_no_position();
    test_rmc_timestamp_and_motion();
    test_rmc_void_status_clears_position();
    test_southern_and_western_hemispheres();
    test_leap_day_timestamp();
    test_gsa_sets_3d_fix();
    test_bad_checksum_is_rejected();
    test_missing_checksum_is_rejected();
    test_byte_at_a_time_feed();
    test_talker_variants_are_accepted();
    test_unrelated_sentences_are_ignored_but_valid();
    test_overlong_line_resyncs_on_next_sentence();
    test_ubx_frames_are_framed_and_verified();
    test_ubx_between_sentences_does_not_break_nmea();
    test_ubx_zero_length_payload_is_delivered();
    test_ubx_oversize_payload_is_rejected();
    test_interrupted_sentence_before_ubx_is_dropped();
    test_gga_with_empty_fix_quality_clears_previous_fix();
    test_fix_to_point_requires_position_and_time();
    test_end_to_end_uart_stream();
    printf("All Trace NMEA/UBX parser tests passed.\n");
    return 0;
}
