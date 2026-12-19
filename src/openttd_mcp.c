#define _POSIX_C_SOURCE 200809L

#include "json_mini.h"
#include "ottd_client.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MCP_LINE_CAP   65536U
#define MCP_OUT_CAP    65536U
#define MCP_TEXT_CAP   32768U

static void send_json_line(const char *json) {
    fputs(json, stdout);
    fputc('\n', stdout);
    fflush(stdout);
}

static void send_rpc_result(const char *id_raw, const char *result_json) {
    char out[MCP_OUT_CAP];
    JsonBuf jb;
    json_buf_init(&jb, out, sizeof(out));
    json_buf_raw(&jb, "{\"jsonrpc\":\"2.0\",\"id\":");
    json_buf_raw(&jb, (id_raw && id_raw[0]) ? id_raw : "null");
    json_buf_raw(&jb, ",\"result\":");
    json_buf_raw(&jb, result_json);
    json_buf_char(&jb, '}');
    if (!jb.overflow) {
        send_json_line(out);
    }
}

static void send_rpc_error(const char *id_raw, int code, const char *msg) {
    char out[4096];
    JsonBuf jb;
    json_buf_init(&jb, out, sizeof(out));
    json_buf_raw(&jb, "{\"jsonrpc\":\"2.0\",\"id\":");
    json_buf_raw(&jb, (id_raw && id_raw[0]) ? id_raw : "null");
    json_buf_fmt(&jb, ",\"error\":{\"code\":%d,\"message\":", code);
    json_buf_str(&jb, msg ? msg : "error");
    json_buf_raw(&jb, "}}");
    if (!jb.overflow) {
        send_json_line(out);
    }
}

static void send_tool_text(const char *id_raw, const char *text, bool is_error) {
    char res[MCP_TEXT_CAP + 512U];
    JsonBuf jb;
    json_buf_init(&jb, res, sizeof(res));
    json_buf_raw(&jb, "{\"content\":[{\"type\":\"text\",\"text\":");
    json_buf_str(&jb, text ? text : "");
    json_buf_raw(&jb, "}],\"isError\":");
    json_buf_bool(&jb, is_error);
    json_buf_char(&jb, '}');
    if (jb.overflow) {
        send_rpc_error(id_raw, -32603, "Response buffer overflow");
        return;
    }
    send_rpc_result(id_raw, res);
}

static bool ensure_connected(OttdClient *c, const char *id_raw) {
    if (c->connected) {
        /* Quick pump to detect server disconnect */
        if (ottd_client_pump(c, 0)) {
            return true;
        }
        ottd_client_disconnect(c);
    }
    ottd_client_load_defaults(c);
    if (!ottd_client_connect(c, 3000)) {
        send_tool_text(id_raw,
                       c->last_error[0] ? c->last_error : "Failed to connect to OpenTTD",
                       true);
        return false;
    }
    return true;
}

