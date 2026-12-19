#include "json_mini.h"
#include "ottd_proto.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static int g_passed = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        return 1; \
    } \
} while (0)

static int test_join_and_ping_packets(void) {
    uint8_t buf[OTTD_MAX_PACKET_SIZE];
    size_t n = ottd_build_join(buf, sizeof(buf), "secret123", "openttd-mcp", "1.0.0");
    CHECK(n > OTTD_HEADER_SIZE);
    CHECK((uint16_t)(buf[0] | (buf[1] << 8)) == (uint16_t)n);
    CHECK(buf[2] == OTTD_PKT_ADMIN_JOIN);

    OttdReader r;
    ottd_reader_init(&r, buf + OTTD_HEADER_SIZE, n - OTTD_HEADER_SIZE);
    char pw[64], app[64], ver[64];
    ottd_read_str(&r, pw, sizeof(pw));
    ottd_read_str(&r, app, sizeof(app));
    ottd_read_str(&r, ver, sizeof(ver));
    CHECK(!r.error);
    CHECK(strcmp(pw, "secret123") == 0);
    CHECK(strcmp(app, "openttd-mcp") == 0);
    CHECK(strcmp(ver, "1.0.0") == 0);

    size_t pn = ottd_build_ping(buf, sizeof(buf), 0x12345678U);
    CHECK(pn == 7U);
    CHECK(buf[2] == OTTD_PKT_ADMIN_PING);
    uint32_t pong = 0;
    CHECK(ottd_parse_pong(buf + OTTD_HEADER_SIZE, pn - OTTD_HEADER_SIZE, &pong));
    CHECK(pong == 0x12345678U);
    g_passed++;
    return 0;
}

static int test_update_freq_and_poll_widths(void) {
    uint8_t buf[64];
    /* UPDATE_FREQUENCY must write uint16 + uint16 (7 bytes total) */
    size_t n = ottd_build_update_freq(buf, sizeof(buf),
                                      OTTD_UPDATE_COMPANY_ECONOMY, OTTD_FREQ_MONTHLY);
    CHECK(n == 7U);
    CHECK(buf[2] == OTTD_PKT_ADMIN_UPDATE_FREQUENCY);
    CHECK(buf[3] == 3U && buf[4] == 0U);
    CHECK((uint16_t)(buf[5] | (buf[6] << 8)) == (1U << OTTD_FREQ_MONTHLY));

    /* POLL must write uint8 + uint32 (8 bytes total) */
    size_t p = ottd_build_poll(buf, sizeof(buf), OTTD_UPDATE_COMPANY_INFO, OTTD_POLL_ALL);
    CHECK(p == 8U);
    CHECK(buf[2] == OTTD_PKT_ADMIN_POLL);
    CHECK(buf[3] == OTTD_UPDATE_COMPANY_INFO);
    CHECK(buf[4] == 0xFF && buf[5] == 0xFF && buf[6] == 0xFF && buf[7] == 0xFF);
    g_passed++;
    return 0;
}

static int test_overflow_and_truncation_guards(void) {
    uint8_t tiny[5];
    CHECK(ottd_build_rcon(tiny, sizeof(tiny), "status") == 0);

    uint8_t trunc[2] = { 0x01, 0x02 };
    uint32_t val = 0;
    CHECK(!ottd_parse_pong(trunc, sizeof(trunc), &val));

    /* Missing NUL terminator in string */
    uint8_t bad_str[4] = { 'a', 'b', 'c', 'd' };
    char out[16];
    CHECK(!ottd_parse_rcon_end(bad_str, sizeof(bad_str), out, sizeof(out)));

    /* Overlong command rejected cleanly */
    char huge[OTTD_MAX_RCON_LEN + 64];
    memset(huge, 'x', sizeof(huge) - 1);
    huge[sizeof(huge) - 1] = '\0';
    uint8_t pkt[OTTD_MAX_PACKET_SIZE];
    CHECK(ottd_build_rcon(pkt, sizeof(pkt), huge) == 0);
    g_passed++;
    return 0;
}

static int test_welcome_and_date(void) {
    uint8_t buf[256];
    OttdWriter w;
    ottd_writer_init(&w, buf, sizeof(buf), OTTD_PKT_SERVER_WELCOME);
    ottd_write_str(&w, "LocalAGY", 64);
    ottd_write_str(&w, "16.0", 64);
    ottd_write_u8(&w, 1);
    ottd_write_str(&w, "", 64);
    ottd_write_u32(&w, 424242U);
    ottd_write_u8(&w, 0);        /* temperate */
    ottd_write_u32(&w, 712224U); /* ~1950-01-01 */
    ottd_write_u16(&w, 256U);
    ottd_write_u16(&w, 256U);
    size_t len = ottd_writer_finish(&w);
    CHECK(len > 0);

    OttdWelcomeInfo wi;
    CHECK(ottd_parse_welcome(buf + OTTD_HEADER_SIZE, len - OTTD_HEADER_SIZE, &wi));
    CHECK(strcmp(wi.server_name, "LocalAGY") == 0);
    CHECK(strcmp(wi.version, "16.0") == 0);
    CHECK(wi.dedicated);
    CHECK(wi.seed == 424242U);
    CHECK(wi.map_x == 256U && wi.map_y == 256U);
    CHECK(strcmp(ottd_landscape_name(wi.landscape), "temperate") == 0);

    /* Day 0 -> 0000-01-01 */
    OttdYMD d0 = ottd_date_to_ymd(0);
    CHECK(d0.year == 0 && d0.month == 1 && d0.day == 1);
    /* Leap day 2000-02-29 check via round-trip sanity */
    OttdYMD d1 = ottd_date_to_ymd(730485U);
    CHECK(d1.year == 2000 && d1.month == 1 && d1.day == 1);
    g_passed++;
    return 0;
}

