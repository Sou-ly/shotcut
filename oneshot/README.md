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

## The window

The Oneshot window follows the mockup (`docs/design/mockups/main.html` in oneshot-cloud): a top bar (project, Ask/Review/Oneshot, 5-hour usage, Export), Media on the left (Media / References / Generated), the player in the centre, the agent on the right (conversation, Plan, Activity, review bar, composer with selection chips), and the timeline across the bottom. Shotcut's other panels and its toolbar are hidden but still in the View menu; **View → Oneshot Layout** (Ctrl+Alt+0) puts the layout back. Colours and fonts come from one place, `src/oneshot/ui/theme.h`.

## Who drives the editor

The ⋯ menu in the agent panel picks the agent. Whatever drives, every edit goes through the Tool Gateway, so it is undoable, follows Ask/Review/Oneshot, and shows live in the panel.

| Agent | Who thinks | What uses the user's Oneshot plan |
|---|---|---|
| Oneshot Cloud (default) | The model the Oneshot API picks for `oneshot/agent` | Agent requests and media generation |
| Local model | Any OpenAI-compatible server the user runs (Ollama, LM Studio, llama.cpp), called directly | Media generation only |
| Claude Code or another MCP agent | The external agent, through the `oneshot_*` MCP tools | Media generation only |

External agents connect to `http://127.0.0.1:47680/mcp` (fixed port, setting `oneshot/mcpPort`) with a bearer token made once per install (`oneshot/mcpToken`). The panel shows the ready-made `claude mcp add …` command and an `mcpServers` JSON for Cursor and others. Every MCP request needs the token, including Shotcut's own Coproducer client, which sends it automatically. A burst of edits from an external agent becomes one turn after 4 seconds of quiet: one undo step, and reviewable in Review mode. Ask mode refuses its writes.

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
  agentdock           the agent loop; registers generate_media and update_plan. UI: qml/views/oneshot/agent.qml
ui/
  theme               the mockup's colours and fonts as one palette for the whole app
  topbar              logo, project, Ask/Review/Oneshot, 5-hour usage meter, Export
  mediadock           Media / References / Generated. UI: qml/views/oneshot/media.qml
  workspace           the fixed Oneshot layout; hides the rest of Shotcut's panels
```

Changes outside `src/oneshot/` (keep this list short so upstream merges stay easy):
- `src/CMakeLists.txt`: the source files above.
- `src/mainwindow.cpp`: one `Oneshot::install()` call and the dock placement.
- `src/mcp/mcpserver.h/.cpp`, `mcpclient.cpp`: `registerTool()`, and the bearer token check (the client sends it).
- `src/mainwindow.cpp`: also `Oneshot::startMcp()` instead of a random-port `listen()`.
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
| `ONESHOT_SNAPSHOT` | Save the window as a PNG after `ONESHOT_SNAPSHOT_DELAY` ms (default 9000). For checking the UI without screen-recording permission. |

The log is `~/Library/Application Support/Meltytech/Shotcut/shotcut-log.txt` (or stdout).

### Drive it like an external agent

Help → Copy MCP Endpoint gives `http://127.0.0.1:<port>/mcp`. The `oneshot_*` tools there go through the same gateway, so their edits show in the activity feed and on the timeline.
