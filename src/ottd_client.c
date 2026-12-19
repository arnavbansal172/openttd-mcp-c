#define _POSIX_C_SOURCE 200809L

#include "ottd_client.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

static uint64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000L);
}

static void set_err(OttdClient *c, const char *msg) {
    if (msg == NULL) {
        c->last_error[0] = '\0';
        return;
    }
    snprintf(c->last_error, sizeof(c->last_error), "%s", msg);
}

static void push_event(OttdClient *c, OttdEventKind kind, const char *source,
                       const char *text) {
    size_t idx;
    if (c->event_count < OTTD_EVENT_RING_CAP) {
        idx = (c->event_head + c->event_count) % OTTD_EVENT_RING_CAP;
        c->event_count++;
    } else {
        idx = c->event_head;
        c->event_head = (c->event_head + 1U) % OTTD_EVENT_RING_CAP;
    }
    c->events[idx].kind = kind;
    snprintf(c->events[idx].source, sizeof(c->events[idx].source), "%s",
             source ? source : "");
    snprintf(c->events[idx].text, sizeof(c->events[idx].text), "%s",
             text ? text : "");
}

void ottd_client_init(OttdClient *c) {
    memset(c, 0, sizeof(*c));
    c->fd = -1;
    snprintf(c->host, sizeof(c->host), "%s", OTTD_DEFAULT_HOST);
    c->port = OTTD_DEFAULT_PORT;
}

void ottd_client_configure(OttdClient *c, const char *host, uint16_t port,
                           const char *password) {
    if (host != NULL && host[0] != '\0') {
        snprintf(c->host, sizeof(c->host), "%s", host);
    }
    if (port > 0) {
        c->port = port;
    }
    if (password != NULL) {
        snprintf(c->password, sizeof(c->password), "%s", password);
    }
}

static void trim_line(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1U] == '\n' || s[n - 1U] == '\r' ||
                     s[n - 1U] == ' '  || s[n - 1U] == '\t')) {
        s[--n] = '\0';
    }
}

static void load_config_file(OttdClient *c, const char *path) {
    FILE *fp = fopen(path, "r");
    if (fp == NULL) {
        return;
    }
    char line[256];
    while (fgets(line, sizeof(line), fp) != NULL) {
        trim_line(line);
        if (line[0] == '\0' || line[0] == '#') {
            continue;
        }
        char *eq = strchr(line, '=');
        if (eq == NULL) {
            continue;
        }
        *eq = '\0';
        const char *k = line;
        const char *v = eq + 1;
        if (strcmp(k, "host") == 0 && v[0] != '\0') {
            snprintf(c->host, sizeof(c->host), "%s", v);
        } else if (strcmp(k, "port") == 0 && v[0] != '\0') {
            long p = strtol(v, NULL, 10);
            if (p > 0 && p <= 65535) {
                c->port = (uint16_t)p;
            }
        } else if (strcmp(k, "password") == 0) {
            snprintf(c->password, sizeof(c->password), "%s", v);
        }
    }
    fclose(fp);
}

void ottd_client_load_defaults(OttdClient *c) {
    const char *home = getenv("HOME");
    if (home != NULL && home[0] != '\0') {
        char cfg_path[512];
        int n = snprintf(cfg_path, sizeof(cfg_path),
                         "%s/.config/openttd-mcp/config", home);
        if (n > 0 && (size_t)n < sizeof(cfg_path)) {
            load_config_file(c, cfg_path);
        }
    }
    const char *ehost = getenv("OPENTTD_HOST");
    if (ehost != NULL && ehost[0] != '\0') {
        snprintf(c->host, sizeof(c->host), "%s", ehost);
    }
    const char *eport = getenv("OPENTTD_PORT");
    if (eport != NULL && eport[0] != '\0') {
        long p = strtol(eport, NULL, 10);
        if (p > 0 && p <= 65535) {
            c->port = (uint16_t)p;
        }
    }
    const char *epass = getenv("OPENTTD_PASSWORD");
    if (epass != NULL) {
        snprintf(c->password, sizeof(c->password), "%s", epass);
    }
}

