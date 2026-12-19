#include "ottd_proto.h"

#include <string.h>

void ottd_writer_init(OttdWriter *w, uint8_t *buf, size_t cap, uint8_t pkt_type) {
    w->buf = buf;
    w->cap = cap;
    w->len = 0;
    w->overflow = false;
    if (buf == NULL || cap < OTTD_HEADER_SIZE) {
        w->overflow = true;
        return;
    }
    w->buf[0] = 0;
    w->buf[1] = 0;
    w->buf[2] = pkt_type;
    w->len = OTTD_HEADER_SIZE;
}

void ottd_write_u8(OttdWriter *w, uint8_t v) {
    if (w->overflow || w->len + 1U > w->cap) {
        w->overflow = true;
        return;
    }
    w->buf[w->len++] = v;
}

void ottd_write_u16(OttdWriter *w, uint16_t v) {
    if (w->overflow || w->len + 2U > w->cap) {
        w->overflow = true;
        return;
    }
    w->buf[w->len++] = (uint8_t)(v & 0xFFU);
    w->buf[w->len++] = (uint8_t)((v >> 8) & 0xFFU);
}

void ottd_write_u32(OttdWriter *w, uint32_t v) {
    if (w->overflow || w->len + 4U > w->cap) {
        w->overflow = true;
        return;
    }
    w->buf[w->len++] = (uint8_t)(v & 0xFFU);
    w->buf[w->len++] = (uint8_t)((v >> 8) & 0xFFU);
    w->buf[w->len++] = (uint8_t)((v >> 16) & 0xFFU);
    w->buf[w->len++] = (uint8_t)((v >> 24) & 0xFFU);
}

void ottd_write_str(OttdWriter *w, const char *s, size_t max_bytes) {
    if (w->overflow) {
        return;
    }
    if (s == NULL) {
        ottd_write_u8(w, 0);
        return;
    }
    size_t slen = strlen(s);
    if (max_bytes > 0 && slen > max_bytes - 1U) {
        w->overflow = true;
        return;
    }
    if (w->len + slen + 1U > w->cap || w->len + slen + 1U > OTTD_MAX_PACKET_SIZE) {
        w->overflow = true;
        return;
    }
    if (slen > 0) {
        memcpy(w->buf + w->len, s, slen);
        w->len += slen;
    }
    w->buf[w->len++] = 0;
}

size_t ottd_writer_finish(OttdWriter *w) {
    if (w->overflow || w->len < OTTD_HEADER_SIZE || w->len > OTTD_MAX_PACKET_SIZE) {
        return 0;
    }
    uint16_t total = (uint16_t)w->len;
    w->buf[0] = (uint8_t)(total & 0xFFU);
    w->buf[1] = (uint8_t)((total >> 8) & 0xFFU);
    return w->len;
}

void ottd_reader_init(OttdReader *r, const uint8_t *payload, size_t payload_len) {
    r->buf = payload;
    r->len = payload_len;
    r->pos = 0;
    r->error = (payload == NULL && payload_len > 0);
}

uint8_t ottd_read_u8(OttdReader *r) {
    if (r->error || r->pos + 1U > r->len) {
        r->error = true;
        return 0;
    }
    return r->buf[r->pos++];
}

uint16_t ottd_read_u16(OttdReader *r) {
    if (r->error || r->pos + 2U > r->len) {
        r->error = true;
        return 0;
    }
    uint16_t v = (uint16_t)r->buf[r->pos]
               | (uint16_t)((uint16_t)r->buf[r->pos + 1U] << 8);
    r->pos += 2U;
    return v;
}

uint32_t ottd_read_u32(OttdReader *r) {
    if (r->error || r->pos + 4U > r->len) {
        r->error = true;
        return 0;
    }
    uint32_t v = (uint32_t)r->buf[r->pos]
               | ((uint32_t)r->buf[r->pos + 1U] << 8)
               | ((uint32_t)r->buf[r->pos + 2U] << 16)
               | ((uint32_t)r->buf[r->pos + 3U] << 24);
    r->pos += 4U;
    return v;
}

