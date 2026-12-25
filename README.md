# opencode-loader

Starts OpenCode through spisor, so it can use models of other AI providers.

It adds one command, `oc`, which starts OpenCode. It also puts one file into OpenCode's plugin folder. That file runs
[opencode-proxy](https://github.com/forebay/opencode-proxy) inside OpenCode itself, and the proxy sends each request to
the provider that serves the model.

## Part of

- **spisor** installs and runs plugins for AI tools. Its program `spisor-host`, in
  [spisor/library](https://github.com/spisor/library), reads this loader, writes that file and makes `oc`.
- **forebay** is the AI proxy built on it: a loader for each tool, a proxy for each tool, and connectors, which reach the providers.
  [claude-code-loader](https://github.com/forebay/claude-code-loader) does for Claude Code what this one does for
  OpenCode.

## State

Not released, and nobody has it installed yet. The npm package `opencode-loader` 1.13.0 is an older, different program
and not this one.

## Which model answers

OpenCode brings free models of its own, which need no account. For a moment after its start it lists nothing else, so a
prompt sent then would go to one of them, and nobody chose it. With this loader:

- A prompt goes to the model you chose: with `/models`, as `model` in `opencode.json`, for an agent or a command, or with
  `opencode run --model`.
- When you chose none, or the one you chose is not offered any more, the prompt is not sent. OpenCode shows the reason,
  and `opencode run` ends with exit code 1. Sending it again does not choose a model.
- One of OpenCode's free models answers when you chose it in one of these ways.
- When it cannot be told who chose the model, OpenCode's free ones do not answer. Your own providers and forebay's do.
- A session in which a free model answered before keeps it, also from the time before this version.
- While you have `opencode-proxy` switched off in this loader, none of this applies and OpenCode picks as it does alone.

**OpenCode's desktop app is not fully covered.** It does not tell plugins whether you picked a model or the app took it.
A prompt from it can therefore still go to a free model, except while one of forebay's models is chosen or forebay
does not run.

To rule OpenCode's own models out everywhere, add this to `opencode.json`. It also blocks a paid OpenCode account:

```json
"policies": [{ "action": "provider.use", "resource": "opencode", "effect": "deny" }]
```

## What is in here

- `standard.json` is the whole loader. It says where OpenCode keeps its files, holds the file for its plugin folder, and
  says that it needs `opencode-proxy`.
- `scripts/` builds what the tests run and packs `standard.json` into the bundle that gets installed.
- `src/` and `test/` hold the tests. They install the loader into a temporary home and run it in the real OpenCode.

## Build and test

You need Node.js 24 or newer, CMake, a C compiler and [naula](https://github.com/naula/naula), which checks out the
other repositories at the commits `repo.json` names.

```
naula siblings
npm ci --prefix siblings/typescript
npm run build --prefix siblings/typescript
npm ci
npm test
```

On Windows the test that installs `oc` runs only on GitHub's machines, since it changes the `PATH` of the user.

## Docs

How `spisor-host` installs a loader and starts its tool is described in [spisor/library's
CONTENT.md](https://github.com/spisor/library/blob/main/CONTENT.md), and what the proxy does with a request in
[opencode-proxy's](https://github.com/forebay/opencode-proxy/blob/main/CONTENT.md).

## License

[![MIT License](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