static bool send_all(OttdClient *c, const uint8_t *buf, size_t len) {
    if (!c->connected || c->fd < 0 || len == 0) {
        return false;
    }
    size_t sent = 0;
    uint64_t deadline = now_ms() + 3000ULL;
    while (sent < len) {
        ssize_t n = send(c->fd, buf + sent, len - sent, MSG_NOSIGNAL);
        if (n > 0) {
            sent += (size_t)n;
            continue;
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            uint64_t t = now_ms();
            if (t >= deadline) {
                set_err(c, "TCP send timed out");
                return false;
            }
            struct pollfd pfd;
            pfd.fd = c->fd;
            pfd.events = POLLOUT;
            pfd.revents = 0;
            (void)poll(&pfd, 1, (int)(deadline - t));
            continue;
        }
        set_err(c, strerror(errno));
        c->connected = false;
        return false;
    }
    return true;
}

static OttdClientInfo *find_or_alloc_client(OttdClient *c, uint32_t cid) {
    OttdClientInfo *free_slot = NULL;
    for (size_t i = 0; i < OTTD_MAX_CLIENTS; i++) {
        if (c->clients[i].active && c->clients[i].client_id == cid) {
            return &c->clients[i];
        }
        if (!c->clients[i].active && free_slot == NULL) {
            free_slot = &c->clients[i];
        }
    }
    return free_slot;
}