static void handle_tools_list(const char *id_raw) {
    static const char *tools_json =
        "{\"tools\":["
        "{\"name\":\"openttd_status\","
         "\"description\":\"Connect to OpenTTD Admin Port and return server name, version, map size, landscape, game date, client count, and company count.\","
         "\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
        "{\"name\":\"openttd_companies\","
         "\"description\":\"Poll OpenTTD and return all companies with money, loan, income, cargo, value, performance, vehicle counts, and station counts.\","
         "\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
        "{\"name\":\"openttd_clients\","
         "\"description\":\"Poll OpenTTD and return all connected clients/players and spectators.\","
         "\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
        "{\"name\":\"openttd_rcon\","
         "\"description\":\"Execute any OpenTTD console/admin command via Admin Port RCON (e.g. pause, unpause, status, companies, clients, save mygame, setting, newgame, help).\","
         "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"command\":{\"type\":\"string\",\"description\":\"OpenTTD console command to run\"}},\"required\":[\"command\"]}},"
        "{\"name\":\"openttd_pause\","
         "\"description\":\"Pause or unpause the running OpenTTD game.\","
         "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"paused\":{\"type\":\"boolean\",\"description\":\"true to pause, false to unpause\"}},\"required\":[\"paused\"]}},"
        "{\"name\":\"openttd_save\","
         "\"description\":\"Save the current OpenTTD game to disk on the server.\","
         "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"filename\":{\"type\":\"string\",\"description\":\"Savegame name (without spaces)\"}},\"required\":[\"filename\"]}},"
        "{\"name\":\"openttd_setting\","
         "\"description\":\"Read or modify a live OpenTTD setting (e.g. name='vehicle.max_trains', value='500').\","
         "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"name\":{\"type\":\"string\"},\"value\":{\"type\":\"string\"}},\"required\":[\"name\"]}},"
        "{\"name\":\"openttd_chat\","
         "\"description\":\"Send an in-game chat message (broadcast, team/company, or private client).\","
         "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"message\":{\"type\":\"string\"},\"destination\":{\"type\":\"string\",\"enum\":[\"broadcast\",\"team\",\"client\"]},\"dest_id\":{\"type\":\"integer\"}},\"required\":[\"message\"]}},"
        "{\"name\":\"openttd_gamescript\","
         "\"description\":\"Send a JSON command directly to an active OpenTTD GameScript (such as agy_bridge) over the Admin Port and return any JSON reply.\","
         "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"json\":{\"type\":\"string\",\"description\":\"JSON payload string (max 1445 bytes)\"},\"timeout_ms\":{\"type\":\"integer\"}},\"required\":[\"json\"]}},"
        "{\"name\":\"openttd_events\","
         "\"description\":\"Return recent chat, console, GameScript JSON, newgame, and shutdown events captured from OpenTTD.\","
         "\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
        "{\"name\":\"openttd_ping\","
         "\"description\":\"Ping the OpenTTD Admin Port and measure round-trip latency in milliseconds.\","
         "\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
        "{\"name\":\"openttd_best_routes\","
         "\"description\":\"Query agy_bridge for the top profitable cargo routes on the current map.\","
         "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"limit\":{\"type\":\"integer\"}}}},"
        "{\"name\":\"openttd_mark_route\","
         "\"description\":\"Place LOAD and DROP signs on the map via agy_bridge for a cargo route.\","
         "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"fx\":{\"type\":\"integer\"},\"fy\":{\"type\":\"integer\"},\"tx\":{\"type\":\"integer\"},\"ty\":{\"type\":\"integer\"},\"cargo\":{\"type\":\"string\"}},\"required\":[\"fx\",\"fy\",\"tx\",\"ty\"]}},"
        "{\"name\":\"openttd_ai\","
         "\"description\":\"Manage OpenTTD AIs (list, start, or stop an AI company like AgyCoPilot).\","
         "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"action\":{\"type\":\"string\",\"enum\":[\"list\",\"start\",\"stop\"]},\"name\":{\"type\":\"string\"},\"company_id\":{\"type\":\"integer\"}},\"required\":[\"action\"]}}"
        "]}";
    send_rpc_result(id_raw, tools_json);
}

static void tool_status(OttdClient *c, const char *id_raw) {
    if (!ensure_connected(c, id_raw)) {
        return;
    }
    (void)ottd_client_poll_all(c, 1500);

    int active_clients = 0;
    for (size_t i = 0; i < OTTD_MAX_CLIENTS; i++) {
        if (c->clients[i].active) active_clients++;
    }
    int active_companies = 0;
    for (size_t i = 0; i < OTTD_MAX_COMPANIES; i++) {
        if (c->companies[i].active) active_companies++;
    }
    OttdYMD sd = ottd_date_to_ymd(c->welcome.start_date);
    OttdYMD cd = ottd_date_to_ymd(c->current_date);

    char text[2048];
    JsonBuf jb;
    json_buf_init(&jb, text, sizeof(text));
    json_buf_raw(&jb, "{\"connected\":true,\"host\":");
    json_buf_str(&jb, c->host);
    json_buf_fmt(&jb, ",\"port\":%u,\"protocol_version\":%u,\"server_name\":",
                 (unsigned)c->port, (unsigned)c->proto.protocol_version);
    json_buf_str(&jb, c->welcome.server_name);
    json_buf_raw(&jb, ",\"version\":");
    json_buf_str(&jb, c->welcome.version);
    json_buf_raw(&jb, ",\"dedicated\":");
    json_buf_bool(&jb, c->welcome.dedicated);
    json_buf_raw(&jb, ",\"landscape\":");
    json_buf_str(&jb, ottd_landscape_name(c->welcome.landscape));
    json_buf_fmt(&jb, ",\"seed\":%u,\"map_x\":%u,\"map_y\":%u,"
                      "\"start_date\":\"%04d-%02d-%02d\","
                      "\"current_date\":\"%04d-%02d-%02d\","
                      "\"clients\":%d,\"companies\":%d}",
                 c->welcome.seed,
                 (unsigned)c->welcome.map_x,
                 (unsigned)c->welcome.map_y,
                 sd.year, sd.month, sd.day,
                 cd.year, cd.month, cd.day,
                 active_clients, active_companies);
    send_tool_text(id_raw, text, false);
}

