#ifndef TRACE_NMEA_H
#define TRACE_NMEA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "trace_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Longest NMEA 0183 sentence we keep. GGA/RMC/GSA top out around 80 bytes. */
#define TRACE_NMEA_SENTENCE_MAX 96u
/* Largest UBX payload buffered for the frame callback (NAV-PVT is 92 bytes). */
#define TRACE_UBX_PAYLOAD_MAX 256u
/* HDOP value used when the module does not report one. */
#define TRACE_NMEA_HDOP_UNKNOWN 0xFFu

typedef enum {
    TRACE_NMEA_KIND_GGA = 0, /* fix quality, satellites, HDOP, altitude */
    TRACE_NMEA_KIND_RMC,     /* position, speed, course, UTC date/time */
    TRACE_NMEA_KIND_GSA      /* 2D/3D fix selection */
} TraceNmeaKind;

/*
 * Accumulated navigation state. Each parser owns one, updated in place as
 * sentences arrive; consumers copy it inside their callback.
 */
typedef struct {
    bool has_position;    /* a valid lat/lon has been decoded */
    bool has_timestamp;   /* RMC supplied a UTC date and time */
    bool fix_3d;          /* GSA reports a 3D fix */
    uint8_t fix_quality;  /* GGA quality indicator (0 = no fix) */
    uint8_t satellites;   /* GGA satellites used in the fix */
    uint8_t hdop_x10;     /* HDOP * 10, TRACE_NMEA_HDOP_UNKNOWN when absent */
    int32_t lat_e7;       /* latitude * 1e7 (negative = south) */
    int32_t lon_e7;       /* longitude * 1e7 (negative = west) */
    int16_t altitude_m;   /* GGA mean-sea-level altitude in metres */
    uint16_t speed_cm_s;  /* RMC speed over ground in cm/s */
    uint16_t course_cdeg; /* RMC course over ground in centi-degrees */
    uint32_t timestamp_unix; /* UTC seconds since epoch, 0 when unknown */
} TraceGpsFix;

typedef struct {
    uint32_t sentences_ok;
    uint32_t sentences_bad;
    uint32_t ubx_frames_ok;
    uint32_t ubx_frames_bad;
} TraceNmeaStats;

/*
 * Streaming parser for a mixed u-blox NMEA 0183 + UBX byte stream, as it
 * arrives from the GPS UART at 9600-115200 baud. Bytes may be fed in
 * arbitrary fragments; no buffering assumptions are made about chunk size.
 */
typedef struct {
    TraceGpsFix fix;
    TraceNmeaStats stats;
    void *ctx;
    void (*on_sentence)(void *ctx, const TraceGpsFix *fix, TraceNmeaKind kind);
    void (*on_ubx)(void *ctx, uint8_t msg_class, uint8_t msg_id,
                   const uint8_t *payload, uint16_t len);

    char line[TRACE_NMEA_SENTENCE_MAX];
    size_t line_len;
    bool line_active;
    bool line_overflow;

    uint8_t ubx_state;
    uint8_t ubx_header[4];   /* class, id, payload length (little-endian) */
    uint8_t ubx_header_len;
    uint8_t ubx_cksum[2];    /* CK_A, CK_B */
    uint8_t ubx_cksum_len;
    uint16_t ubx_len;
    uint16_t ubx_pos;
    uint32_t ubx_skip;
    uint8_t ubx_buf[TRACE_UBX_PAYLOAD_MAX];
} TraceNmeaParser;

/* Reset the parser. on_sentence/on_ubx stay NULL until the caller sets them. */
void trace_nmea_init(TraceNmeaParser *parser, void *ctx);

/* Feed raw GPS UART bytes. Safe to call with any chunk length. */
void trace_nmea_feed(TraceNmeaParser *parser, const uint8_t *data, size_t len);

/*
 * Parse one complete `$...*hh` sentence (no line terminator required).
 * Exposed for host tests and for drivers that already do their own framing.
 */
bool trace_nmea_parse_line(TraceNmeaParser *parser, const char *line, size_t len);

/* Copy the current fix into a 12-byte flash sample, when both parts exist. */
bool trace_gps_fix_to_point(const TraceGpsFix *fix, GpsPoint *out);

#ifdef __cplusplus
}
#endif

#endif /* TRACE_NMEA_H */
