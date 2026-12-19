# openttd-mcp

Zero-dependency, pure **C11** Model Context Protocol (MCP) server and CLI controller connecting **Google Antigravity (`agy`)** directly to **OpenTTD** via the official binary TCP Admin Port (port `3977`).

## Features
- **Pure C11, zero runtime dependencies** — uses only POSIX sockets and libc (`-Wall -Wextra -Werror -O2`, full PIE/RELRO/FORTIFY hardening).
- **Zero-heap wire parser & JSON engine** — fixed bounds-checked buffers, zero `malloc`/`free` in protocol hot paths.
- **Direct OpenTTD Admin Port support** (`src/ottd_proto.c`, `src/ottd_client.c`):
  - Handshake, protocol capability negotiation, automatic event subscriptions
  - Live telemetry polling (date, clients, companies, economy, vehicle/station stats)
  - Full RCON console command execution (`pause`, `unpause`, `save`, `setting`, `newgame`, etc.)
  - In-game chat broadcast/team/private messaging
  - Ping RTT measurement
  - Bidirectional `AdminGameScript` / `ServerGameScript` JSON channel
- **11 MCP Tools for `agy`** (`openttd-mcp`):
  - `openttd_status`, `openttd_companies`, `openttd_clients`
  - `openttd_rcon`, `openttd_pause`, `openttd_save`, `openttd_setting`
  - `openttd_chat`, `openttd_gamescript`, `openttd_events`, `openttd_ping`
- **Standalone CLI** (`ottd-ctl`): `status`, `companies`, `clients`, `rcon <cmd>`, `chat <msg>`, `gs <json>`, `ping`.
- **Optional GameScript Adapter** (`gamescript/agy_bridge/`): OpenTTD-native Squirrel script that exposes `ping`, `summary`, `towns`, `sign`, `news`, and `fund_town` directly inside the live map via `openttd_gamescript`.

## Build & Test
```bash
make all
make test
make sanitize
make install   # installs openttd-mcp & ottd-ctl to ~/.local/bin
```

## Configuration
Read from `~/.config/openttd-mcp/config` (`chmod 600`) or environment variables (`OPENTTD_HOST`, `OPENTTD_PORT`, `OPENTTD_PASSWORD`):
```ini
host=127.0.0.1
port=3977
password=<your-local-admin-password>
```

> **Security note:** Bind OpenTTD's Admin Port to loopback (`127.0.0.1`) when using `allow_insecure_admin_login = true`. Never expose an unencrypted Admin Port password to the public Internet.

## MCP Registration (`~/.gemini/config/mcp_config.json`)
```json
{
  "mcpServers": {
    "openttd": {
      "command": "/home/randombro/.local/bin/openttd-mcp",
      "disabled": false
    }
  }
}
```

## License
MIT