uint64_t ottd_read_u64(OttdReader *r) {
    uint64_t lo = (uint64_t)ottd_read_u32(r);
    uint64_t hi = (uint64_t)ottd_read_u32(r);
    return lo | (hi << 32);
}

bool ottd_read_bool(OttdReader *r) {
    return ottd_read_u8(r) != 0;
}

void ottd_read_str(OttdReader *r, char *out, size_t out_cap) {
    if (out != NULL && out_cap > 0) {
        out[0] = '\0';
    }
    if (r->error) {
        return;
    }
    size_t i = 0;
    while (r->pos < r->len) {
        uint8_t ch = r->buf[r->pos++];
        if (ch == 0) {
            if (out != NULL && out_cap > 0) {
                size_t end = (i < out_cap) ? i : (out_cap - 1U);
                out[end] = '\0';
            }
            return;
        }
        if (out != NULL && out_cap > 1U && i < out_cap - 1U) {
            out[i] = (char)ch;
        }
        i++;
    }
    /* Missing NUL terminator */
    r->error = true;
}

/* ---------- Builders ---------- */

size_t ottd_build_join(uint8_t *out, size_t cap, const char *password,
                       const char *app_name, const char *app_version) {
    OttdWriter w;
    ottd_writer_init(&w, out, cap, (uint8_t)OTTD_PKT_ADMIN_JOIN);
    ottd_write_str(&w, password ? password : "", 33U);
    ottd_write_str(&w, app_name ? app_name : "openttd-mcp", 33U);
    ottd_write_str(&w, app_version ? app_version : "1.0.0", 33U);
    return ottd_writer_finish(&w);
}

size_t ottd_build_quit(uint8_t *out, size_t cap) {
    OttdWriter w;
    ottd_writer_init(&w, out, cap, (uint8_t)OTTD_PKT_ADMIN_QUIT);
    return ottd_writer_finish(&w);
}

size_t ottd_build_update_freq(uint8_t *out, size_t cap,
                              OttdUpdateType type, OttdUpdateFreq freq) {
    /* OpenTTD wire quirk: UPDATE_FREQUENCY encodes both fields as uint16_t */
    OttdWriter w;
    ottd_writer_init(&w, out, cap, (uint8_t)OTTD_PKT_ADMIN_UPDATE_FREQUENCY);
    ottd_write_u16(&w, (uint16_t)type);
    ottd_write_u16(&w, (uint16_t)(1U << (unsigned)freq));
    return ottd_writer_finish(&w);
}

size_t ottd_build_poll(uint8_t *out, size_t cap, OttdUpdateType type, uint32_t id) {
    /* OpenTTD wire quirk: POLL encodes type as uint8_t */
    OttdWriter w;
    ottd_writer_init(&w, out, cap, (uint8_t)OTTD_PKT_ADMIN_POLL);
    ottd_write_u8(&w, (uint8_t)type);
    ottd_write_u32(&w, id);
    return ottd_writer_finish(&w);
}

size_t ottd_build_chat(uint8_t *out, size_t cap, OttdNetworkAction action,
                       OttdChatDest dest, uint32_t dest_id, const char *msg) {
    OttdWriter w;
    ottd_writer_init(&w, out, cap, (uint8_t)OTTD_PKT_ADMIN_CHAT);
    ottd_write_u8(&w, (uint8_t)action);
    ottd_write_u8(&w, (uint8_t)dest);
    ottd_write_u32(&w, dest_id);
    ottd_write_str(&w, msg ? msg : "", OTTD_MAX_CHAT_LEN);
    return ottd_writer_finish(&w);
}

size_t ottd_build_rcon(uint8_t *out, size_t cap, const char *cmd) {
    OttdWriter w;
    ottd_writer_init(&w, out, cap, (uint8_t)OTTD_PKT_ADMIN_RCON);
    ottd_write_str(&w, cmd ? cmd : "", OTTD_MAX_RCON_LEN);
    return ottd_writer_finish(&w);
}

size_t ottd_build_gamescript(uint8_t *out, size_t cap, const char *json) {
    OttdWriter w;
    ottd_writer_init(&w, out, cap, (uint8_t)OTTD_PKT_ADMIN_GAMESCRIPT);
    ottd_write_str(&w, json ? json : "{}", OTTD_MAX_GS_JSON_LEN);
    return ottd_writer_finish(&w);
}