static void tool_companies(OttdClient *c, const char *id_raw) {
    if (!ensure_connected(c, id_raw)) {
        return;
    }
    (void)ottd_client_poll_all(c, 1500);

    char text[MCP_TEXT_CAP];
    JsonBuf jb;
    json_buf_init(&jb, text, sizeof(text));
    json_buf_raw(&jb, "{\"companies\":[");
    bool first = true;
    for (size_t i = 0; i < OTTD_MAX_COMPANIES; i++) {
        const OttdCompanyState *co = &c->companies[i];
        if (!co->active) continue;
        if (!first) json_buf_char(&jb, ',');
        first = false;
        json_buf_fmt(&jb, "{\"id\":%u,\"name\":", (unsigned)co->company_id);
        json_buf_str(&jb, co->name);
        json_buf_raw(&jb, ",\"manager\":");
        json_buf_str(&jb, co->manager);
        json_buf_raw(&jb, ",\"is_ai\":");
        json_buf_bool(&jb, co->is_ai);
        json_buf_fmt(&jb, ",\"inaugurated\":%u,\"protected\":", co->inaugurated_year);
        json_buf_bool(&jb, co->password_protected);
        if (co->has_economy) {
            json_buf_fmt(&jb, ",\"money\":%lld,\"loan\":%lld,\"income\":%lld,"
                              "\"delivered_cargo\":%u,\"value_last_q\":%lld,\"perf_last_q\":%u",
                         (long long)co->money, (long long)co->loan, (long long)co->income,
                         (unsigned)co->delivered_cargo_cur,
                         (long long)co->value_last_q, (unsigned)co->perf_last_q);
        }
        if (co->has_stats) {
            json_buf_fmt(&jb, ",\"vehicles\":{\"trains\":%u,\"lorries\":%u,\"buses\":%u,\"planes\":%u,\"ships\":%u},"
                              "\"stations\":{\"train\":%u,\"lorry\":%u,\"bus\":%u,\"airport\":%u,\"harbour\":%u}",
                         (unsigned)co->trains, (unsigned)co->lorries,
                         (unsigned)co->buses, (unsigned)co->planes, (unsigned)co->ships,
                         (unsigned)co->train_stations, (unsigned)co->lorry_stations,
                         (unsigned)co->bus_stops, (unsigned)co->airports, (unsigned)co->harbours);
        }
        json_buf_char(&jb, '}');
    }
    json_buf_raw(&jb, "]}");
    send_tool_text(id_raw, text, false);
}

static void tool_clients(OttdClient *c, const char *id_raw) {
    if (!ensure_connected(c, id_raw)) {
        return;
    }
    (void)ottd_client_poll_all(c, 1500);

    char text[MCP_TEXT_CAP];
    JsonBuf jb;
    json_buf_init(&jb, text, sizeof(text));
    json_buf_raw(&jb, "{\"clients\":[");
    bool first = true;
    for (size_t i = 0; i < OTTD_MAX_CLIENTS; i++) {
        const OttdClientInfo *cl = &c->clients[i];
        if (!cl->active) continue;
        OttdYMD jd = ottd_date_to_ymd(cl->join_date);
        if (!first) json_buf_char(&jb, ',');
        first = false;
        json_buf_fmt(&jb, "{\"id\":%u,\"name\":", cl->client_id);
        json_buf_str(&jb, cl->name);
        json_buf_raw(&jb, ",\"address\":");
        json_buf_str(&jb, cl->address);
        json_buf_fmt(&jb, ",\"company_id\":%u,\"join_date\":\"%04d-%02d-%02d\"}",
                     (unsigned)cl->company_id, jd.year, jd.month, jd.day);
    }
    json_buf_raw(&jb, "]}");
    send_tool_text(id_raw, text, false);
}

