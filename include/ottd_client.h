#ifndef OTTD_CLIENT_H
#define OTTD_CLIENT_H

#include "ottd_proto.h"

#define OTTD_EVENT_RING_CAP   64U
#define OTTD_EVENT_TEXT_CAP   512U
#define OTTD_ERRBUF_CAP       256U

typedef enum {
    OTTD_EVT_CHAT = 1,
    OTTD_EVT_CONSOLE = 2,
    OTTD_EVT_GAMESCRIPT = 3,
    OTTD_EVT_NEWGAME = 4,
    OTTD_EVT_SHUTDOWN = 5
} OttdEventKind;

typedef struct {
    OttdEventKind kind;
    char          source[OTTD_MAX_NAME_LEN];
    char          text[OTTD_EVENT_TEXT_CAP];
} OttdEvent;

typedef struct {
    int              fd;
    bool             connected;
    char             host[128];
    uint16_t         port;
    char             password[128];
    uint32_t         ping_seq;

    OttdProtocolInfo proto;
    OttdWelcomeInfo  welcome;
    uint32_t         current_date;
    bool             has_welcome;
    bool             has_date;

    OttdClientInfo   clients[OTTD_MAX_CLIENTS];
    OttdCompanyState companies[OTTD_MAX_COMPANIES];

    OttdEvent        events[OTTD_EVENT_RING_CAP];
    size_t           event_head;
    size_t           event_count;

    uint8_t          rx_buf[OTTD_MAX_PACKET_SIZE * 2U];
    size_t           rx_len;

    char             last_error[OTTD_ERRBUF_CAP];
} OttdClient;

/* Initialize struct to clean disconnected state */
void ottd_client_init(OttdClient *c);

/* Configure target host/port/password (if password is NULL, tries config file/env) */
void ottd_client_configure(OttdClient *c, const char *host, uint16_t port,
                           const char *password);

/* Load defaults from env (OPENTTD_HOST/PORT/PASSWORD) and ~/.config/openttd-mcp/config */
void ottd_client_load_defaults(OttdClient *c);

/* Connect, send AdminJoin, wait for ServerProtocol + ServerWelcome, subscribe updates */
bool ottd_client_connect(OttdClient *c, int timeout_ms);

/* Send AdminQuit and close TCP socket */
void ottd_client_disconnect(OttdClient *c);

/* Drain any incoming packets up to timeout_ms (0 = non-blocking poll) */
bool ottd_client_pump(OttdClient *c, int timeout_ms);

/* Poll server for fresh date, clients, companies, economy, stats */
bool ottd_client_poll_all(OttdClient *c, int timeout_ms);

/* Run an RCON command and write output lines (newline-separated) into out */
bool ottd_client_rcon(OttdClient *c, const char *cmd, char *out, size_t out_cap,
                      int timeout_ms);

/* Send a chat message */
bool ottd_client_chat(OttdClient *c, OttdChatDest dest, uint32_t dest_id,
                      const char *msg);

/* Send a GameScript JSON command and wait briefly for any ServerGameScript reply */
bool ottd_client_gamescript(OttdClient *c, const char *json, char *reply,
                            size_t reply_cap, int timeout_ms);

/* Ping Admin Port and return RTT in milliseconds (<0 on error) */
double ottd_client_ping(OttdClient *c, int timeout_ms);

#endif /* OTTD_CLIENT_H */