size_t ottd_build_ping(uint8_t *out, size_t cap, uint32_t value) {
    OttdWriter w;
    ottd_writer_init(&w, out, cap, (uint8_t)OTTD_PKT_ADMIN_PING);
    ottd_write_u32(&w, value);
    return ottd_writer_finish(&w);
}

/* ---------- Parsers ---------- */

bool ottd_parse_protocol(const uint8_t *p, size_t len, OttdProtocolInfo *out) {
    if (out == NULL) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    OttdReader r;
    ottd_reader_init(&r, p, len);
    out->protocol_version = ottd_read_u8(&r);
    while (!r.error && ottd_read_bool(&r)) {
        uint16_t type = ottd_read_u16(&r);
        uint16_t freqs = ottd_read_u16(&r);
        if (type < OTTD_UPDATE_END) {
            out->supported_freqs[type] = freqs;
        }
    }
    return !r.error;
}

bool ottd_parse_welcome(const uint8_t *p, size_t len, OttdWelcomeInfo *out) {
    if (out == NULL) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    OttdReader r;
    ottd_reader_init(&r, p, len);
    ottd_read_str(&r, out->server_name, sizeof(out->server_name));
    ottd_read_str(&r, out->version, sizeof(out->version));
    out->dedicated = ottd_read_bool(&r);
    ottd_read_str(&r, out->map_name, sizeof(out->map_name));
    out->seed = ottd_read_u32(&r);
    out->landscape = ottd_read_u8(&r);
    out->start_date = ottd_read_u32(&r);
    out->map_x = ottd_read_u16(&r);
    out->map_y = ottd_read_u16(&r);
    return !r.error;
}

bool ottd_parse_date(const uint8_t *p, size_t len, uint32_t *out_date) {
    if (out_date == NULL) {
        return false;
    }
    OttdReader r;
    ottd_reader_init(&r, p, len);
    *out_date = ottd_read_u32(&r);
    return !r.error;
}

bool ottd_parse_client_info(const uint8_t *p, size_t len, OttdClientInfo *out) {
    if (out == NULL) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    OttdReader r;
    ottd_reader_init(&r, p, len);
    out->client_id = ottd_read_u32(&r);
    ottd_read_str(&r, out->address, sizeof(out->address));
    ottd_read_str(&r, out->name, sizeof(out->name));
    out->lang = ottd_read_u8(&r);
    out->join_date = ottd_read_u32(&r);
    out->company_id = ottd_read_u8(&r);
    out->active = !r.error;
    return !r.error;
}

bool ottd_parse_client_update(const uint8_t *p, size_t len,
                              uint32_t *cid, char *name, size_t name_cap, uint8_t *comp) {
    OttdReader r;
    ottd_reader_init(&r, p, len);
    uint32_t id = ottd_read_u32(&r);
    ottd_read_str(&r, name, name_cap);
    uint8_t company = ottd_read_u8(&r);
    if (r.error) {
        return false;
    }
    if (cid) *cid = id;
    if (comp) *comp = company;
    return true;
}

bool ottd_parse_company_info(const uint8_t *p, size_t len, OttdCompanyState *out) {
    if (out == NULL) {
        return false;
    }
    OttdReader r;
    ottd_reader_init(&r, p, len);
    uint8_t id = ottd_read_u8(&r);
    char name[OTTD_MAX_NAME_LEN];
    char mgr[OTTD_MAX_NAME_LEN];
    ottd_read_str(&r, name, sizeof(name));
    ottd_read_str(&r, mgr, sizeof(mgr));
    uint8_t colour = ottd_read_u8(&r);
    bool prot = ottd_read_bool(&r);
    uint32_t year = ottd_read_u32(&r);
    bool is_ai = ottd_read_bool(&r);
    if (r.error) {
        return false;
    }
    out->active = true;
    out->company_id = id;
    memcpy(out->name, name, sizeof(out->name));
    memcpy(out->manager, mgr, sizeof(out->manager));
    out->colour = colour;
    out->password_protected = prot;
    out->inaugurated_year = year;
    out->is_ai = is_ai;
    return true;
}