static void handle_packet(OttdClient *c, uint8_t type, const uint8_t *payload,
                          size_t plen, char *rcon_buf, size_t rcon_cap,
                          bool *rcon_done, uint32_t *pong_val, bool *pong_got,
                          char *gs_reply, size_t gs_cap, bool *gs_got) {
    switch ((OttdPacketType)type) {
        case OTTD_PKT_SERVER_FULL:
            set_err(c, "OpenTTD admin port is full");
            c->connected = false;
            break;
        case OTTD_PKT_SERVER_BANNED:
            set_err(c, "Client IP is banned by OpenTTD server");
            c->connected = false;
            break;
        case OTTD_PKT_SERVER_ERROR: {
            uint8_t code = 0;
            if (ottd_parse_error(payload, plen, &code)) {
                char msg[128];
                snprintf(msg, sizeof(msg), "OpenTTD error: %s (%u)",
                         ottd_error_name(code), (unsigned)code);
                set_err(c, msg);
            } else {
                set_err(c, "OpenTTD sent malformed ServerError");
            }
            c->connected = false;
            break;
        }
        case OTTD_PKT_SERVER_PROTOCOL:
            (void)ottd_parse_protocol(payload, plen, &c->proto);
            break;
        case OTTD_PKT_SERVER_WELCOME:
            if (ottd_parse_welcome(payload, plen, &c->welcome)) {
                c->has_welcome = true;
                c->current_date = c->welcome.start_date;
                memset(c->clients, 0, sizeof(c->clients));
                memset(c->companies, 0, sizeof(c->companies));
            }
            break;
        case OTTD_PKT_SERVER_NEWGAME:
            push_event(c, OTTD_EVT_NEWGAME, "server", "newgame started");
            memset(c->clients, 0, sizeof(c->clients));
            memset(c->companies, 0, sizeof(c->companies));
            break;
        case OTTD_PKT_SERVER_SHUTDOWN:
            push_event(c, OTTD_EVT_SHUTDOWN, "server", "server shutting down");
            set_err(c, "OpenTTD server shutting down");
            c->connected = false;
            break;
        case OTTD_PKT_SERVER_DATE: {
            uint32_t d = 0;
            if (ottd_parse_date(payload, plen, &d)) {
                c->current_date = d;
                c->has_date = true;
            }
            break;
        }
        case OTTD_PKT_SERVER_CLIENT_INFO: {
            OttdClientInfo ci;
            if (ottd_parse_client_info(payload, plen, &ci)) {
                OttdClientInfo *slot = find_or_alloc_client(c, ci.client_id);
                if (slot != NULL) {
                    *slot = ci;
                }
            }
            break;
        }
        case OTTD_PKT_SERVER_CLIENT_UPDATE: {
            uint32_t cid = 0;
            char name[OTTD_MAX_NAME_LEN];
            uint8_t comp = OTTD_COMPANY_SPECTATOR;
            if (ottd_parse_client_update(payload, plen, &cid, name, sizeof(name), &comp)) {
                OttdClientInfo *slot = find_or_alloc_client(c, cid);
                if (slot != NULL) {
                    slot->active = true;
                    slot->client_id = cid;
                    snprintf(slot->name, sizeof(slot->name), "%s", name);
                    slot->company_id = comp;
                }
            }
            break;
        }
        case OTTD_PKT_SERVER_CLIENT_QUIT:
        case OTTD_PKT_SERVER_CLIENT_ERROR: {
            OttdReader r;
            ottd_reader_init(&r, payload, plen);
            uint32_t cid = ottd_read_u32(&r);
            if (!r.error) {
                for (size_t i = 0; i < OTTD_MAX_CLIENTS; i++) {
                    if (c->clients[i].active && c->clients[i].client_id == cid) {
                        c->clients[i].active = false;
                    }
                }
            }
            break;
        }
        case OTTD_PKT_SERVER_COMPANY_INFO: {
            OttdCompanyState tmp;
            memset(&tmp, 0, sizeof(tmp));
            if (ottd_parse_company_info(payload, plen, &tmp) &&
                tmp.company_id < OTTD_MAX_COMPANIES) {
                OttdCompanyState *dst = &c->companies[tmp.company_id];
                dst->active = true;
                dst->company_id = tmp.company_id;
                memcpy(dst->name, tmp.name, sizeof(dst->name));
                memcpy(dst->manager, tmp.manager, sizeof(dst->manager));
                dst->colour = tmp.colour;
                dst->password_protected = tmp.password_protected;
                dst->inaugurated_year = tmp.inaugurated_year;
                dst->is_ai = tmp.is_ai;
            }
            break;
        }
        case OTTD_PKT_SERVER_COMPANY_UPDATE: {
            OttdCompanyState tmp;
            memset(&tmp, 0, sizeof(tmp));
            if (ottd_parse_company_update(payload, plen, &tmp) &&
                tmp.company_id < OTTD_MAX_COMPANIES) {
                OttdCompanyState *dst = &c->companies[tmp.company_id];
                dst->active = true;
                dst->company_id = tmp.company_id;
                memcpy(dst->name, tmp.name, sizeof(dst->name));
                memcpy(dst->manager, tmp.manager, sizeof(dst->manager));
                dst->colour = tmp.colour;
                dst->password_protected = tmp.password_protected;
                dst->quarters_bankruptcy = tmp.quarters_bankruptcy;
                memcpy(dst->share_owners, tmp.share_owners, 4);
            }
            break;
        }
        case OTTD_PKT_SERVER_COMPANY_REMOVE: {
            OttdReader r;
            ottd_reader_init(&r, payload, plen);
            uint8_t id = ottd_read_u8(&r);
            if (!r.error && id < OTTD_MAX_COMPANIES) {
                memset(&c->companies[id], 0, sizeof(c->companies[id]));
            }
            break;
        }
        case OTTD_PKT_SERVER_COMPANY_ECONOMY: {
            OttdCompanyState tmp;
            memset(&tmp, 0, sizeof(tmp));
            if (ottd_parse_company_economy(payload, plen, &tmp) &&
                tmp.company_id < OTTD_MAX_COMPANIES) {
                OttdCompanyState *dst = &c->companies[tmp.company_id];
                dst->active = true;
                dst->company_id = tmp.company_id;
                dst->has_economy = true;
                dst->money = tmp.money;
                dst->loan = tmp.loan;
                dst->income = tmp.income;
                dst->delivered_cargo_cur = tmp.delivered_cargo_cur;
                dst->value_last_q = tmp.value_last_q;
                dst->perf_last_q = tmp.perf_last_q;
                dst->delivered_cargo_last_q = tmp.delivered_cargo_last_q;
                dst->value_prev_q = tmp.value_prev_q;
                dst->perf_prev_q = tmp.perf_prev_q;
                dst->delivered_cargo_prev_q = tmp.delivered_cargo_prev_q;
            }
            break;
        }
        case OTTD_PKT_SERVER_COMPANY_STATS: {
            OttdCompanyState tmp;
            memset(&tmp, 0, sizeof(tmp));
            if (ottd_parse_company_stats(payload, plen, &tmp) &&
                tmp.company_id < OTTD_MAX_COMPANIES) {
                OttdCompanyState *dst = &c->companies[tmp.company_id];
                dst->active = true;
                dst->company_id = tmp.company_id;
                dst->has_stats = true;
                dst->trains = tmp.trains;
                dst->lorries = tmp.lorries;
                dst->buses = tmp.buses;
                dst->planes = tmp.planes;
                dst->ships = tmp.ships;
                dst->train_stations = tmp.train_stations;
                dst->lorry_stations = tmp.lorry_stations;
                dst->bus_stops = tmp.bus_stops;
                dst->airports = tmp.airports;
                dst->harbours = tmp.harbours;
            }
            break;
        }
        case OTTD_PKT_SERVER_CHAT: {
            OttdChatMsg cm;
            if (ottd_parse_chat(payload, plen, &cm)) {
                char src[OTTD_MAX_NAME_LEN];
                snprintf(src, sizeof(src), "client#%u", cm.client_id);
                push_event(c, OTTD_EVT_CHAT, src, cm.message);
            }
            break;
        }
        case OTTD_PKT_SERVER_CONSOLE: {
            OttdConsoleMsg con;
            if (ottd_parse_console(payload, plen, &con)) {
                push_event(c, OTTD_EVT_CONSOLE, con.origin, con.text);
            }
            break;
        }
        case OTTD_PKT_SERVER_RCON: {
            OttdRconLine rl;
            if (ottd_parse_rcon(payload, plen, &rl) &&
                rcon_buf != NULL && rcon_cap > 1U) {
                size_t cur = strlen(rcon_buf);
                size_t add = strlen(rl.output);
                if (cur + add + 2U < rcon_cap) {
                    memcpy(rcon_buf + cur, rl.output, add);
                    rcon_buf[cur + add] = '\n';
                    rcon_buf[cur + add + 1U] = '\0';
                }
            }
            break;
        }
        case OTTD_PKT_SERVER_RCON_END:
            if (rcon_done != NULL) {
                *rcon_done = true;
            }
            break;
        case OTTD_PKT_SERVER_GAMESCRIPT: {
            char jbuf[OTTD_MAX_GS_JSON_LEN];
            if (ottd_parse_gamescript(payload, plen, jbuf, sizeof(jbuf))) {
                push_event(c, OTTD_EVT_GAMESCRIPT, "gamescript", jbuf);
                if (gs_reply != NULL && gs_cap > 1U) {
                    snprintf(gs_reply, gs_cap, "%s", jbuf);
                }
                if (gs_got != NULL) {
                    *gs_got = true;
                }
            }
            break;
        }
        case OTTD_PKT_SERVER_PONG: {
            uint32_t v = 0;
            if (ottd_parse_pong(payload, plen, &v)) {
                if (pong_val != NULL) *pong_val = v;
                if (pong_got != NULL) *pong_got = true;
            }
            break;
        }
        default:
            break;
    }
}

