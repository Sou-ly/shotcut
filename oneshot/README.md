# Oneshot

This branch is the start of **Oneshot**, a Cursor-style AI video editor built on Shotcut.

Every design doc, the research, the decisions, the API spec and the handoff notes live in the server repo:

**https://github.com/Sou-ly/oneshot-cloud/tree/main/docs**. Start with `docs/README.md`.

Contents of the server repo's docs:

| Doc | Path in oneshot-cloud |
|---|---|
| Research: what editors want from AI | `docs/research/ai-features.md` |
| Blueprint: Shotcut today and the Oneshot architecture | `docs/design/blueprint.html` |
| UI mockups | `docs/design/mockups/main.html`, `review.html` |
| Decisions: product, pricing, stack | `docs/decisions.md` |
| API the app talks to | `openapi/oneshot.v1.yaml`, `docs/api-conventions.md` |
| Next steps and setup on a new computer | `docs/HANDOFF.md` |

## Where Oneshot code will go in this fork

No Oneshot code exists yet. The plan, from the blueprint:

- `src/oneshot/gateway/`: the Tool Gateway. All agent edits pass through it as `QUndoCommand`s and emit intent and applied events on the Activity Bus.
- `src/oneshot/agent/`: the agent panel, ⌘K inline agent, Tab predictions and the context engine. It extends the existing Coproducer `ChatProvider` (`src/docks/coproducer*`).
- `src/oneshot/cloud/`: the client for the Oneshot API (device-code sign-in, chat, generations with SSE).
- `src/mcp/`: today's read-only MCP server, extended with write tools that go through the gateway.

The upstream Shotcut `master` branch is left untouched so it can keep syncing with `upstream`.