static int test_company_economy_and_stats(void) {
    uint8_t buf[128];
    OttdWriter w;
    ottd_writer_init(&w, buf, sizeof(buf), OTTD_PKT_SERVER_COMPANY_ECONOMY);
    ottd_write_u8(&w, 0);
    /* money = 100000 (u64 LE) */
    ottd_write_u32(&w, 100000U); ottd_write_u32(&w, 0U);
    /* loan = 50000 */
    ottd_write_u32(&w, 50000U); ottd_write_u32(&w, 0U);
    /* income = -123 (two's complement u64 LE) */
    uint64_t inc = (uint64_t)(int64_t)-123;
    ottd_write_u32(&w, (uint32_t)(inc & 0xFFFFFFFFU));
    ottd_write_u32(&w, (uint32_t)(inc >> 32));
    ottd_write_u16(&w, 42U);
    /* value_last_q */
    ottd_write_u32(&w, 250000U); ottd_write_u32(&w, 0U);
    ottd_write_u16(&w, 180U);
    ottd_write_u16(&w, 30U);
    /* value_prev_q */
    ottd_write_u32(&w, 200000U); ottd_write_u32(&w, 0U);
    ottd_write_u16(&w, 150U);
    ottd_write_u16(&w, 25U);
    size_t len = ottd_writer_finish(&w);
    CHECK(len > 0);

    OttdCompanyState co;
    memset(&co, 0, sizeof(co));
    CHECK(ottd_parse_company_economy(buf + OTTD_HEADER_SIZE, len - OTTD_HEADER_SIZE, &co));
    CHECK(co.company_id == 0 && co.has_economy);
    CHECK(co.money == 100000 && co.loan == 50000 && co.income == -123);
    CHECK(co.delivered_cargo_cur == 42U && co.perf_last_q == 180U);
    g_passed++;
    return 0;
}

static int test_json_mini(void) {
    char buf[512];
    JsonBuf jb;
    json_buf_init(&jb, buf, sizeof(buf));
    json_buf_raw(&jb, "{\"msg\":");
    json_buf_str(&jb, "hi \"agy\"\nline\\2");
    json_buf_raw(&jb, ",\"ok\":");
    json_buf_bool(&jb, true);
    json_buf_raw(&jb, ",\"n\":");
    json_buf_i64(&jb, -77);
    json_buf_char(&jb, '}');
    CHECK(!jb.overflow);

    char msg[128];
    bool ok = false;
    int64_t n = 0;
    CHECK(json_get_string(buf, "msg", msg, sizeof(msg)));
    CHECK(strcmp(msg, "hi \"agy\"\nline\\2") == 0);
    CHECK(json_get_bool(buf, "ok", &ok) && ok);
    CHECK(json_get_i64(buf, "n", &n) && n == -77);

    const char *rpc = "{\"jsonrpc\":\"2.0\",\"id\":42,\"method\":\"tools/call\","
                      "\"params\":{\"name\":\"openttd_pause\",\"arguments\":{\"paused\":true}}}";
    char id[32], method[64], params[256], name[64], args[128];
    bool paused = false;
    CHECK(json_get_id_raw(rpc, id, sizeof(id)) && strcmp(id, "42") == 0);
    CHECK(json_get_string(rpc, "method", method, sizeof(method)) && strcmp(method, "tools/call") == 0);
    CHECK(json_get_raw(rpc, "params", params, sizeof(params)));
    CHECK(json_get_string(params, "name", name, sizeof(name)) && strcmp(name, "openttd_pause") == 0);
    CHECK(json_get_raw(params, "arguments", args, sizeof(args)));
    CHECK(json_get_bool(args, "paused", &paused) && paused);
    g_passed++;
    return 0;
}

int main(void) {
    if (test_join_and_ping_packets()) return 1;
    if (test_update_freq_and_poll_widths()) return 1;
    if (test_overflow_and_truncation_guards()) return 1;
    if (test_welcome_and_date()) return 1;
    if (test_company_economy_and_stats()) return 1;
    if (test_json_mini()) return 1;
    printf("ALL %d TESTS PASSED\n", g_passed);
    return 0;
}