static bool pump_internal(OttdClient *c, int timeout_ms,
                          char *rcon_buf, size_t rcon_cap, bool *rcon_done,
                          uint32_t *pong_val, bool *pong_got,
                          char *gs_reply, size_t gs_cap, bool *gs_got,
                          bool stop_on_welcome) {
    if (!c->connected || c->fd < 0) {
        return false;
    }
    uint64_t deadline = now_ms() + (uint64_t)(timeout_ms > 0 ? timeout_ms : 0);

    for (;;) {
        /* Parse all complete frames already in rx_buf */
        while (c->rx_len >= OTTD_HEADER_SIZE) {
            uint16_t pkt_len = (uint16_t)c->rx_buf[0]
                             | (uint16_t)((uint16_t)c->rx_buf[1] << 8);
            if (pkt_len < OTTD_HEADER_SIZE || pkt_len > OTTD_MAX_PACKET_SIZE) {
                set_err(c, "Invalid OpenTTD packet length");
                c->connected = false;
                return false;
            }
            if (c->rx_len < pkt_len) {
                break;
            }
            uint8_t pkt_type = c->rx_buf[2];
            const uint8_t *payload = c->rx_buf + OTTD_HEADER_SIZE;
            size_t plen = (size_t)pkt_len - OTTD_HEADER_SIZE;

            handle_packet(c, pkt_type, payload, plen,
                          rcon_buf, rcon_cap, rcon_done,
                          pong_val, pong_got,
                          gs_reply, gs_cap, gs_got);

            size_t rem = c->rx_len - pkt_len;
            if (rem > 0) {
                memmove(c->rx_buf, c->rx_buf + pkt_len, rem);
            }
            c->rx_len = rem;

            if (!c->connected) {
                return false;
            }
            if (stop_on_welcome && c->has_welcome) {
                return true;
            }
            if (rcon_done != NULL && *rcon_done) {
                return true;
            }
            if (pong_got != NULL && *pong_got) {
                return true;
            }
            if (gs_got != NULL && *gs_got) {
                return true;
            }
        }

        uint64_t t = now_ms();
        int wait_ms = (timeout_ms <= 0 || t >= deadline) ? 0 : (int)(deadline - t);
        struct pollfd pfd;
        pfd.fd = c->fd;
        pfd.events = POLLIN;
        pfd.revents = 0;

        int pr = poll(&pfd, 1, wait_ms);
        if (pr < 0) {
            if (errno == EINTR) {
                continue;
            }
            set_err(c, strerror(errno));
            c->connected = false;
            return false;
        }
        if (pr == 0) {
            return true;
        }
        ssize_t n = recv(c->fd, c->rx_buf + c->rx_len,
                         sizeof(c->rx_buf) - c->rx_len, 0);
        if (n > 0) {
            c->rx_len += (size_t)n;
            continue;
        }
        if (n == 0) {
            set_err(c, "OpenTTD closed admin connection");
            c->connected = false;
            return false;
        }
        if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) {
            continue;
        }
        set_err(c, strerror(errno));
        c->connected = false;
        return false;
    }
}