bool ottd_parse_company_update(const uint8_t *p, size_t len, OttdCompanyState *out) {
    if (out == NULL) {
        return false;
    }
    OttdReader r;
    ottd_reader_init(&r, p, len);
    uint8_t id = ottd_read_u8(&r);
    char name[OTTD_MAX_NAME_LEN];
    char mgr[OTTD_MAX_NAME_LEN];
    ottd_read_str(&r, name, sizeof(name));
    ottd_read_str(&r, mgr, sizeof(mgr));
    uint8_t colour = ottd_read_u8(&r);
    bool prot = ottd_read_bool(&r);
    uint8_t q_bank = ottd_read_u8(&r);
    uint8_t shares[4];
    for (size_t i = 0; i < 4; i++) {
        shares[i] = ottd_read_u8(&r);
    }
    if (r.error) {
        return false;
    }
    out->active = true;
    out->company_id = id;
    memcpy(out->name, name, sizeof(out->name));
    memcpy(out->manager, mgr, sizeof(out->manager));
    out->colour = colour;
    out->password_protected = prot;
    out->quarters_bankruptcy = q_bank;
    memcpy(out->share_owners, shares, 4);
    return true;
}

bool ottd_parse_company_economy(const uint8_t *p, size_t len, OttdCompanyState *out) {
    if (out == NULL) {
        return false;
    }
    OttdReader r;
    ottd_reader_init(&r, p, len);
    uint8_t id = ottd_read_u8(&r);
    int64_t money = (int64_t)ottd_read_u64(&r);
    int64_t loan = (int64_t)ottd_read_u64(&r);
    int64_t income = (int64_t)ottd_read_u64(&r);
    uint16_t deliv_cur = ottd_read_u16(&r);
    int64_t val_lq = (int64_t)ottd_read_u64(&r);
    uint16_t perf_lq = ottd_read_u16(&r);
    uint16_t deliv_lq = ottd_read_u16(&r);
    int64_t val_pq = (int64_t)ottd_read_u64(&r);
    uint16_t perf_pq = ottd_read_u16(&r);
    uint16_t deliv_pq = ottd_read_u16(&r);
    if (r.error) {
        return false;
    }
    out->active = true;
    out->company_id = id;
    out->has_economy = true;
    out->money = money;
    out->loan = loan;
    out->income = income;
    out->delivered_cargo_cur = deliv_cur;
    out->value_last_q = val_lq;
    out->perf_last_q = perf_lq;
    out->delivered_cargo_last_q = deliv_lq;
    out->value_prev_q = val_pq;
    out->perf_prev_q = perf_pq;
    out->delivered_cargo_prev_q = deliv_pq;
    return true;
}

bool ottd_parse_company_stats(const uint8_t *p, size_t len, OttdCompanyState *out) {
    if (out == NULL) {
        return false;
    }
    OttdReader r;
    ottd_reader_init(&r, p, len);
    uint8_t id = ottd_read_u8(&r);
    uint16_t trains = ottd_read_u16(&r);
    uint16_t lorries = ottd_read_u16(&r);
    uint16_t buses = ottd_read_u16(&r);
    uint16_t planes = ottd_read_u16(&r);
    uint16_t ships = ottd_read_u16(&r);
    uint16_t t_st = ottd_read_u16(&r);
    uint16_t l_st = ottd_read_u16(&r);
    uint16_t b_st = ottd_read_u16(&r);
    uint16_t air = ottd_read_u16(&r);
    uint16_t harb = ottd_read_u16(&r);
    if (r.error) {
        return false;
    }
    out->active = true;
    out->company_id = id;
    out->has_stats = true;
    out->trains = trains;
    out->lorries = lorries;
    out->buses = buses;
    out->planes = planes;
    out->ships = ships;
    out->train_stations = t_st;
    out->lorry_stations = l_st;
    out->bus_stops = b_st;
    out->airports = air;
    out->harbours = harb;
    return true;
}

