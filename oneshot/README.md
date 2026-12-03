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

## ⌘K: edit the selection

Select clips (or nothing, for the current track) and press **⌘K** (Ctrl+K). A small box opens over the timeline with the scope (`V1 · clipB.mp4 · 0:06–0:10`). Type what to change; the fast `oneshot/inline` model (or the dev Claude Code agent) edits only that. The change is live and pending: **⌘↵** keeps it, **Esc** undoes it. Each ⌘K is its own short conversation, separate from the panel's chat.

The limit is enforced by the Tool Gateway, not just the prompt: a ⌘K turn carries a scope (selected tracks and time range, or a storyboard shot), and writes outside it are refused with a message the model relays ("clip 0 isn't in the selected range"). Reading the project stays unlimited. Ripple edits that would move clips after the selection are refused too, so the model asks instead.

Tools ⌘K uses most: trim, split, `fade_in`/`fade_out`, `set_volume`, `add_title`, and `generate_media` placed inside the selection.

## Storyboard-first animation

Generated animation goes cheapest first, like a studio pipeline: **shot list → keyframes → (optional) reference video → draft takes → final of the chosen take**. The agent suggests this path for anything longer than about 10 seconds or with several shots; it isn't forced, and the spend approval is the only hard rule.

| Tool | Does | Cost |
|---|---|---|
| `create_storyboard` | Plans shots (title, prompt, duration); each becomes a title card on the **Storyboard** track | free |
| `update_shot` | Retitle, reprompt or retime; later shots move along | free |
| `generate_keyframe` | First (`start`) or last (`end`) frame as a still; the first frame replaces the card, giving an animatic | cents |
| `set_reference` | Attach a baseline video (Blender render, phone clip) as the shot's `motion_reference` | free |
| `generate_shot` | Video from the keyframes and reference; `draft` (about ¼ cost) or `final`; each run is a take | the expensive one |
| `choose_take` | Pick which take shows | free |

The **storyboard strip** above the timeline (shown while there are shots) has one card per shot: thumbnail, title, duration, status (planned, keyframed, drafted, final), a REF badge for a reference video, and dots for takes (click to switch). Hovering a card offers Keyframe · Draft · Final, which run the same tools as "You", spend approval included. **Click a card, then ⌘K** to edit just that shot ("moodier keyframe", "make it 5 s"); other shots are out of scope.

The storyboard is saved in `<project>/.oneshot/storyboard.json`. Each shot's clip carries an `oneshot:shot` property, so it is found again after undo or reload, and the timeline layout of a storyboard change is one undo step. Storyboard data itself (prompts, takes) is not on the undo stack. Code: `src/oneshot/storyboard/`.

## Account and plan

The plan chip in the top bar (amber when a payment failed) and **… → Account and plan…** open the account popup: plan and renewal or end date, usage this period (media pool, agent windows), the plans with **Upgrade** / **Switch**, **Manage billing**, and pay-as-you-go with its limit.

Payment never happens in the app. **Upgrade** opens the payment provider's checkout in the browser; **Switch** (already subscribed) changes plan at once, prorated; **Manage billing** opens the provider's portal (card, invoices, cancel). The server learns about every change by webhook, and the app polls `GET /v1/me` for a few minutes after each of these, so the chip and popup update on their own. Locally and on staging the provider is a fake one with its own checkout and portal pages (Pay, Card declined, Cancel, Renew now, Next payment fails). Server side: oneshot-cloud `docs/billing.md`.

## Spend approval

Every tool that generates media asks the spend gate (`src/oneshot/gateway/spendgate`) first, whoever is driving: the agent panel, ⌘K, Claude Code or an MCP client. The gate gets a quote from `POST /v1/generations/estimate` and then:

- refuses when the plan can't cover it (the agent gets the reason and can suggest a cheaper way);
- goes ahead on its own when the request uses no more than `oneshot/spendAutoApprove` of the monthly media pool (default 2%), or `oneshot/spendOneshotBudget` in Oneshot mode (default 10%);
- otherwise shows a card in the agent panel ("Generate video · 10 seconds · 2.4% of your monthly media", Decline / Generate) and waits. Pay-as-you-go is never auto-approved.

The storyboard process itself is suggested, not enforced; this card is the one hard rule.

## Testing with your own Claude subscription (development only)

In a debug build (or with `ONESHOT_DEV_CLAUDE_CODE=1`), if Claude Code is installed and signed in, the ⋯ menu has **Agent: Claude Code · your subscription (dev)**. The app then runs `claude -p` itself for each turn, with only this app's MCP tools attached (no files, no shell) and the conversation continued across turns. Nothing to install or configure. Edits arrive through the gateway like the built-in agent's: one undo step per turn, Ask/Review/Oneshot apply.

This is for the developer's own testing. Anthropic does not allow third-party products to offer claude.ai login, so release builds don't show it; users always get Oneshot Cloud through the API. The app removes `ANTHROPIC_*`/`CLAUDE*` variables from Claude Code's environment so your claude.ai login is used, not an inherited API key.

The MCP server itself listens on `127.0.0.1:47680` and requires a per-install bearer token, so other local programs can't edit the project.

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
  claudecoderunner    dev only: runs the developer's Claude Code as the agent
storyboard/
  storyboard          shots, .oneshot/storyboard.json, the Storyboard track, the six storyboard tools
  storyboarddock      the strip of shot cards above the timeline. UI: qml/views/oneshot/storyboard.qml
ui/
  theme               the mockup's colours and fonts as one palette for the whole app
  topbar              logo, project, Ask/Review/Oneshot, 5-hour usage meter, Export
  mediadock           Media / References / Generated. UI: qml/views/oneshot/media.qml
  inlineedit          the ⌘K box. UI: qml/views/oneshot/inline.qml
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