static void tool_rcon_exec(OttdClient *c, const char *id_raw, const char *cmd) {
    if (!ensure_connected(c, id_raw)) {
        return;
    }
    char out[MCP_TEXT_CAP];
    if (!ottd_client_rcon(c, cmd, out, sizeof(out), 4000)) {
        send_tool_text(id_raw,
                       c->last_error[0] ? c->last_error : "RCON failed",
                       true);
        return;
    }
    send_tool_text(id_raw, out[0] ? out : "(command completed with no output)", false);
}

static void tool_events(OttdClient *c, const char *id_raw) {
    if (c->connected) {
        (void)ottd_client_pump(c, 50);
    }
    char text[MCP_TEXT_CAP];
    JsonBuf jb;
    json_buf_init(&jb, text, sizeof(text));
    json_buf_raw(&jb, "{\"events\":[");
    for (size_t i = 0; i < c->event_count; i++) {
        size_t idx = (c->event_head + i) % OTTD_EVENT_RING_CAP;
        const OttdEvent *e = &c->events[idx];
        const char *kind = "unknown";
        switch (e->kind) {
            case OTTD_EVT_CHAT:       kind = "chat"; break;
            case OTTD_EVT_CONSOLE:    kind = "console"; break;
            case OTTD_EVT_GAMESCRIPT: kind = "gamescript"; break;
            case OTTD_EVT_NEWGAME:    kind = "newgame"; break;
            case OTTD_EVT_SHUTDOWN:   kind = "shutdown"; break;
        }
        if (i > 0) json_buf_char(&jb, ',');
        json_buf_raw(&jb, "{\"kind\":");
        json_buf_str(&jb, kind);
        json_buf_raw(&jb, ",\"source\":");
        json_buf_str(&jb, e->source);
        json_buf_raw(&jb, ",\"text\":");
        json_buf_str(&jb, e->text);
        json_buf_char(&jb, '}');
    }
    json_buf_raw(&jb, "]}");
    send_tool_text(id_raw, text, false);
}

