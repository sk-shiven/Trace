#include "nmea.h"
#include <string.h>

#define TRACE_UBX_SYNC1 0xB5u
#define TRACE_UBX_SYNC2 0x62u

typedef struct {
    const char *p;
    size_t len;
} NmeaField;

static int64_t days_from_civil(int y, int m, int d) {
    int64_t era;
    int64_t yoe;
    int64_t doy;
    int64_t doe;

    y -= (m <= 2) ? 1 : 0;
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = (int64_t)y - era * 400;
    doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static bool hex_digit(char c, uint8_t *out) {
    if (c >= '0' && c <= '9') {
        *out = (uint8_t)(c - '0');
        return true;
    }
    if (c >= 'A' && c <= 'F') {
        *out = (uint8_t)(c - 'A' + 10);
        return true;
    }
    if (c >= 'a' && c <= 'f') {
        *out = (uint8_t)(c - 'a' + 10);
        return true;
    }
    return false;
}

static uint32_t pow10_u32(uint8_t exp) {
    uint32_t v = 1u;
    for (uint8_t i = 0; i < exp; i++) {
        v *= 10u;
    }
    return v;
}

static bool field_at(const char *body, size_t body_len, unsigned index,
                     NmeaField *out) {
    size_t start = 0u;
    unsigned seen = 0u;

    for (size_t i = 0u; i <= body_len; i++) {
        if (i == body_len || body[i] == ',') {
            if (seen == index) {
                out->p = &body[start];
                out->len = i - start;
                return true;
            }
            seen++;
            start = i + 1u;
        }
    }
    return false;
}

/*
 * Parse a decimal field into a scaled integer. `1.25` with scale 100 gives 125.
 * Empty fields and fields with a stray character fail, which is what the NMEA
 * spec's "no data" fields look like.
 */
static bool parse_decimal(const NmeaField *f, int64_t *out_scaled,
                          uint32_t *out_scale) {
    size_t i = 0u;
    bool negative = false;
    bool seen_digit = false;
    int64_t value = 0;
    uint32_t frac = 0u;
    bool in_fraction = false;

    if (f->len == 0u) {
        return false;
    }
    if (f->p[0] == '-' || f->p[0] == '+') {
        negative = (f->p[0] == '-');
        i = 1u;
    }
    for (; i < f->len; i++) {
        char c = f->p[i];
        if (c == '.') {
            if (in_fraction) {
                return false;
            }
            in_fraction = true;
            continue;
        }
        if (c < '0' || c > '9') {
            return false;
        }
        seen_digit = true;
        if (in_fraction) {
            if (frac < 7u) {
                value = value * 10 + (int64_t)(c - '0');
                frac++;
            }
        } else {
            if (value > 1000000000) {
                return false; /* keep the int64 arithmetic bounded */
            }
            value = value * 10 + (int64_t)(c - '0');
        }
    }
    if (!seen_digit) {
        return false;
    }
    *out_scaled = negative ? -value : value;
    *out_scale = pow10_u32((uint8_t)frac);
    return true;
}

/* ddmm.mmmm / dddmm.mmmm degrees-minutes field into 1e-7 degrees. */
static bool parse_coord(const NmeaField *f, char hemisphere, int32_t *out_e7) {
    int64_t scaled = 0;
    uint32_t scale = 1u;
    int64_t deg;
    int64_t rem;
    int64_t e7;

    if (!parse_decimal(f, &scaled, &scale) || scaled < 0) {
        return false;
    }
    if (hemisphere != 'N' && hemisphere != 'S' && hemisphere != 'E' &&
        hemisphere != 'W') {
        return false;
    }

    deg = scaled / ((int64_t)100 * (int64_t)scale);
    rem = scaled - deg * (int64_t)100 * (int64_t)scale;
    if (rem >= (int64_t)60 * (int64_t)scale) {
        return false; /* minutes field out of range */
    }
    if (deg > 180) {
        return false;
    }

    e7 = deg * 10000000 + (rem * 10000000 + (int64_t)30 * (int64_t)scale) /
                              ((int64_t)60 * (int64_t)scale);
    if (hemisphere == 'S' || hemisphere == 'W') {
        e7 = -e7;
    }
    *out_e7 = (int32_t)e7;
    return true;
}

static bool parse_two_digits(const char *p, size_t len, size_t at, int *out) {
    if (at + 2u > len || p[at] < '0' || p[at] > '9' || p[at + 1u] < '0' ||
        p[at + 1u] > '9') {
        return false;
    }
    *out = (p[at] - '0') * 10 + (p[at + 1u] - '0');
    return true;
}

/* hhmmss(.ss) -> seconds of day. Sub-second digits are dropped. */
static bool parse_utc_time(const NmeaField *f, int *out_h, int *out_m,
                           int *out_s) {
    int h = 0;
    int m = 0;
    int s = 0;

    if (f->len < 6u) {
        return false;
    }
    if (!parse_two_digits(f->p, f->len, 0u, &h) ||
        !parse_two_digits(f->p, f->len, 2u, &m) ||
        !parse_two_digits(f->p, f->len, 4u, &s)) {
        return false;
    }
    if (h > 23 || m > 59 || s > 60) {
        return false;
    }
    *out_h = h;
    *out_m = m;
    *out_s = s;
    return true;
}

/* ddmmyy -> full year (NMEA carries two digits; u-blox modules are post-2000). */
static bool parse_utc_date(const NmeaField *f, int *out_y, int *out_m,
                           int *out_d) {
    int d = 0;
    int m = 0;
    int y = 0;

    if (f->len < 6u) {
        return false;
    }
    if (!parse_two_digits(f->p, f->len, 0u, &d) ||
        !parse_two_digits(f->p, f->len, 2u, &m) ||
        !parse_two_digits(f->p, f->len, 4u, &y)) {
        return false;
    }
    if (d < 1 || d > 31 || m < 1 || m > 12) {
        return false;
    }
    *out_y = 2000 + y;
    *out_m = m;
    *out_d = d;
    return true;
}

static void handle_gga(TraceNmeaParser *parser, const char *body, size_t len) {
    NmeaField f;
    int64_t scaled = 0;
    uint32_t scale = 1u;
    char ns = 'N';
    char ew = 'E';

    if (field_at(body, len, 5u, &f) && f.len == 1u && f.p[0] >= '0' &&
        f.p[0] <= '8') {
        parser->fix.fix_quality = (uint8_t)(f.p[0] - '0');
    } else {
        /* An empty or invalid quality indicator means this sentence reports
           no fix, so an earlier one must not keep a stale position alive. */
        parser->fix.fix_quality = 0u;
    }

    NmeaField lat_field;
    NmeaField ns_field;
    NmeaField lon_field;
    NmeaField ew_field;
    bool positioned = false;

    if (field_at(body, len, 1u, &lat_field) &&
        field_at(body, len, 2u, &ns_field) &&
        field_at(body, len, 3u, &lon_field) &&
        field_at(body, len, 4u, &ew_field) && ns_field.len == 1u &&
        ew_field.len == 1u) {
        ns = ns_field.p[0];
        ew = ew_field.p[0];
        if (parse_coord(&lat_field, ns, &parser->fix.lat_e7) &&
            parse_coord(&lon_field, ew, &parser->fix.lon_e7)) {
            positioned = true;
        }
    }
    parser->fix.has_position = positioned && parser->fix.fix_quality > 0u;

    if (field_at(body, len, 6u, &f) && parse_decimal(&f, &scaled, &scale) &&
        scaled >= 0 && scaled <= 99) {
        parser->fix.satellites = (uint8_t)scaled;
    }
    if (field_at(body, len, 7u, &f) && parse_decimal(&f, &scaled, &scale) &&
        scaled >= 0) {
        int64_t hdop_x10 = (scaled * 10 + (int64_t)(scale / 2u)) / (int64_t)scale;
        parser->fix.hdop_x10 = hdop_x10 > 99 ? 99u : (uint8_t)hdop_x10;
    }
    if (field_at(body, len, 8u, &f) && parse_decimal(&f, &scaled, &scale)) {
        int64_t metres = (scaled >= 0)
                             ? (scaled + (int64_t)(scale / 2u)) / (int64_t)scale
                             : (scaled - (int64_t)(scale / 2u)) / (int64_t)scale;
        if (metres > 32767) {
            metres = 32767;
        } else if (metres < -32768) {
            metres = -32768;
        }
        parser->fix.altitude_m = (int16_t)metres;
    }
}

static void handle_rmc(TraceNmeaParser *parser, const char *body, size_t len) {
    NmeaField f;
    NmeaField status;
    int64_t scaled = 0;
    uint32_t scale = 1u;
    bool active = false;

    if (field_at(body, len, 1u, &status) && status.len == 1u &&
        status.p[0] == 'A') {
        active = true;
    }

    if (active) {
        NmeaField lat_field;
        NmeaField ns_field;
        NmeaField lon_field;
        NmeaField ew_field;
        if (field_at(body, len, 2u, &lat_field) &&
            field_at(body, len, 3u, &ns_field) &&
            field_at(body, len, 4u, &lon_field) &&
            field_at(body, len, 5u, &ew_field) && ns_field.len == 1u &&
            ew_field.len == 1u) {
            if (parse_coord(&lat_field, ns_field.p[0], &parser->fix.lat_e7) &&
                parse_coord(&lon_field, ew_field.p[0], &parser->fix.lon_e7)) {
                parser->fix.has_position = true;
            }
        }
    } else {
        parser->fix.has_position = false;
    }

    if (field_at(body, len, 6u, &f) && parse_decimal(&f, &scaled, &scale) &&
        scaled >= 0) {
        /* 1 knot = 51.44444 cm/s */
        int64_t cm_s = (scaled * 5144444 + (int64_t)50000 * (int64_t)scale) /
                       ((int64_t)100000 * (int64_t)scale);
        parser->fix.speed_cm_s = cm_s > 65535 ? 65535u : (uint16_t)cm_s;
    }
    if (field_at(body, len, 7u, &f) && parse_decimal(&f, &scaled, &scale) &&
        scaled >= 0) {
        int64_t cdeg = (scaled * 100 + (int64_t)(scale / 2u)) / (int64_t)scale;
        if (cdeg > 36000) {
            cdeg = 36000;
        }
        parser->fix.course_cdeg = (uint16_t)cdeg;
    }

    if (active && field_at(body, len, 0u, &f)) {
        int h = 0;
        int m = 0;
        int s = 0;
        int day = 0;
        int month = 0;
        int year = 0;
        NmeaField date_field;
        if (parse_utc_time(&f, &h, &m, &s) &&
            field_at(body, len, 8u, &date_field) &&
            parse_utc_date(&date_field, &year, &month, &day)) {
            int64_t days = days_from_civil(year, month, day);
            int64_t unix_s = days * 86400 + (int64_t)h * 3600 +
                             (int64_t)m * 60 + (int64_t)s;
            if (unix_s > 0 && unix_s <= 4294967295LL) {
                parser->fix.timestamp_unix = (uint32_t)unix_s;
                parser->fix.has_timestamp = true;
            }
        }
    }
}

static void handle_gsa(TraceNmeaParser *parser, const char *body, size_t len) {
    NmeaField f;

    if (field_at(body, len, 1u, &f) && f.len == 1u) {
        parser->fix.fix_3d = (f.p[0] == '3');
    }
}

void trace_nmea_init(TraceNmeaParser *parser, void *ctx) {
    if (!parser) {
        return;
    }
    memset(parser, 0, sizeof(*parser));
    parser->ctx = ctx;
    parser->fix.hdop_x10 = TRACE_NMEA_HDOP_UNKNOWN;
}

static bool sentence_checksum_ok(const char *line, size_t len, size_t start,
                                 size_t star) {
    uint8_t want_hi = 0u;
    uint8_t want_lo = 0u;
    uint8_t checksum = 0u;

    if (star + 3u > len) {
        return false;
    }
    if (!hex_digit(line[star + 1u], &want_hi) ||
        !hex_digit(line[star + 2u], &want_lo)) {
        return false;
    }
    for (size_t i = start; i < star; i++) {
        checksum ^= (uint8_t)line[i];
    }
    return checksum == (uint8_t)((want_hi << 4) | want_lo);
}

bool trace_nmea_parse_line(TraceNmeaParser *parser, const char *line, size_t len) {
    size_t start = 0u;
    size_t star = 0u;
    size_t addr_end = 0u;
    bool found_star = false;

    if (!parser || !line || len < 8u) {
        return false;
    }
    if (line[0] == '$') {
        start = 1u;
    }
    for (size_t i = start; i < len; i++) {
        if (line[i] == '*') {
            star = i;
            found_star = true;
            break;
        }
    }
    if (!found_star || !sentence_checksum_ok(line, len, start, star)) {
        parser->stats.sentences_bad++;
        return false;
    }

    for (size_t i = start; i < star; i++) {
        if (line[i] == ',') {
            addr_end = i;
            break;
        }
    }
    if (addr_end < start + 3u) {
        parser->stats.sentences_bad++;
        return false;
    }

    const char *kind = &line[addr_end - 3u];
    const char *body = &line[addr_end + 1u];
    size_t body_len = star - addr_end - 1u;
    TraceNmeaKind parsed_kind;

    if (memcmp(kind, "GGA", 3u) == 0) {
        parsed_kind = TRACE_NMEA_KIND_GGA;
        handle_gga(parser, body, body_len);
    } else if (memcmp(kind, "RMC", 3u) == 0) {
        parsed_kind = TRACE_NMEA_KIND_RMC;
        handle_rmc(parser, body, body_len);
    } else if (memcmp(kind, "GSA", 3u) == 0) {
        parsed_kind = TRACE_NMEA_KIND_GSA;
        handle_gsa(parser, body, body_len);
    } else {
        /* GSV, VTG, GLL, ZDA and friends are valid but not tracked here. */
        parser->stats.sentences_ok++;
        return true;
    }

    parser->stats.sentences_ok++;
    if (parser->on_sentence) {
        parser->on_sentence(parser->ctx, &parser->fix, parsed_kind);
    }
    return true;
}

static void ubx_reset(TraceNmeaParser *parser) {
    parser->ubx_state = 0u;
    parser->ubx_header_len = 0u;
    parser->ubx_cksum_len = 0u;
    parser->ubx_len = 0u;
    parser->ubx_pos = 0u;
    parser->ubx_skip = 0u;
}

static void ubx_deliver(TraceNmeaParser *parser) {
    uint8_t ck_a = 0u;
    uint8_t ck_b = 0u;

    for (size_t i = 0u; i < 4u; i++) {
        ck_a = (uint8_t)(ck_a + parser->ubx_header[i]);
        ck_b = (uint8_t)(ck_b + ck_a);
    }
    for (size_t i = 0u; i < (size_t)parser->ubx_len; i++) {
        ck_a = (uint8_t)(ck_a + parser->ubx_buf[i]);
        ck_b = (uint8_t)(ck_b + ck_a);
    }
    if (ck_a != parser->ubx_cksum[0] || ck_b != parser->ubx_cksum[1]) {
        parser->stats.ubx_frames_bad++;
        ubx_reset(parser);
        return;
    }

    parser->stats.ubx_frames_ok++;
    if (parser->on_ubx) {
        parser->on_ubx(parser->ctx, parser->ubx_header[0], parser->ubx_header[1],
                       parser->ubx_buf, parser->ubx_len);
    }
    ubx_reset(parser);
}

static void ubx_feed(TraceNmeaParser *parser, uint8_t byte) {
    switch (parser->ubx_state) {
    case 1u: /* the byte after 0xB5 must be 0x62 */
        if (byte == TRACE_UBX_SYNC2) {
            parser->ubx_state = 2u;
            parser->ubx_header_len = 0u;
            /* The frame cut the sentence short; its remainder must not be
               stitched onto the next one. */
            parser->line_active = false;
            parser->line_len = 0u;
            parser->line_overflow = false;
        } else {
            parser->stats.ubx_frames_bad++;
            ubx_reset(parser);
        }
        break;

    case 2u: /* class, id, length low, length high */
        parser->ubx_header[parser->ubx_header_len++] = byte;
        if (parser->ubx_header_len == 4u) {
            parser->ubx_len = (uint16_t)((uint16_t)parser->ubx_header[2] |
                                         ((uint16_t)parser->ubx_header[3] << 8));
            parser->ubx_pos = 0u;
            parser->ubx_skip = 0u;
            if (parser->ubx_len > TRACE_UBX_PAYLOAD_MAX) {
                parser->ubx_state = 5u;
            } else if (parser->ubx_len == 0u) {
                /* No payload: the checksum follows the header directly. */
                parser->ubx_cksum_len = 0u;
                parser->ubx_state = 4u;
            } else {
                parser->ubx_state = 3u;
            }
        }
        break;

    case 3u: /* payload */
        if (parser->ubx_pos >= TRACE_UBX_PAYLOAD_MAX) {
            /* Cannot happen for a frame that passed the length check above;
               drop it rather than write past the buffer. */
            parser->stats.ubx_frames_bad++;
            ubx_reset(parser);
            break;
        }
        parser->ubx_buf[parser->ubx_pos++] = byte;
        if (parser->ubx_pos == parser->ubx_len) {
            parser->ubx_cksum_len = 0u;
            parser->ubx_state = 4u;
        }
        break;

    case 4u: /* CK_A then CK_B */
        parser->ubx_cksum[parser->ubx_cksum_len++] = byte;
        if (parser->ubx_cksum_len == 2u) {
            ubx_deliver(parser);
        }
        break;

    case 5u: /* oversize frame: drain payload + checksum, then report it */
        parser->ubx_skip++;
        if (parser->ubx_skip >= (uint32_t)parser->ubx_len + 2u) {
            parser->stats.ubx_frames_bad++;
            ubx_reset(parser);
        }
        break;

    default:
        ubx_reset(parser);
        break;
    }
}

void trace_nmea_feed(TraceNmeaParser *parser, const uint8_t *data, size_t len) {
    if (!parser || !data) {
        return;
    }
    for (size_t i = 0u; i < len; i++) {
        uint8_t byte = data[i];

        if (parser->ubx_state != 0u) {
            ubx_feed(parser, byte);
            continue;
        }
        if (byte == TRACE_UBX_SYNC1) {
            parser->ubx_state = 1u;
            continue;
        }
        if (byte == (uint8_t)'$') {
            parser->line_active = true;
            parser->line_len = 0u;
            parser->line_overflow = false;
            continue;
        }
        if (!parser->line_active) {
            continue;
        }
        if (byte == (uint8_t)'\r' || byte == (uint8_t)'\n') {
            if (!parser->line_overflow) {
                (void)trace_nmea_parse_line(parser, parser->line, parser->line_len);
            } else {
                parser->stats.sentences_bad++;
            }
            parser->line_active = false;
            parser->line_len = 0u;
            parser->line_overflow = false;
            continue;
        }
        if (parser->line_len + 1u >= sizeof(parser->line)) {
            parser->line_overflow = true;
            continue;
        }
        parser->line[parser->line_len++] = (char)byte;
    }
}

bool trace_gps_fix_to_point(const TraceGpsFix *fix, GpsPoint *out) {
    if (!fix || !out || !fix->has_position || !fix->has_timestamp) {
        return false;
    }
    out->timestamp_unix = fix->timestamp_unix;
    out->lat_e7 = fix->lat_e7;
    out->lon_e7 = fix->lon_e7;
    return true;
}
