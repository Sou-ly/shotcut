# Oneshot

This branch is **Oneshot**, a Cursor-style AI video editor built on Shotcut. The upstream `master` branch is left untouched, so it can keep syncing with official Shotcut.

The design docs, research, decisions, API spec and handoff notes live in the server repo: **https://github.com/Sou-ly/oneshot-cloud/tree/main/docs**. Start with `docs/README.md`. The client architecture below is also summarized in `docs/architecture.md` there.

## Status (2026-11-30): working prototype

| Works | Not yet |
|---|---|
| Agent panel (View → Oneshot, Ctrl+Shift+L): Ask, Review and Oneshot modes, streaming chat, tool loop | ⌘K inline edit, Tab predictions, background agents |
| Tool Gateway: every agent edit is policy-checked, undoable, and a whole turn is one Ctrl+Z | Agent cursor on the ruler, param flashes |
| Activity Bus and activity feed; live clip outlines on the timeline (working, changed, pending) | Review per hunk (today: accept or reject the whole turn) |
| Timeline tools: project map, focus, add, split, trim, remove, move, marker | Filters, keyframes, text, audio ducking tools |
| `generate_media` through the Oneshot API: the file lands in `generated/` with a `.gen.json` and goes onto the timeline | Media index (transcripts, shots, search), frame rendering for the agent |
| The same tools over MCP for Claude Code and others (`oneshot_*`), through the same gateway | Production sign-in (Firebase exchanger), keychain token storage |

## Code layout (`src/oneshot/`)

```
oneshot.cpp/.h        install(): the single hook MainWindow calls. Keeps the fork's diff to upstream small.
gateway/
  toolgateway         one entry point for every agent action: policy (Ask/Review/Oneshot), intent →
                      run → applied events, one undo macro per turn, accept/reject of a pending turn
  activitybus         process-wide event stream (intent, applied, pending, committed, rejected, failed)
  presence            Activity Bus → per-clip highlight state for Clip.qml (oneshotPresence)
tools/
  timelinetools       project_map, get_focus, add_clip, split_clip, trim_clip, remove_clip, move_clip,
                      add_marker. Each edit pushes Shotcut's own QUndoCommands.
cloud/
  oneshotapi          client for the Oneshot API: server URL, device sign-in, generations
agent/
  agentdock           the agent panel and its tool loop; registers generate_media
```

Changes outside `src/oneshot/` (keep this list short so upstream merges stay easy):
- `src/CMakeLists.txt`: the source files above.
- `src/mainwindow.cpp`: one `Oneshot::install()` call and the dock placement.
- `src/mcp/mcpserver.h`: `registerTool()`, so the gateway tools are offered over MCP.
- `src/docks/timelinedock.cpp`: the `oneshotPresence` QML context property.
- `src/qml/views/timeline/Clip.qml`, `Track.qml`: the `agentState` outline.

## How the pieces fit

- **The app never calls a model vendor.** Chat goes to the Oneshot API's OpenAI-compatible endpoint through Shotcut's existing `Coproducer::OpenAiCompatibleProvider`, with model `oneshot/agent` (a role; the server picks the model). Generation goes through `OneshotApi`.
- **Every write goes through the Tool Gateway**, whether it comes from the panel, from a finished generation, or from an MCP client. That's what makes edits undoable, policy-checked and visible.
- **One turn is one undo step.** The gateway opens an undo macro on a turn's first write and closes it when the turn ends.
- **Review mode** applies changes live (you can play them) and marks them pending. Accept keeps them; Reject undoes the turn, as long as it's still the newest undo step.

## Build and run on macOS

```bash
oneshot/dev-macos.sh deps      # once: Homebrew Qt 6, MLT 7, FFmpeg, ...
oneshot/dev-macos.sh build     # build/mac, with QML linked from the source tree
(cd ../oneshot-cloud && npm install && npm run dev)   # local server, fakes, no accounts
oneshot/dev-macos.sh run
```

Then open **View → Oneshot** (Ctrl+Shift+L), click **Sign in**, and approve in the browser page that opens (the local server serves it at `/device`).

The local server's fake model can script exact tool calls, so you can try every tool without an API key:

```
[[tool:add_clip {"path":"/Users/me/Movies/a.mp4"}]] [[tool:split_clip {"track":0,"clip":0,"at_seconds":2}]]
```

For a real model locally, start the server with `LOCAL_LLM_URL=http://localhost:11434/v1` (Ollama) or `OPENROUTER_API_KEY`.

### Developer hooks

| Variable | Effect |
|---|---|
| `ONESHOT_API_URL` | Server URL. Also settable in the panel (Server…). |
| `ONESHOT_TOKEN` | Skip sign-in, e.g. `dev:me:studio` against the local server. |
| `ONESHOT_AUTORUN` | Send this prompt once at startup. With `ONESHOT_TOKEN` it gives scripted end-to-end runs; the log shows `[agent]` and `[activity]` lines. |

The log is `~/Library/Application Support/Meltytech/Shotcut/shotcut-log.txt` (or stdout).

### Drive it like an external agent

Help → Copy MCP Endpoint gives `http://127.0.0.1:<port>/mcp`. The `oneshot_*` tools there go through the same gateway, so their edits show in the activity feed and on the timeline.