static void handle_tools_call(OttdClient *c, const char *id_raw, const char *params_raw) {
    char tool_name[128];
    if (!json_get_string(params_raw, "name", tool_name, sizeof(tool_name))) {
        send_rpc_error(id_raw, -32602, "Missing tool name");
        return;
    }
    char args[8192];
    if (!json_get_raw(params_raw, "arguments", args, sizeof(args))) {
        snprintf(args, sizeof(args), "{}");
    }

    if (strcmp(tool_name, "openttd_status") == 0) {
        tool_status(c, id_raw);
    } else if (strcmp(tool_name, "openttd_companies") == 0) {
        tool_companies(c, id_raw);
    } else if (strcmp(tool_name, "openttd_clients") == 0) {
        tool_clients(c, id_raw);
    } else if (strcmp(tool_name, "openttd_rcon") == 0) {
        char cmd[OTTD_MAX_RCON_LEN];
        if (!json_get_string(args, "command", cmd, sizeof(cmd)) || cmd[0] == '\0') {
            send_tool_text(id_raw, "Missing required argument: command", true);
            return;
        }
        tool_rcon_exec(c, id_raw, cmd);
    } else if (strcmp(tool_name, "openttd_pause") == 0) {
        bool paused = false;
        if (!json_get_bool(args, "paused", &paused)) {
            send_tool_text(id_raw, "Missing required boolean argument: paused", true);
            return;
        }
        tool_rcon_exec(c, id_raw, paused ? "pause" : "unpause");
    } else if (strcmp(tool_name, "openttd_save") == 0) {
        char fname[128];
        if (!json_get_string(args, "filename", fname, sizeof(fname)) || fname[0] == '\0') {
            send_tool_text(id_raw, "Missing required argument: filename", true);
            return;
        }
        char cmd[256];
        snprintf(cmd, sizeof(cmd), "save %s", fname);
        tool_rcon_exec(c, id_raw, cmd);
    } else if (strcmp(tool_name, "openttd_setting") == 0) {
        char name[128];
        char val[128];
        if (!json_get_string(args, "name", name, sizeof(name)) || name[0] == '\0') {
            send_tool_text(id_raw, "Missing required argument: name", true);
            return;
        }
        char cmd[320];
        if (json_get_string(args, "value", val, sizeof(val)) && val[0] != '\0') {
            snprintf(cmd, sizeof(cmd), "setting %s %s", name, val);
        } else {
            snprintf(cmd, sizeof(cmd), "setting %s", name);
        }
        tool_rcon_exec(c, id_raw, cmd);
    } else if (strcmp(tool_name, "openttd_chat") == 0) {
        char msg[OTTD_MAX_CHAT_LEN];
        char dest_str[32] = "broadcast";
        int64_t dest_id = 0;
        if (!json_get_string(args, "message", msg, sizeof(msg)) || msg[0] == '\0') {
            send_tool_text(id_raw, "Missing required argument: message", true);
            return;
        }
        (void)json_get_string(args, "destination", dest_str, sizeof(dest_str));
        (void)json_get_i64(args, "dest_id", &dest_id);
        OttdChatDest dest = OTTD_DEST_BROADCAST;
        if (strcmp(dest_str, "team") == 0) dest = OTTD_DEST_TEAM;
        else if (strcmp(dest_str, "client") == 0) dest = OTTD_DEST_CLIENT;
        if (!ensure_connected(c, id_raw)) {
            return;
        }
        if (!ottd_client_chat(c, dest, (uint32_t)(dest_id > 0 ? dest_id : 0), msg)) {
            send_tool_text(id_raw, c->last_error[0] ? c->last_error : "Chat send failed", true);
            return;
        }
        send_tool_text(id_raw, "Chat message sent.", false);
    } else if (strcmp(tool_name, "openttd_gamescript") == 0) {
        char jpayload[OTTD_MAX_GS_JSON_LEN];
        int64_t timeout_ms = 1200;
        if (!json_get_string(args, "json", jpayload, sizeof(jpayload)) || jpayload[0] == '\0') {
            send_tool_text(id_raw, "Missing required argument: json", true);
            return;
        }
        (void)json_get_i64(args, "timeout_ms", &timeout_ms);
        if (timeout_ms < 0) timeout_ms = 0;
        if (timeout_ms > 10000) timeout_ms = 10000;
        if (!ensure_connected(c, id_raw)) {
            return;
        }
        char reply[OTTD_MAX_GS_JSON_LEN];
        if (!ottd_client_gamescript(c, jpayload, reply, sizeof(reply), (int)timeout_ms)) {
            send_tool_text(id_raw, c->last_error[0] ? c->last_error : "GameScript send failed", true);
            return;
        }
        send_tool_text(id_raw,
                       reply[0] ? reply : "{\"sent\":true,\"reply\":null}",
                       false);
    } else if (strcmp(tool_name, "openttd_events") == 0) {
        tool_events(c, id_raw);
    } else if (strcmp(tool_name, "openttd_ping") == 0) {
        if (!ensure_connected(c, id_raw)) {
            return;
        }
        double rtt = ottd_client_ping(c, 2000);
        if (rtt < 0.0) {
            send_tool_text(id_raw, c->last_error[0] ? c->last_error : "Ping failed", true);
            return;
        }
        char text[128];
        snprintf(text, sizeof(text), "{\"pong\":true,\"rtt_ms\":%.3f}", rtt);
        send_tool_text(id_raw, text, false);
    } else if (strcmp(tool_name, "openttd_best_routes") == 0) {
        int64_t limit = 4;
        json_get_i64(args, "limit", &limit);
        if (limit < 1 || limit > 5) limit = 4;
        if (!ensure_connected(c, id_raw)) return;
        char payload[128];
        snprintf(payload, sizeof(payload), "{\"op\":\"best_routes\",\"limit\":%lld}", (long long)limit);
        char reply[OTTD_MAX_GS_JSON_LEN];
        if (!ottd_client_gamescript(c, payload, reply, sizeof(reply), 2000)) {
            send_tool_text(id_raw, c->last_error[0] ? c->last_error : "GameScript query failed", true);
            return;
        }
        send_tool_text(id_raw, reply[0] ? reply : "{\"sent\":true,\"reply\":null}", false);
    } else if (strcmp(tool_name, "openttd_mark_route") == 0) {
        int64_t fx = 0, fy = 0, tx = 0, ty = 0;
        if (!json_get_i64(args, "fx", &fx) || !json_get_i64(args, "fy", &fy) ||
            !json_get_i64(args, "tx", &tx) || !json_get_i64(args, "ty", &ty)) {
            send_tool_text(id_raw, "Missing required coordinates fx, fy, tx, ty", true);
            return;
        }
        char cargo[32] = "CARGO";
        json_get_string(args, "cargo", cargo, sizeof(cargo));
        if (!ensure_connected(c, id_raw)) return;
        char payload[256];
        snprintf(payload, sizeof(payload),
                 "{\"op\":\"mark_route\",\"fx\":%lld,\"fy\":%lld,\"tx\":%lld,\"ty\":%lld,\"cargo\":\"%s\"}",
                 (long long)fx, (long long)fy, (long long)tx, (long long)ty, cargo);
        char reply[OTTD_MAX_GS_JSON_LEN];
        if (!ottd_client_gamescript(c, payload, reply, sizeof(reply), 2000)) {
            send_tool_text(id_raw, c->last_error[0] ? c->last_error : "GameScript mark_route failed", true);
            return;
        }
        send_tool_text(id_raw, reply[0] ? reply : "{\"sent\":true,\"reply\":null}", false);
    } else if (strcmp(tool_name, "openttd_ai") == 0) {
        char action[16] = {0};
        if (!json_get_string(args, "action", action, sizeof(action))) {
            send_tool_text(id_raw, "Missing required parameter 'action'", true);
            return;
        }
        char cmd[128] = {0};
        if (strcmp(action, "list") == 0) {
            snprintf(cmd, sizeof(cmd), "list_ai");
        } else if (strcmp(action, "start") == 0) {
            char name[64] = "AgyCoPilot";
            json_get_string(args, "name", name, sizeof(name));
            snprintf(cmd, sizeof(cmd), "start_ai %s", name);
        } else if (strcmp(action, "stop") == 0) {
            int64_t cid = 1;
            json_get_i64(args, "company_id", &cid);
            snprintf(cmd, sizeof(cmd), "stop_ai %lld", (long long)cid);
        } else {
            send_tool_text(id_raw, "Invalid action (use list, start, or stop)", true);
            return;
        }
        tool_rcon_exec(c, id_raw, cmd);
    } else {
        send_rpc_error(id_raw, -32601, "Unknown tool");
    }
}