bool ottd_client_connect(OttdClient *c, int timeout_ms) {
    ottd_client_disconnect(c);
    set_err(c, "");
    c->has_welcome = false;
    c->has_date = false;
    c->rx_len = 0;

    char port_str[16];
    snprintf(port_str, sizeof(port_str), "%u", (unsigned)c->port);

    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    struct addrinfo *res = NULL;
    int gai = getaddrinfo(c->host, port_str, &hints, &res);
    if (gai != 0) {
        set_err(c, gai_strerror(gai));
        return false;
    }

    int fd = -1;
    for (struct addrinfo *ai = res; ai != NULL; ai = ai->ai_next) {
        fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0) {
            continue;
        }
        int flags = fcntl(fd, F_GETFL, 0);
        if (flags >= 0) {
            (void)fcntl(fd, F_SETFL, flags | O_NONBLOCK);
        }
        int rc = connect(fd, ai->ai_addr, ai->ai_addrlen);
        if (rc == 0) {
            break;
        }
        if (errno == EINPROGRESS) {
            struct pollfd pfd;
            pfd.fd = fd;
            pfd.events = POLLOUT;
            pfd.revents = 0;
            if (poll(&pfd, 1, timeout_ms > 0 ? timeout_ms : 2000) > 0) {
                int so_err = 0;
                socklen_t slen = sizeof(so_err);
                if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &so_err, &slen) == 0 &&
                    so_err == 0) {
                    break;
                }
            }
        }
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);

    if (fd < 0) {
        char msg[220];
        snprintf(msg, sizeof(msg),
                 "Cannot connect to OpenTTD Admin Port at %s:%u (is OpenTTD running with admin port enabled?)",
                 c->host, (unsigned)c->port);
        set_err(c, msg);
        return false;
    }

    c->fd = fd;
    c->connected = true;

    uint8_t pkt[OTTD_MAX_PACKET_SIZE];
    size_t plen = ottd_build_join(pkt, sizeof(pkt), c->password, "openttd-mcp", "1.0.0");
    if (plen == 0 || !send_all(c, pkt, plen)) {
        if (c->last_error[0] == '\0') {
            set_err(c, "Failed to send AdminJoin packet");
        }
        ottd_client_disconnect(c);
        return false;
    }

    if (!pump_internal(c, timeout_ms > 0 ? timeout_ms : 3000,
                       NULL, 0, NULL, NULL, NULL, NULL, 0, NULL, true) ||
        !c->has_welcome) {
        if (c->last_error[0] == '\0') {
            set_err(c, "Timed out waiting for OpenTTD ServerWelcome");
        }
        ottd_client_disconnect(c);
        return false;
    }

    /* Subscribe to live updates supported by the server */
    static const struct { OttdUpdateType type; OttdUpdateFreq freq; } subs[] = {
        { OTTD_UPDATE_CHAT,            OTTD_FREQ_AUTOMATIC },
        { OTTD_UPDATE_CONSOLE,         OTTD_FREQ_AUTOMATIC },
        { OTTD_UPDATE_GAMESCRIPT,      OTTD_FREQ_AUTOMATIC },
        { OTTD_UPDATE_CLIENT_INFO,     OTTD_FREQ_AUTOMATIC },
        { OTTD_UPDATE_COMPANY_INFO,    OTTD_FREQ_AUTOMATIC },
        { OTTD_UPDATE_DATE,            OTTD_FREQ_WEEKLY    },
        { OTTD_UPDATE_COMPANY_ECONOMY, OTTD_FREQ_MONTHLY   },
        { OTTD_UPDATE_COMPANY_STATS,   OTTD_FREQ_MONTHLY   }
    };
    for (size_t i = 0; i < sizeof(subs) / sizeof(subs[0]); i++) {
        uint16_t mask = c->proto.supported_freqs[subs[i].type];
        if ((mask & (uint16_t)(1U << (unsigned)subs[i].freq)) != 0U) {
            size_t slen = ottd_build_update_freq(pkt, sizeof(pkt),
                                                 subs[i].type, subs[i].freq);
            if (slen > 0) {
                (void)send_all(c, pkt, slen);
            }
        }
    }

    return true;
}

