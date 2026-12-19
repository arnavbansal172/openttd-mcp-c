#ifndef OTTD_PROTO_H
#define OTTD_PROTO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * OpenTTD Admin Network Protocol (binary TCP, little-endian).
 * Default port: 3977.
 * Framing: [uint16_t total_len (LE, incl. these 2 bytes)][uint8_t type][payload...]
 * Strings: NUL-terminated UTF-8.
 * Reference: OpenTTD src/network/core/tcp_admin.h & docs/admin_network.md
 */

#define OTTD_DEFAULT_HOST           "127.0.0.1"
#define OTTD_DEFAULT_PORT           3977
#define OTTD_MAX_PACKET_SIZE        1460U
#define OTTD_HEADER_SIZE            3U
#define OTTD_MAX_STR_LEN            512U
#define OTTD_MAX_RCON_LEN           500U
#define OTTD_MAX_CHAT_LEN           900U
#define OTTD_MAX_GS_JSON_LEN        1450U
#define OTTD_MAX_NAME_LEN           64U
#define OTTD_MAX_ADDR_LEN           64U
#define OTTD_MAX_CLIENTS            32U
#define OTTD_MAX_COMPANIES          16U
#define OTTD_COMPANY_SPECTATOR      255U
#define OTTD_POLL_ALL               0xFFFFFFFFU

/* PacketAdminType values (must match OpenTTD enum order) */
typedef enum {
    OTTD_PKT_ADMIN_JOIN               = 0,
    OTTD_PKT_ADMIN_QUIT               = 1,
    OTTD_PKT_ADMIN_UPDATE_FREQUENCY   = 2,
    OTTD_PKT_ADMIN_POLL               = 3,
    OTTD_PKT_ADMIN_CHAT               = 4,
    OTTD_PKT_ADMIN_RCON               = 5,
    OTTD_PKT_ADMIN_GAMESCRIPT         = 6,
    OTTD_PKT_ADMIN_PING               = 7,
    OTTD_PKT_ADMIN_EXTERNAL_CHAT      = 8,
    OTTD_PKT_ADMIN_JOIN_SECURE        = 9,
    OTTD_PKT_ADMIN_AUTH_RESPONSE      = 10,

    OTTD_PKT_SERVER_FULL              = 100,
    OTTD_PKT_SERVER_BANNED            = 101,
    OTTD_PKT_SERVER_ERROR             = 102,
    OTTD_PKT_SERVER_PROTOCOL          = 103,
    OTTD_PKT_SERVER_WELCOME           = 104,
    OTTD_PKT_SERVER_NEWGAME           = 105,
    OTTD_PKT_SERVER_SHUTDOWN          = 106,
    OTTD_PKT_SERVER_DATE              = 107,
    OTTD_PKT_SERVER_CLIENT_JOIN       = 108,
    OTTD_PKT_SERVER_CLIENT_INFO       = 109,
    OTTD_PKT_SERVER_CLIENT_UPDATE     = 110,
    OTTD_PKT_SERVER_CLIENT_QUIT       = 111,
    OTTD_PKT_SERVER_CLIENT_ERROR      = 112,
    OTTD_PKT_SERVER_COMPANY_NEW       = 113,
    OTTD_PKT_SERVER_COMPANY_INFO      = 114,
    OTTD_PKT_SERVER_COMPANY_UPDATE    = 115,
    OTTD_PKT_SERVER_COMPANY_REMOVE    = 116,
    OTTD_PKT_SERVER_COMPANY_ECONOMY   = 117,
    OTTD_PKT_SERVER_COMPANY_STATS     = 118,
    OTTD_PKT_SERVER_CHAT              = 119,
    OTTD_PKT_SERVER_RCON              = 120,
    OTTD_PKT_SERVER_CONSOLE           = 121,
    OTTD_PKT_SERVER_CMD_NAMES         = 122,
    OTTD_PKT_SERVER_CMD_LOGGING_OLD   = 123,
    OTTD_PKT_SERVER_GAMESCRIPT        = 124,
    OTTD_PKT_SERVER_RCON_END          = 125,
    OTTD_PKT_SERVER_PONG              = 126,
    OTTD_PKT_SERVER_CMD_LOGGING       = 127,
    OTTD_PKT_SERVER_AUTH_REQUEST      = 128,
    OTTD_PKT_SERVER_ENABLE_ENCRYPTION = 129
} OttdPacketType;

