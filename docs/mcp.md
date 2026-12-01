# MCP server

OpenHantek can serve the [Model Context Protocol](https://modelcontextprotocol.io) so an AI
assistant such as Claude Code can read and control the oscilloscope. The server runs inside
the application, because only one process can own the USB device, and every change the
assistant makes appears in the window as it happens.

## Turning it on

- Open *Settings › MCP server* and tick **Enable the MCP server**. The choice is remembered and
  takes effect immediately; the page shows whether the server is listening.
- Or start the program with `--mcp <port>` to serve for that session only.

The server listens on `127.0.0.1` only, at `http://127.0.0.1:47321/mcp` by default. The port
can be changed on the same settings page.

## Connecting Claude Code

Click **Copy Claude Code command** on *Settings › MCP server* and run what it copied in a
terminal:

```bash
claude mcp add --transport http openhantek http://127.0.0.1:47321/mcp --header "Authorization: Bearer <token>"
```

The token is generated once and stored in the application settings (`mcp/token`); requests
without it are refused with 401.

## Tools

| Tool | Does |
|---|---|
| `get_status` | Device, run state, sample rate, timebase, trigger, every channel's setup, cursors, spectrum settings |
| `get_measurements` | The automatic measurements, optionally with statistics, over the screen or the A–B gate |
| `get_waveform` | Samples of one channel in a time window, reduced to min/max buckets when long |
| `get_spectrum` | Strongest tones per channel, optionally a reduced spectrum trace |
| `get_screenshot` | PNG of the plot or the whole workspace |
| `configure_channel` | Enable, V/div, probe, coupling, position, invert, MATH operation |
| `configure_timebase` | s/div and trigger position |
| `configure_trigger` | Mode, source, edge, level, noise filter |
| `run`, `stop` | Continuous acquisition on or off |
| `autoset` | Same as the Auto setup button |
| `capture_single` | Arm a single shot, wait for the trigger, return its measurements |
| `set_view` | Switch the window between the time view, the spectrum and XY |
| `set_zoom` | Magnify a time window around an event, or show the whole record again |
| `set_cursors` | Place time cursors A/B and the level cursors; the readout shows Δt, 1/Δt and ΔV |
| `set_display` | Grid, phosphor persistence and the histogram |

The last four exist so an assistant can show you what it found: ask "what happened at the
falling edge?" and it can zoom there and put the cursors on it in your window.

Scales snap to the steps the instrument offers; replies state the value actually applied.

Not exposed: offset calibration (it writes to the device's EEPROM), raw USB commands, loading
or saving settings files, and writing files anywhere.

## Protocol

Streamable HTTP, JSON responses only. Both the stateless 2026-07-28 revision (`server/discover`,
`MCP-Protocol-Version`, `Mcp-Method` and `Mcp-Name` headers) and the earlier
`initialize` handshake (2025-11-25, 2025-06-18, 2025-03-26) are accepted. Requests whose
`Origin` or `Host` is not a loopback address are refused with 403.