void ottd_client_disconnect(OttdClient *c) {
    if (c->fd >= 0) {
        if (c->connected) {
            uint8_t pkt[16];
            size_t len = ottd_build_quit(pkt, sizeof(pkt));
            if (len > 0) {
                (void)send(c->fd, pkt, len, MSG_NOSIGNAL);
            }
        }
        close(c->fd);
        c->fd = -1;
    }
    c->connected = false;
    c->rx_len = 0;
}

bool ottd_client_pump(OttdClient *c, int timeout_ms) {
    return pump_internal(c, timeout_ms, NULL, 0, NULL, NULL, NULL, NULL, 0, NULL, false);
}

bool ottd_client_poll_all(OttdClient *c, int timeout_ms) {
    if (!c->connected) {
        return false;
    }
    static const OttdUpdateType types[] = {
        OTTD_UPDATE_DATE,
        OTTD_UPDATE_CLIENT_INFO,
        OTTD_UPDATE_COMPANY_INFO,
        OTTD_UPDATE_COMPANY_ECONOMY,
        OTTD_UPDATE_COMPANY_STATS
    };
    uint8_t pkt[32];
    for (size_t i = 0; i < sizeof(types) / sizeof(types[0]); i++) {
        size_t len = ottd_build_poll(pkt, sizeof(pkt), types[i], OTTD_POLL_ALL);
        if (len == 0 || !send_all(c, pkt, len)) {
            return false;
        }
    }
    /* Ping acts as a clean round-trip barrier so all poll responses arrive first */
    uint32_t seq = ++c->ping_seq;
    size_t plen = ottd_build_ping(pkt, sizeof(pkt), seq);
    if (plen == 0 || !send_all(c, pkt, plen)) {
        return false;
    }
    uint32_t pval = 0;
    bool pgot = false;
    return pump_internal(c, timeout_ms > 0 ? timeout_ms : 1500,
                         NULL, 0, NULL, &pval, &pgot, NULL, 0, NULL, false);
}