/* AdminUpdateType */
typedef enum {
    OTTD_UPDATE_DATE            = 0,
    OTTD_UPDATE_CLIENT_INFO     = 1,
    OTTD_UPDATE_COMPANY_INFO    = 2,
    OTTD_UPDATE_COMPANY_ECONOMY = 3,
    OTTD_UPDATE_COMPANY_STATS   = 4,
    OTTD_UPDATE_CHAT            = 5,
    OTTD_UPDATE_CONSOLE         = 6,
    OTTD_UPDATE_CMD_NAMES       = 7,
    OTTD_UPDATE_CMD_LOGGING     = 8,
    OTTD_UPDATE_GAMESCRIPT      = 9,
    OTTD_UPDATE_END             = 10
} OttdUpdateType;

/* AdminUpdateFrequency (bit values: 1U << freq) */
typedef enum {
    OTTD_FREQ_POLL      = 0,
    OTTD_FREQ_DAILY     = 1,
    OTTD_FREQ_WEEKLY    = 2,
    OTTD_FREQ_MONTHLY   = 3,
    OTTD_FREQ_QUARTERLY = 4,
    OTTD_FREQ_ANNUALLY  = 5,
    OTTD_FREQ_AUTOMATIC = 6
} OttdUpdateFreq;

/* NetworkChatDestinationType */
typedef enum {
    OTTD_DEST_BROADCAST = 0,
    OTTD_DEST_TEAM      = 1,
    OTTD_DEST_CLIENT    = 2
} OttdChatDest;

/* NetworkAction (subset used for sending/decoding chat) */
typedef enum {
    OTTD_ACTION_CLIENT_JOIN       = 0,
    OTTD_ACTION_CLIENT_LEAVE      = 1,
    OTTD_ACTION_SERVER_MESSAGE    = 2,
    OTTD_ACTION_CHAT_BROADCAST    = 3,
    OTTD_ACTION_CHAT_TEAM         = 4,
    OTTD_ACTION_CHAT_CLIENT       = 5,
    OTTD_ACTION_GIVE_MONEY        = 6,
    OTTD_ACTION_CLIENT_NAME_CHG   = 7,
    OTTD_ACTION_COMPANY_SPECTATOR = 8,
    OTTD_ACTION_COMPANY_JOIN      = 9,
    OTTD_ACTION_COMPANY_NEW       = 10,
    OTTD_ACTION_CLIENT_KICKED     = 11,
    OTTD_ACTION_CHAT_EXTERNAL     = 12
} OttdNetworkAction;

/* Bounds-checked packet writer (zero heap) */
typedef struct {
    uint8_t *buf;
    size_t   cap;
    size_t   len;
    bool     overflow;
} OttdWriter;

/* Bounds-checked packet reader (zero heap) */
typedef struct {
    const uint8_t *buf;
    size_t         len;
    size_t         pos;
    bool           error;
} OttdReader;

/* Parsed server structures */
typedef struct {
    uint8_t  protocol_version;
    uint16_t supported_freqs[OTTD_UPDATE_END];
} OttdProtocolInfo;

typedef struct {
    char     server_name[OTTD_MAX_NAME_LEN];
    char     version[OTTD_MAX_NAME_LEN];
    bool     dedicated;
    char     map_name[OTTD_MAX_NAME_LEN];
    uint32_t seed;
    uint8_t  landscape;
    uint32_t start_date;
    uint16_t map_x;
    uint16_t map_y;
} OttdWelcomeInfo;

typedef struct {
    bool     active;
    uint32_t client_id;
    char     address[OTTD_MAX_ADDR_LEN];
    char     name[OTTD_MAX_NAME_LEN];
    uint8_t  lang;
    uint32_t join_date;
    uint8_t  company_id;
} OttdClientInfo;

typedef struct {
    bool     active;
    uint8_t  company_id;
    char     name[OTTD_MAX_NAME_LEN];
    char     manager[OTTD_MAX_NAME_LEN];
    uint8_t  colour;
    bool     password_protected;
    uint32_t inaugurated_year;
    bool     is_ai;
    uint8_t  quarters_bankruptcy;
    uint8_t  share_owners[4];
    /* Economy */
    bool     has_economy;
    int64_t  money;
    int64_t  loan;
    int64_t  income;
    uint16_t delivered_cargo_cur;
    int64_t  value_last_q;
    uint16_t perf_last_q;
    uint16_t delivered_cargo_last_q;
    int64_t  value_prev_q;
    uint16_t perf_prev_q;
    uint16_t delivered_cargo_prev_q;
    /* Statistics */
    bool     has_stats;
    uint16_t trains;
    uint16_t lorries;
    uint16_t buses;
    uint16_t planes;
    uint16_t ships;
    uint16_t train_stations;
    uint16_t lorry_stations;
    uint16_t bus_stops;
    uint16_t airports;
    uint16_t harbours;
} OttdCompanyState;