bool ottd_parse_chat(const uint8_t *p, size_t len, OttdChatMsg *out) {
    if (out == NULL) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    OttdReader r;
    ottd_reader_init(&r, p, len);
    out->action = ottd_read_u8(&r);
    out->dest_type = ottd_read_u8(&r);
    out->client_id = ottd_read_u32(&r);
    ottd_read_str(&r, out->message, sizeof(out->message));
    if (r.pos + 8U <= r.len) {
        out->money = (int64_t)ottd_read_u64(&r);
    }
    return !r.error;
}

bool ottd_parse_console(const uint8_t *p, size_t len, OttdConsoleMsg *out) {
    if (out == NULL) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    OttdReader r;
    ottd_reader_init(&r, p, len);
    ottd_read_str(&r, out->origin, sizeof(out->origin));
    ottd_read_str(&r, out->text, sizeof(out->text));
    return !r.error;
}

bool ottd_parse_rcon(const uint8_t *p, size_t len, OttdRconLine *out) {
    if (out == NULL) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    OttdReader r;
    ottd_reader_init(&r, p, len);
    out->colour = ottd_read_u16(&r);
    ottd_read_str(&r, out->output, sizeof(out->output));
    return !r.error;
}

bool ottd_parse_rcon_end(const uint8_t *p, size_t len, char *cmd_out, size_t cmd_cap) {
    OttdReader r;
    ottd_reader_init(&r, p, len);
    ottd_read_str(&r, cmd_out, cmd_cap);
    return !r.error;
}

bool ottd_parse_gamescript(const uint8_t *p, size_t len, char *json_out, size_t json_cap) {
    OttdReader r;
    ottd_reader_init(&r, p, len);
    ottd_read_str(&r, json_out, json_cap);
    return !r.error;
}

bool ottd_parse_pong(const uint8_t *p, size_t len, uint32_t *value_out) {
    if (value_out == NULL) {
        return false;
    }
    OttdReader r;
    ottd_reader_init(&r, p, len);
    *value_out = ottd_read_u32(&r);
    return !r.error;
}

bool ottd_parse_error(const uint8_t *p, size_t len, uint8_t *err_code) {
    if (err_code == NULL) {
        return false;
    }
    OttdReader r;
    ottd_reader_init(&r, p, len);
    *err_code = ottd_read_u8(&r);
    return !r.error;
}

/* OpenTTD proleptic Gregorian calendar conversion (day 0 = 0000-01-01) */
static bool is_leap_year(int y) {
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

OttdYMD ottd_date_to_ymd(uint32_t days) {
    static const uint8_t mdays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    uint32_t rem = days;
    uint32_t yr = 0;

    yr += 400U * (rem / 146097U);
    rem %= 146097U;

    while (1) {
        uint32_t dy = is_leap_year((int)yr) ? 366U : 365U;
        if (rem < dy) {
            break;
        }
        rem -= dy;
        yr++;
    }

    int m = 0;
    while (m < 12) {
        uint32_t dm = mdays[m];
        if (m == 1 && is_leap_year((int)yr)) {
            dm = 29U;
        }
        if (rem < dm) {
            break;
        }
        rem -= dm;
        m++;
    }

    OttdYMD res;
    res.year = (int)yr;
    res.month = m + 1;
    res.day = (int)rem + 1;
    return res;
}

const char *ottd_landscape_name(uint8_t landscape) {
    switch (landscape) {
        case 0: return "temperate";
        case 1: return "sub-arctic";
        case 2: return "sub-tropical";
        case 3: return "toyland";
        default: return "unknown";
    }
}

const char *ottd_error_name(uint8_t code) {
    switch (code) {
        case 0: return "GENERAL";
        case 1: return "DESYNC";
        case 2: return "SAVEGAME_FAILED";
        case 3: return "CONNECTION_LOST";
        case 4: return "ILLEGAL_PACKET";
        case 5: return "NEWGRF_MISMATCH";
        case 6: return "NOT_AUTHORIZED";
        case 7: return "NOT_EXPECTED";
        case 8: return "WRONG_REVISION";
        case 9: return "NAME_IN_USE";
        case 10: return "WRONG_PASSWORD";
        case 11: return "COMPANY_MISMATCH";
        case 12: return "KICKED";
        case 13: return "CHEATER";
        case 14: return "FULL";
        default: return "UNKNOWN_ERROR";
    }
}