## Builds: local, staging, prod

Every build is for one environment, fixed at build time by `ONESHOT_ENV` (`oneshot/oneshot.cmake`), through the presets in `oneshot/CMakePresets.json`:

| Preset | Server | Build | Developer tools | Badge |
|---|---|---|---|---|
| `oneshot-local` | `http://localhost:8080/v1` (`npm run dev` in oneshot-cloud) | Debug | yes | LOCAL |
| `oneshot-staging` | staging API (Cloud Run, fake providers) | RelWithDebInfo | yes | STAGING |
| `oneshot-prod` | production API | Release | no | none |

Developer tools are the Claude Code agent, the `ONESHOT_*` hooks below, `ONESHOT_TOKEN`, and the panel's **Oneshot server…** item; prod builds compile them out. The version comes from `oneshot/VERSION` (release-please); non-prod builds add the environment and commit, e.g. `0.1.0-staging+3e80fd6d03`. Every request carries `User-Agent: Oneshot/<version> (<OS>; <env>)`. Sign-in sessions are stored per server, so switching builds never sends one server's session to another.

Environments, pipelines and releasing for both repos: oneshot-cloud `docs/releases.md`.

### macOS

```bash
oneshot/dev-macos.sh deps              # once: Homebrew Qt 6, MLT 7, FFmpeg, ...
oneshot/dev-macos.sh local             # build (first time), start the local server, run
oneshot/dev-macos.sh build staging     # or: run staging, build prod, ...
oneshot/package-macos.sh prod          # self-contained, signed Oneshot.app + .dmg in dist/
```

Same thing without the script, on any OS: `cmake --preset oneshot-staging && cmake --build --preset oneshot-staging`.

Local: open **View → Oneshot** (Ctrl+Shift+L), click **Sign in**, and approve in the page that opens (the local server serves a dev page at `/device`: pick any user and plan). Staging and prod: the page signs you in with an email link, then approves this computer.

The local server's fake model can script exact tool calls, so you can try every tool without an API key:

```
[[tool:add_clip {"path":"/Users/me/Movies/a.mp4"}]] [[tool:split_clip {"track":0,"clip":0,"at_seconds":2}]]
```

For a real model locally, start the server with `LOCAL_LLM_URL=http://localhost:11434/v1` (Ollama) or `OPENROUTER_API_KEY`.

### Windows

Build in an MSYS2 **UCRT64** shell. The packages are listed in `.github/workflows/oneshot-ci.yml`, which builds on Windows for every push. Then:

```bash
cmake --preset oneshot-staging -DCMAKE_PREFIX_PATH=/ucrt64 -DWINDOWS_DEPLOY=ON
cmake --build --preset oneshot-staging
oneshot/package-windows.sh staging     # dist/Oneshot/ + .zip
```

Everything in `src/oneshot/` is Qt and MLT only, paths go through `QDir`/`QStandardPaths`, and the dev Claude Code agent finds `claude.exe` or npm's `claude.cmd`. Run the local server from PowerShell with `npm run dev` in `oneshot-cloud`; hooks are set like `$env:ONESHOT_TOKEN="dev:me:studio"`.

### Packages

`package-macos.sh` copies QML, MLT's modules and data, frei0r, `melt`, `ffmpeg` and `ffprobe` into the bundle, and lets `macdeployqt` bring in Qt and every Homebrew library. It fails if anything would still load from Homebrew. `package-windows.sh` does the same with `windeployqt6` and the MSYS2 DLLs. At startup the app points MLT at its bundled copy (`Oneshot::useBundledMlt`). Signing: set `MACOS_SIGN_IDENTITY` (Developer ID) and `APPLE_ID`/`APPLE_TEAM_ID`/`APPLE_APP_PASSWORD` to sign, notarize and staple; otherwise the app is ad-hoc signed. Windows signing is not set up yet.

## Releases

Conventional Commits on the `oneshot` branch (`feat: …`, `fix: …`). release-please keeps a "release oneshot X.Y.Z" PR open with the changelog (`oneshot/CHANGELOG.md`) and version (`oneshot/VERSION`). **Merging it releases**: CI tags `oneshot-vX.Y.Z`, builds prod for macOS and Windows, packages them, and attaches them to the GitHub Release (`.github/workflows/oneshot-release.yml`). Release the server first when the app needs new API features.

## Developer hooks (local and staging builds)

| Variable | Effect |
|---|---|
| `ONESHOT_API_URL` | Another server than the build's own. Also settable in the panel (Oneshot server…). |
| `ONESHOT_TOKEN` | Skip sign-in, e.g. `dev:me:studio` against the local server. |
| `ONESHOT_AUTORUN` | Send this prompt once at startup. With `ONESHOT_TOKEN` it gives scripted end-to-end runs; the log shows `[agent]` and `[activity]` lines. |
| `ONESHOT_SNAPSHOT` | Save the window as a PNG after `ONESHOT_SNAPSHOT_DELAY` ms (default 9000), plus `<name>-inline.png` when the ⌘K box is open. For checking the UI without screen-recording permission. |
| `ONESHOT_SHOW_ACCOUNT` | `1` opens the account popup at startup (for snapshots). |
| `ONESHOT_INLINE_AUTORUN` | Run one ⌘K edit after `ONESHOT_INLINE_DELAY` ms (default 9000), on the clip in `ONESHOT_INLINE_SELECT=track:clip` or the shot in `ONESHOT_INLINE_SELECT=shot:s2`. |

The log is `~/Library/Application Support/Meltytech/Shotcut/shotcut-log.txt` (or stdout).

### Drive it like an external agent

Help → Copy MCP Endpoint gives `http://127.0.0.1:<port>/mcp`. The `oneshot_*` tools there go through the same gateway, so their edits show in the activity feed and on the timeline.
