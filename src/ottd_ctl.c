#include "ottd_client.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_usage(void) {
    puts("Usage: ottd-ctl <command> [args...]");
    puts("  status                  Show server, map, date, client & company counts");
    puts("  companies               List companies with economy & vehicle counts");
    puts("  clients                 List connected clients");
    puts("  rcon <cmd>              Execute an OpenTTD console command");
    puts("  chat <message>          Broadcast a chat message");
    puts("  gs <json>               Send JSON payload to GameScript & print reply");
    puts("  ping                    Measure Admin Port RTT in milliseconds");
}

int main(int argc, char **argv) {
    if (argc < 2) {
        print_usage();
        return 1;
    }

    OttdClient c;
    ottd_client_init(&c);
    ottd_client_load_defaults(&c);

    if (!ottd_client_connect(&c, 3000)) {
        fprintf(stderr, "ERROR: %s\n", c.last_error);
        return 2;
    }

    const char *cmd = argv[1];
    int rc = 0;

    if (strcmp(cmd, "status") == 0) {
        (void)ottd_client_poll_all(&c, 1500);
        OttdYMD sd = ottd_date_to_ymd(c.welcome.start_date);
        OttdYMD cd = ottd_date_to_ymd(c.current_date);
        int nc = 0, nco = 0;
        for (size_t i = 0; i < OTTD_MAX_CLIENTS; i++) if (c.clients[i].active) nc++;
        for (size_t i = 0; i < OTTD_MAX_COMPANIES; i++) if (c.companies[i].active) nco++;
        printf("Server:    %s (%s, proto v%u, dedicated=%s)\n",
               c.welcome.server_name, c.welcome.version,
               (unsigned)c.proto.protocol_version,
               c.welcome.dedicated ? "yes" : "no");
        printf("Map:       %ux%u %s (seed %u)\n",
               (unsigned)c.welcome.map_x, (unsigned)c.welcome.map_y,
               ottd_landscape_name(c.welcome.landscape), c.welcome.seed);
        printf("Dates:     start %04d-%02d-%02d | current %04d-%02d-%02d\n",
               sd.year, sd.month, sd.day, cd.year, cd.month, cd.day);
        printf("Active:    %d client(s), %d compan(ies)\n", nc, nco);
    } else if (strcmp(cmd, "companies") == 0) {
        (void)ottd_client_poll_all(&c, 1500);
        int found = 0;
        for (size_t i = 0; i < OTTD_MAX_COMPANIES; i++) {
            const OttdCompanyState *co = &c.companies[i];
            if (!co->active) continue;
            found++;
            printf("#%u %s (mgr: %s, ai=%s) money=%lld loan=%lld income=%lld trains=%u lorries=%u buses=%u planes=%u ships=%u\n",
                   (unsigned)co->company_id, co->name, co->manager,
                   co->is_ai ? "yes" : "no",
                   (long long)co->money, (long long)co->loan, (long long)co->income,
                   (unsigned)co->trains, (unsigned)co->lorries, (unsigned)co->buses,
                   (unsigned)co->planes, (unsigned)co->ships);
        }
        if (!found) puts("(no active companies)");
    } else if (strcmp(cmd, "clients") == 0) {
        (void)ottd_client_poll_all(&c, 1500);
        int found = 0;
        for (size_t i = 0; i < OTTD_MAX_CLIENTS; i++) {
            const OttdClientInfo *cl = &c.clients[i];
            if (!cl->active) continue;
            found++;
            printf("#%u %s (%s) company=%u\n",
                   cl->client_id, cl->name, cl->address, (unsigned)cl->company_id);
        }
        if (!found) puts("(no connected clients)");
    } else if (strcmp(cmd, "rcon") == 0 && argc >= 3) {
        char out[16384];
        if (!ottd_client_rcon(&c, argv[2], out, sizeof(out), 4000)) {
            fprintf(stderr, "ERROR: %s\n", c.last_error);
            rc = 3;
        } else {
            fputs(out, stdout);
        }
    } else if (strcmp(cmd, "chat") == 0 && argc >= 3) {
        if (!ottd_client_chat(&c, OTTD_DEST_BROADCAST, 0, argv[2])) {
            fprintf(stderr, "ERROR: %s\n", c.last_error);
            rc = 3;
        } else {
            puts("Chat sent.");
        }
    } else if (strcmp(cmd, "gs") == 0 && argc >= 3) {
        char reply[OTTD_MAX_GS_JSON_LEN];
        if (!ottd_client_gamescript(&c, argv[2], reply, sizeof(reply), 1500)) {
            fprintf(stderr, "ERROR: %s\n", c.last_error);
            rc = 3;
        } else if (reply[0]) {
            puts(reply);
        } else {
            puts("(sent; no GameScript reply)");
        }
    } else if (strcmp(cmd, "ping") == 0) {
        double rtt = ottd_client_ping(&c, 2000);
        if (rtt < 0.0) {
            fprintf(stderr, "ERROR: %s\n", c.last_error);
            rc = 3;
        } else {
            printf("pong %.3f ms\n", rtt);
        }
    } else {
        print_usage();
        rc = 1;
    }

    ottd_client_disconnect(&c);
    return rc;
}
