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

The loader is on its way from a file that `spisor-host` reads to a program of its own, in C. Both are here until the
program can do all of it, and what gets installed is still the file.

- `standard.json` is the loader as it gets installed. It says where OpenCode keeps its files, holds the file for its
  plugin folder, and says that it needs `opencode-proxy`.
- `src/` holds the program, built on the frame that [spisor/library](https://github.com/spisor/library) has for such
  programs, and `host.json` describes it. An install starts it with `register`. It then finds OpenCode's folder and
  puts its file there. `oc` alone shows how OpenCode stands: its background service, the last seven days with the cost
  as OpenCode counts it, your sessions, and the agents that have a model of their own. Start and Continue begin there.
  Start looks first whether the model OpenCode starts with is still offered, and asks you when it is not. `oc` with
  anything else behind it hands that to `opencode` as you typed it, so `oc run "a question"` works too.
  Before OpenCode starts, `oc` starts the programs your providers run in, and they end with it. When they cannot
  start, `oc` starts nothing and says why. `opencode` still starts OpenCode without them. A window `oc` starts has a
  background service of its own, where `opencode` shares one among all its windows. `oc models` and the pages ask
  that shared one, and OpenCode starts it where it does not run. It then stays after the window, with the programs of the
  providers it needs, until you type `opencode service stop`.
- `oc` needs OpenCode 2.5.1 or newer and names the version it found when that is older. It puts its file into the folder
  OpenCode reads: `OPENCODE_CONFIG_DIR` when you set that, else `opencode` in `XDG_CONFIG_HOME` or in `~/.config`. When
  OpenCode would read another folder, `oc` starts nothing and says so.
- `oc loader sessions` lists the sessions of this folder, goes on with one, or deletes one once you said so.
  `oc loader models` shows the model OpenCode starts with and sets it to one of your providers' models or of those
  OpenCode offers by itself. It writes `model` in your own `opencode.json` or `opencode.jsonc` and leaves the rest of
  the file, with your comments, as it is. `oc loader sign-ins` shows where you are signed in with OpenCode and which
  account of a service it uses, has it use another one, and signs you out. To sign in to a provider it hands the
  terminal to `opencode auth login` and comes back once that ended. It asks OpenCode's own commands for all of that and
  reads no key or token. Quit while OpenCode is still changing something, and `oc` waits up to a minute and says what
  came of it. `oc loader providers`, `oc loader accounts` and `oc loader plugins` show the pages that every loader has,
  and `oc loader action <plugin> <action>` runs what a plugin offers.
- `entry/spisor.js` is that file. What it has to know of the install, the program writes before it as the constant
  `GIVEN`.
- `scripts/` builds what the tests run and packs `standard.json` into the bundle that gets installed.
- `test/` holds the tests. The ones in C install the program into a temporary home. The ones in TypeScript run the file
  under Node, Bun and the real OpenCode.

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

`npm test` builds the program too. Its own tests run with:

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build --output-on-failure -C Release
```

On Windows the test that installs `oc` runs only on GitHub's machines, since it changes the `PATH` of the user.

## Docs

How `spisor-host` installs a loader and starts its tool is described in [spisor/library's
CONTENT.md](https://github.com/spisor/library/blob/main/CONTENT.md), and what the proxy does with a request in
[opencode-proxy's](https://github.com/forebay/opencode-proxy/blob/main/CONTENT.md).

## License

[![MIT License](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