typedef struct {
    uint8_t  action;
    uint8_t  dest_type;
    uint32_t client_id;
    char     message[OTTD_MAX_CHAT_LEN];
    int64_t  money;
} OttdChatMsg;

typedef struct {
    char origin[OTTD_MAX_NAME_LEN];
    char text[OTTD_MAX_STR_LEN];
} OttdConsoleMsg;

typedef struct {
    uint16_t colour;
    char     output[OTTD_MAX_STR_LEN];
} OttdRconLine;

typedef struct {
    int year;
    int month;
    int day;
} OttdYMD;

/* Writer helpers */
void ottd_writer_init(OttdWriter *w, uint8_t *buf, size_t cap, uint8_t pkt_type);
void ottd_write_u8(OttdWriter *w, uint8_t v);
void ottd_write_u16(OttdWriter *w, uint16_t v);
void ottd_write_u32(OttdWriter *w, uint32_t v);
void ottd_write_str(OttdWriter *w, const char *s, size_t max_bytes);
size_t ottd_writer_finish(OttdWriter *w);

/* Reader helpers */
void ottd_reader_init(OttdReader *r, const uint8_t *payload, size_t payload_len);
uint8_t  ottd_read_u8(OttdReader *r);
uint16_t ottd_read_u16(OttdReader *r);
uint32_t ottd_read_u32(OttdReader *r);
uint64_t ottd_read_u64(OttdReader *r);
bool     ottd_read_bool(OttdReader *r);
void     ottd_read_str(OttdReader *r, char *out, size_t out_cap);

/* Packet builders (return packet size in bytes, or 0 on overflow) */
size_t ottd_build_join(uint8_t *out, size_t cap, const char *password,
                       const char *app_name, const char *app_version);
size_t ottd_build_quit(uint8_t *out, size_t cap);
size_t ottd_build_update_freq(uint8_t *out, size_t cap,
                              OttdUpdateType type, OttdUpdateFreq freq);
size_t ottd_build_poll(uint8_t *out, size_t cap, OttdUpdateType type, uint32_t id);
size_t ottd_build_chat(uint8_t *out, size_t cap, OttdNetworkAction action,
                       OttdChatDest dest, uint32_t dest_id, const char *msg);
size_t ottd_build_rcon(uint8_t *out, size_t cap, const char *cmd);
size_t ottd_build_gamescript(uint8_t *out, size_t cap, const char *json);
size_t ottd_build_ping(uint8_t *out, size_t cap, uint32_t value);

/* Packet parsers (return true on valid decode) */
bool ottd_parse_protocol(const uint8_t *p, size_t len, OttdProtocolInfo *out);
bool ottd_parse_welcome(const uint8_t *p, size_t len, OttdWelcomeInfo *out);
bool ottd_parse_date(const uint8_t *p, size_t len, uint32_t *out_date);
bool ottd_parse_client_info(const uint8_t *p, size_t len, OttdClientInfo *out);
bool ottd_parse_client_update(const uint8_t *p, size_t len,
                              uint32_t *cid, char *name, size_t name_cap, uint8_t *comp);
bool ottd_parse_company_info(const uint8_t *p, size_t len, OttdCompanyState *out);
bool ottd_parse_company_update(const uint8_t *p, size_t len, OttdCompanyState *out);
bool ottd_parse_company_economy(const uint8_t *p, size_t len, OttdCompanyState *out);
bool ottd_parse_company_stats(const uint8_t *p, size_t len, OttdCompanyState *out);
bool ottd_parse_chat(const uint8_t *p, size_t len, OttdChatMsg *out);
bool ottd_parse_console(const uint8_t *p, size_t len, OttdConsoleMsg *out);
bool ottd_parse_rcon(const uint8_t *p, size_t len, OttdRconLine *out);
bool ottd_parse_rcon_end(const uint8_t *p, size_t len, char *cmd_out, size_t cmd_cap);
bool ottd_parse_gamescript(const uint8_t *p, size_t len, char *json_out, size_t json_cap);
bool ottd_parse_pong(const uint8_t *p, size_t len, uint32_t *value_out);
bool ottd_parse_error(const uint8_t *p, size_t len, uint8_t *err_code);

/* Utility conversions */
OttdYMD ottd_date_to_ymd(uint32_t days);
const char *ottd_landscape_name(uint8_t landscape);
const char *ottd_error_name(uint8_t code);

#endif /* OTTD_PROTO_H */