bool ottd_client_rcon(OttdClient *c, const char *cmd, char *out, size_t out_cap,
                      int timeout_ms) {
    if (out != NULL && out_cap > 0) {
        out[0] = '\0';
    }
    if (!c->connected) {
        return false;
    }
    /* Drain stale packets first */
    (void)ottd_client_pump(c, 0);

    uint8_t pkt[OTTD_MAX_PACKET_SIZE];
    size_t len = ottd_build_rcon(pkt, sizeof(pkt), cmd);
    if (len == 0) {
        set_err(c, "RCON command too long");
        return false;
    }
    if (!send_all(c, pkt, len)) {
        return false;
    }
    bool done = false;
    bool ok = pump_internal(c, timeout_ms > 0 ? timeout_ms : 3000,
                            out, out_cap, &done, NULL, NULL, NULL, 0, NULL, false);
    if (!ok) {
        return false;
    }
    if (!done) {
        set_err(c, "Timed out waiting for RCON completion");
        return false;
    }
    return true;
}

bool ottd_client_chat(OttdClient *c, OttdChatDest dest, uint32_t dest_id,
                      const char *msg) {
    if (!c->connected) {
        return false;
    }
    OttdNetworkAction action = OTTD_ACTION_CHAT_BROADCAST;
    if (dest == OTTD_DEST_TEAM) {
        action = OTTD_ACTION_CHAT_TEAM;
    } else if (dest == OTTD_DEST_CLIENT) {
        action = OTTD_ACTION_CHAT_CLIENT;
    }
    uint8_t pkt[OTTD_MAX_PACKET_SIZE];
    size_t len = ottd_build_chat(pkt, sizeof(pkt), action, dest, dest_id, msg);
    if (len == 0) {
        set_err(c, "Chat message too long");
        return false;
    }
    return send_all(c, pkt, len);
}

bool ottd_client_gamescript(OttdClient *c, const char *json, char *reply,
                            size_t reply_cap, int timeout_ms) {
    if (reply != NULL && reply_cap > 0) {
        reply[0] = '\0';
    }
    if (!c->connected) {
        return false;
    }
    (void)ottd_client_pump(c, 0);

    uint8_t pkt[OTTD_MAX_PACKET_SIZE];
    size_t len = ottd_build_gamescript(pkt, sizeof(pkt), json);
    if (len == 0) {
        set_err(c, "GameScript JSON too long (max ~1445 bytes)");
        return false;
    }
    if (!send_all(c, pkt, len)) {
        return false;
    }
    if (timeout_ms <= 0) {
        return true;
    }
    bool got = false;
    (void)pump_internal(c, timeout_ms, NULL, 0, NULL, NULL, NULL,
                        reply, reply_cap, &got, false);
    return c->connected;
}

double ottd_client_ping(OttdClient *c, int timeout_ms) {
    if (!c->connected) {
        return -1.0;
    }
    (void)ottd_client_pump(c, 0);
    uint32_t seq = ++c->ping_seq;
    uint8_t pkt[32];
    size_t len = ottd_build_ping(pkt, sizeof(pkt), seq);
    if (len == 0) {
        return -1.0;
    }
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    if (!send_all(c, pkt, len)) {
        return -1.0;
    }
    uint32_t val = 0;
    bool got = false;
    uint64_t deadline = now_ms() + (uint64_t)(timeout_ms > 0 ? timeout_ms : 2000);
    while (!got && now_ms() < deadline) {
        int rem = (int)(deadline - now_ms());
        if (!pump_internal(c, rem > 0 ? rem : 1, NULL, 0, NULL,
                           &val, &got, NULL, 0, NULL, false)) {
            return -1.0;
        }
        if (got && val != seq) {
            got = false;
        }
    }
    if (!got) {
        set_err(c, "Ping timed out");
        return -1.0;
    }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    return (double)(t1.tv_sec - t0.tv_sec) * 1000.0 +
           (double)(t1.tv_nsec - t0.tv_nsec) / 1000000.0;
}