int main(void) {
    OttdClient client;
    ottd_client_init(&client);
    ottd_client_load_defaults(&client);

    static char line[MCP_LINE_CAP];
    while (fgets(line, sizeof(line), stdin) != NULL) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1U] == '\n' || line[len - 1U] == '\r')) {
            line[--len] = '\0';
        }
        if (len == 0) {
            continue;
        }

        char method[128];
        if (!json_get_string(line, "method", method, sizeof(method))) {
            continue;
        }
        char id_raw[128];
        bool has_id = json_get_id_raw(line, id_raw, sizeof(id_raw));

        if (strcmp(method, "notifications/initialized") == 0 ||
            strcmp(method, "notifications/cancelled") == 0) {
            continue;
        }

        if (strcmp(method, "initialize") == 0) {
            const char *resp =
                "{\"protocolVersion\":\"2024-11-05\","
                "\"capabilities\":{\"tools\":{\"listChanged\":false}},"
                "\"serverInfo\":{\"name\":\"openttd-mcp\",\"version\":\"1.0.0\"}}";
            if (has_id) send_rpc_result(id_raw, resp);
        } else if (strcmp(method, "ping") == 0) {
            if (has_id) send_rpc_result(id_raw, "{}");
        } else if (strcmp(method, "tools/list") == 0) {
            if (has_id) handle_tools_list(id_raw);
        } else if (strcmp(method, "tools/call") == 0) {
            char params[16384];
            if (!json_get_raw(line, "params", params, sizeof(params))) {
                snprintf(params, sizeof(params), "{}");
            }
            if (has_id) handle_tools_call(&client, id_raw, params);
        } else if (has_id) {
            send_rpc_error(id_raw, -32601, "Method not found");
        }
    }

    ottd_client_disconnect(&client);
    return 0;
}
