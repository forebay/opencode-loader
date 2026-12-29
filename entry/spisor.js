import { spawn } from "node:child_process";
import { readFileSync, statSync } from "node:fs";
import { homedir } from "node:os";
import { join } from "node:path";
import { pathToFileURL } from "node:url";

const HINT = GIVEN.hint;
const LANGUAGE_HOST = GIVEN.languageHost;
const BUNDLES = GIVEN.bundles;
const LOADER_ID = GIVEN.loaderId;
const BOOT = GIVEN.boot;
/** `providerID` is what the front door names its provider unless its settings say otherwise. */
const FRONT_DOOR = { plugin: "opencode-proxy", service: "opencode-proxy:opencode-plugin", providerID: "forebay" };
const START_BOUND_MILLISECONDS = 60000;
/** How long a start waits for what starts the providers beside OpenCode, before it goes on without them. */
const KEEPER_BOUND_MILLISECONDS = (START_BOUND_MILLISECONDS * 2) / 3;
/** What is left at least of a start's time for the host itself. */
const HOST_SHARE_MILLISECONDS = START_BOUND_MILLISECONDS / 12;
/** How long a start waits for the end of one that took longer than it may, as a process runs one host at a time. */
const ABANDONED_BOUND_MILLISECONDS = START_BOUND_MILLISECONDS / 2;
const STOP_BOUND_MILLISECONDS = 10000;
const UNLOAD_BOUND_MILLISECONDS = 2000;
/** How long after its host is up a provider may still bring a model that is asked for or was listed before. */
const SETTLE_MILLISECONDS = 10000;
/** A start that was refused is tried again by a request this much later, so what the user mended counts. */
const RETRY_AFTER_MILLISECONDS = 2000;
/** How often a host that takes another's place is started before its refusal counts, as a provider may just be ending. */
const SWAP_ATTEMPTS = 3;
/**
 * How long the host waits for a moment at which no answer runs before new requests are held back for one, and twice as
 * long after each time that was in vain, so that requests which never leave such a moment are held ever more rarely.
 */
const QUIET_MILLISECONDS = 120000;
/** How long they are, far below the 5 minutes OpenCode waits for a reply to begin. */
const HOLD_MILLISECONDS = 60000;
/** How long after each end by itself within the span the keeper is started again, and no more after the last. */
const KEEPER_PAUSES_MILLISECONDS = [2000, 8000, 8000];
const KEEPER_SPAN_MILLISECONDS = 900000;
/** How many warnings of a keeper are shown within the span that begins with the first; of those after it the number. */
const SHOWN_WARNINGS = 30;
const WARNINGS_SPAN_MILLISECONDS = 60000;
const REINSTALL_FIX = GIVEN.mendFix;
/** How often the record is read again while another program holds it, 100 milliseconds apart. */
const HELD_ATTEMPTS = 10;
/** Under which key OpenCode keeps the models last offered, beside its sessions, so a cleared cache does not take them. */
const KEPT_KEY = "models-last-offered";
const KEPT_FORMAT = 3;
/** How long OpenCode may take to tell who chose a prompt's model, before the prompt goes on as one nobody chose. */
const TELL_BOUND_MILLISECONDS = START_BOUND_MILLISECONDS / 6;
/** How long the whole check of a prompt may take, a start of the host included. */
const CHECK_BOUND_MILLISECONDS = START_BOUND_MILLISECONDS * 2;
const CHOOSE_FIX = "fix: choose a model with /models, set `model` in opencode.json, or name one with `opencode run --model`; sending the prompt again does not choose one";
const CHOOSE_IN_APP_FIX = "fix: choose a model, or go on with this one by sending the prompt again";
const ENDINGS = ["session.execution.interrupted", "session.execution.failed", "session.retry.scheduled", "session.compaction.failed"];
const PLUGINS_LOADED = "plugin.updated";
const MODEL_SELECTED = "session.model.selected";
const POLL_MILLISECONDS = 100;

const SHARED_NAME = `spisor in-process ${LOADER_ID}`;
/** Raised with every change of what is shared, so that no load takes over what another version of this file left. */
const SHARED_FORMAT = 1;
/** What every load of this file shares: OpenCode loads it anew on each reload, which a module variable would not survive. */
const shared = (globalThis[Symbol.for(`${SHARED_NAME} ${SHARED_FORMAT}`)] ??= { held: undefined, stopped: Promise.resolve(), keeper: undefined, keeperEnds: [], known: undefined, toldTheirs: new Set(), endedAt: new Map() });

function refusal(detail, fix) {
  return Object.assign(new Error(detail), { detail, fix });
}

function readJson(path) {
  return JSON.parse(readFileSync(path, "utf8"));
}

function logInto(logged) {
  const write = (message) => {
    logged.push(message);
    process.stderr.write(`${message}\n`);
  };
  return { debug() {}, info() {}, warn: write, error: write };
}

/** Calls `heard` with each whole line `stream` brings. */
function readLines(stream, heard) {
  let text = "";
  stream.setEncoding("utf8");
  stream.on("data", (chunk) => {
    const lines = (text + chunk).split(/\r?\n/);
    text = lines.pop();
    lines.forEach(heard);
  });
}

/** Tells how many of the keeper's warnings were not shown, and what the `last` said, and has those that follow shown again. */
function toldWithheld(keeper, last) {
  const withheld = keeper.warnings - SHOWN_WARNINGS;
  keeper.warnings = 0;
  if (withheld <= 0) return;
  const shown = last === undefined ? "" : ` but for the last\n${last.join("\n")}`;
  process.stderr.write(`${LOADER_ID}: ${withheld} more warnings came within a minute and are not shown${shown}\n`);
}

function isWithheld(keeper) {
  if (keeper.warnings === 0) setTimeout(() => toldWithheld(keeper), WARNINGS_SPAN_MILLISECONDS).unref?.();
  keeper.warnings += 1;
  return keeper.warnings > SHOWN_WARNINGS;
}

/** Shows a line the keeper said unless there were too many, a fix with the warning before it, and keeps the last warnings. */
function saidByKeeper(keeper, line) {
  if (line.startsWith("fix: ") && keeper.said.length > 0) keeper.said.at(-1).push(line);
  else {
    keeper.isWithheld = isWithheld(keeper);
    keeper.said = [...keeper.said, [line]].slice(-SHOWN_WARNINGS);
  }
  if (!keeper.isWithheld) process.stderr.write(`${line}\n`);
}

/**
 * Starts the program that starts the providers which run beside OpenCode and looks after them until its input closes, as
 * it does too when this process is killed. It writes `ready`, then `changed` each time one serves that did not. With
 * `isBehind` a host started without waiting for it, so that its `ready` counts as `changed`.
 */
function startedKeeper(isBehind = false) {
  const keeper = { said: [], warnings: 0, isWithheld: false, isReady: false, isClosed: false, isBehind };
  keeper.opened = new Promise((resolve) => {
    const ended = () => {
      toldWithheld(keeper, keeper.said.at(-1));
      resolve();
      keeperEnded(keeper);
    };
    const unstartable = ({ message }) => {
      keeper.said.push([`${BOOT} could not be started: ${message}`]);
      setTimeout(ended, 0);
    };
    let child;
    try {
      child = spawn(BOOT, [LOADER_ID, "session", "--for", String(process.pid)], { stdio: "pipe", detached: true, windowsHide: true });
    } catch (error) {
      return unstartable(error);
    }
    keeper.child = child;
    child.once("error", unstartable);
    child.once("exit", () => setTimeout(ended, POLL_MILLISECONDS));
    child.stdin.on("error", ignored);
    readLines(child.stderr, (line) => saidByKeeper(keeper, line));
    readLines(child.stdout, (line) => {
      if (line !== "ready" && line !== "changed") return;
      if (keeper.isReady || keeper.isBehind) outdated();
      keeper.isReady = true;
      resolve();
      leftAlone(keeper);
    });
  });
  return keeper;
}

/** Has the keeper keep this process alive no longer. */
function leftAlone({ child }) {
  for (const each of [child, child?.stdin, child?.stdout, child?.stderr]) each?.unref?.();
}

/** Waits for the keeper until `latest` at most, so that one that neither gets ready nor ends takes no other provider along. */
async function openedKeeper(keeper, latest) {
  if (keeper.isBehind) return;
  const milliseconds = Math.min(KEEPER_BOUND_MILLISECONDS, latest - Date.now());
  const isOpened = await Promise.race([keeper.opened.then(() => true), pause(milliseconds, false)]);
  if (isOpened || keeper.isBehind) return;
  keeper.isBehind = true;
  leftAlone(keeper);
  process.stderr.write(`${LOADER_ID} goes on without the providers that run beside OpenCode, as what starts them needs longer than ${Math.max(0, Math.round(milliseconds / 1000))} seconds: they are used once it is ready\n`);
}

/** Has another keeper started for one that ended by itself, since nobody else brings a provider back that ends. */
function keeperEnded(keeper) {
  if (keeper.isClosed || shared.keeper !== keeper) return;
  shared.keeper = undefined;
  if (!keeper.isReady && !keeper.isBehind) return;
  const now = Date.now();
  shared.keeperEnds = [...shared.keeperEnds.filter((end) => now - end < KEEPER_SPAN_MILLISECONDS), now];
  const pause = KEEPER_PAUSES_MILLISECONDS[shared.keeperEnds.length - 1];
  if (pause === undefined) {
    process.stderr.write(`${LOADER_ID} looks after its providers no longer, as what does ended ${shared.keeperEnds.length} times: one that ends stays away\nfix: open OpenCode again\n`);
    return;
  }
  const again = () => {
    if (shared.held === undefined || shared.keeper !== undefined) return;
    shared.keeper = startedKeeper(true);
  };
  setTimeout(again, pause).unref?.();
}

/** Closes the keeper unless a host is held that needs its providers. */
function closeUnneededKeeper() {
  const { keeper } = shared;
  if (keeper === undefined || shared.held !== undefined) return;
  shared.keeper = undefined;
  keeper.isClosed = true;
  keeper.child?.stdin?.end();
}

/** The record of what is in use, the reason of a read that failed left out, as it names nothing the user can mend. */
async function recordInUse() {
  for (let attempt = 1; ; attempt += 1) {
    try {
      const record = readJson(HINT);
      if (record !== null && typeof record === "object") return record;
    } catch (error) {
      if (error.code === "EBUSY" && attempt < HELD_ATTEMPTS) {
        await new Promise((resolve) => setTimeout(resolve, POLL_MILLISECONDS));
        continue;
      }
    }
    throw refusal(`${HINT}, which records what is in use, cannot be read`, REINSTALL_FIX);
  }
}

async function startedOnce(logged) {
  const hint = (await recordInUse()).hosts?.[LANGUAGE_HOST] ?? {};
  const runtime = hint.libraries?.runtime?.binary;
  if (typeof hint.host !== "string") throw refusal(`${HINT} names no version of ${LANGUAGE_HOST}`, REINSTALL_FIX);
  if (typeof runtime !== "string") throw refusal(`${HINT} names no runtime binary for ${LANGUAGE_HOST}`, REINSTALL_FIX);
  const bundle = join(BUNDLES, hint.host);
  const manifest = readJson(join(bundle, "host.json"));
  if (typeof manifest.inProcessEntry !== "string") throw refusal(`${bundle} carries no inProcessEntry in its host.json`, REINSTALL_FIX);
  const { startHost } = await import(pathToFileURL(join(bundle, manifest.inProcessEntry)).href);
  return startHost({ hostLibraryPath: runtime, arguments: [manifest.language, LOADER_ID, "in-process"], log: logInto(logged) });
}

/** The host, once the providers beside OpenCode are there, known not to be or too late, started up to `attempts` times. */
async function startedHost(held, attempts) {
  held.keeper = shared.keeper ??= startedKeeper();
  await openedKeeper(held.keeper, held.begunAt + START_BOUND_MILLISECONDS - HOST_SHARE_MILLISECONDS);
  for (let attempt = 1; ; attempt += 1) {
    if (held.isOver) throw refusal("another host was asked for meanwhile");
    held.logged.length = 0;
    const host = await startedOnce(held.logged);
    if (attempt === attempts || host.service(FRONT_DOOR.plugin, FRONT_DOOR.service) !== undefined) return host;
    await host.stop();
    await new Promise((resolve) => setTimeout(resolve, RETRY_AFTER_MILLISECONDS));
  }
}

function withinBound(promise, milliseconds, late) {
  let timer;
  const bound = new Promise((resolve, reject) => {
    timer = setTimeout(() => reject(late), milliseconds);
  });
  return Promise.race([promise, bound]).finally(() => clearTimeout(timer));
}

function late(what, milliseconds, fix) {
  return refusal(`${what} within ${milliseconds / 1000} seconds`, fix);
}

function ignored() {}

function forgotten(held) {
  held.leave();
  if (shared.held === held) shared.held = undefined;
}

async function stopped(started) {
  await (await started).stop();
}

function stoppedInTime(held) {
  return withinBound(stopped(held.started), STOP_BOUND_MILLISECONDS, late("the host did not stop", STOP_BOUND_MILLISECONDS)).catch(ignored);
}

/** Stops the host, and what looks after the providers beside it unless another host was asked for meanwhile. */
function stoppedHost(held) {
  forgotten(held);
  shared.stopped = stoppedInTime(held).then(closeUnneededKeeper);
  return shared.stopped;
}

/** Waits for the end of a start that was given up, once and not for long, as it may never end. */
async function awaitedAbandoned() {
  const { abandoned } = shared;
  shared.abandoned = undefined;
  await withinBound(Promise.resolve(abandoned), ABANDONED_BOUND_MILLISECONDS, late("the host did not end", ABANDONED_BOUND_MILLISECONDS)).catch(ignored);
}

/**
 * Waits until no other version of this file, loaded before an update, has a host, and refuses when that takes too long.
 *
 * @implNote Every version shares `held`, undefined while it has no host, and `stopped`. The older one stops its host by
 * itself, as OpenCode unloads it before it loads this one, but only once what runs on it is answered.
 */
async function awaitedOlder() {
  const older = Object.getOwnPropertySymbols(globalThis).filter(({ description }) => description?.startsWith(`${SHARED_NAME} `)).map((key) => globalThis[key]);
  const isStopped = async ({ held, stopped }) => held === undefined && (await Promise.race([stopped.then(() => true), pause(POLL_MILLISECONDS, false)]));
  const latest = Date.now() + ABANDONED_BOUND_MILLISECONDS;
  for (const each of older.filter((each) => each !== shared)) {
    while (!(await isStopped(each))) {
      if (Date.now() > latest) throw refusal("the entry from before the update has not let go of its host, and a process runs one host at a time", "send the prompt again in a moment, or open OpenCode again");
      await pause(POLL_MILLISECONDS);
    }
  }
}

/**
 * A host once the one before it stopped, `left` settling when it is to be used no more. One that is refused, late or
 * ended is forgotten, so whoever needs one starts another.
 */
function startingHost(attempts = 1) {
  const held = { folders: new Set(), logged: [], begunAt: Date.now(), upAt: undefined, isOver: false };
  held.left = new Promise((resolve) => (held.leave = resolve));
  held.started = shared.stopped.then(() => Promise.all([awaitedAbandoned(), awaitedOlder()])).then(() => startedHost(held, attempts));
  held.ready = withinBound(held.started, START_BOUND_MILLISECONDS, late("the host did not start", START_BOUND_MILLISECONDS, REINSTALL_FIX));
  held.ready
    .then((host) => {
      held.upAt = Date.now();
      if (held.folders.size === 0) void stoppedHost(held);
      return host.ended;
    })
    .catch(() => {
      shared.abandoned = stopped(held.started).catch(ignored);
    })
    .finally(() => {
      held.isOver = true;
      forgotten(held);
      if (held.folders.size === 0) closeUnneededKeeper();
    });
  return held;
}

function heldHost(folder) {
  shared.held ??= startingHost();
  shared.held.folders.add(folder);
  return shared.held;
}

/** The folder no longer holds `held`, a host which the last one stops, or its start once it is up. */
async function released(folder, held = folder.held) {
  held.folders.delete(folder);
  if (held.folders.size > 0) return;
  if (held.upAt !== undefined) await stoppedHost(held);
  else if (held.isOver) closeUnneededKeeper();
}

/** What runs on the host: a promise once all of it is answered, or undefined when nothing does. */
function runningOn(held) {
  return held.setup?.settled();
}

/** Has the host give its place to one that reaches the providers there are now, as a host reaches those it started with. */
function outdated() {
  const { held } = shared;
  if (held === undefined || held.isOutdated) return;
  held.isOutdated = true;
  void held.ready.then(() => swappedWhenQuiet(held)).catch(ignored);
}

/** Answers `answer` after `milliseconds`, without keeping a process alive that would end meanwhile. */
function pause(milliseconds, answer) {
  return new Promise((resolve) => setTimeout(resolve, milliseconds, answer).unref?.());
}

/**
 * Swaps the host at the first moment at which no answer runs, so that none is cut. When there was none for a while, new
 * requests are held back until those that run are answered, but not for long: when one takes longer, those held back go
 * to the same host. They are held back again only once that one ended and the host waited twice as long as before.
 *
 * @implNote The swap follows the look at what runs with nothing awaited between, so no request begins there.
 */
async function swappedWhenQuiet(held) {
  let quiet = QUIET_MILLISECONDS;
  let holdsBackAt = Date.now() + quiet;
  let isBlocked = false;
  while (shared.held === held) {
    const running = runningOn(held);
    if (running === undefined) return swapped(held);
    if (isBlocked || Date.now() < holdsBackAt) {
      await pause(POLL_MILLISECONDS);
      continue;
    }
    held.gate ??= closedGate();
    const isAnswered = await Promise.race([running.then(() => true), pause(HOLD_MILLISECONDS, false)]);
    if (isAnswered) continue;
    openGate(held);
    quiet *= 2;
    holdsBackAt = Date.now() + quiet;
    isBlocked = true;
    void running.then(() => (isBlocked = false));
  }
  openGate(held);
}

function closedGate() {
  let open;
  const opened = new Promise((resolve) => (open = resolve));
  process.stderr.write(`${LOADER_ID} holds new requests back until the running ones are answered, for ${HOLD_MILLISECONDS / 1000} seconds at most, to use a provider that is ready\n`);
  return { open, opened };
}

function openGate(held) {
  held.gate?.open();
  held.gate = undefined;
}

/** Stops the host and starts the next for the same folders, whose requests wait for that. */
function swapped(held) {
  const folders = [...held.folders];
  const unloads = folders.map(async ({ frontDoor }) => (await frontDoor)?.());
  forgotten(held);
  held.folders.clear();
  const unloaded = withinBound(Promise.allSettled(unloads), STOP_BOUND_MILLISECONDS, late(`${FRONT_DOOR.plugin} did not unload`, STOP_BOUND_MILLISECONDS)).catch(ignored);
  shared.stopped = unloaded.then(() => stoppedInTime(held));
  shared.held = startingHost(SWAP_ATTEMPTS);
  for (const folder of folders) {
    shared.held.folders.add(folder);
    serve(folder, shared.held);
  }
  openGate(held);
}

function frontDoorOf(host, logged) {
  const setup = host.service(FRONT_DOOR.plugin, FRONT_DOOR.service);
  if (setup !== undefined) return setup;
  if (logged.length > 0) throw refusal(logged.join("\n"));
  throw refusal(`${FRONT_DOOR.plugin} registered no ${FRONT_DOOR.service}`, REINSTALL_FIX);
}

/** Whether `value` has every field of `pattern`, each of its kind, and in a list nothing of another kind. */
function hasFieldsOf(pattern, value) {
  if (Array.isArray(pattern)) return Array.isArray(value) && value.every((each) => pattern.length > 0 && hasFieldsOf(pattern[0], each));
  if (typeof pattern !== "object") return typeof value === typeof pattern;
  return typeof value === "object" && value !== null && Object.entries(pattern).every(([name, field]) => hasFieldsOf(field, value[name]));
}

/** Whether `kept` is a list this file wrote and nothing damaged, since OpenCode trips over a model that lacks a field. */
function isWhole(kept) {
  const pattern = { format: KEPT_FORMAT, providerID: "", name: "", earlier: [""], models: [standInFor({ providerID: "", id: "" })] };
  return hasFieldsOf(pattern, kept) && kept.format === KEPT_FORMAT && kept.models.every(({ providerID }) => providerID === kept.providerID);
}

/**
 * What the front door last offered: its provider's id and name, the ids it had before and its models. Its default id and
 * no model when no whole list was kept.
 */
async function keptModels(context) {
  if (shared.known !== undefined) return shared.known;
  const kept = await context.storage.get(KEPT_KEY).catch(ignored);
  if (isWhole(kept)) return kept;
  return { format: KEPT_FORMAT, providerID: FRONT_DOOR.providerID, name: FRONT_DOOR.providerID, earlier: [], models: [] };
}

/** Keeps `known` for the next start. It names models alone: no key, no address and nothing that was asked. */
function kept(context, known) {
  if (JSON.stringify(known) === JSON.stringify(shared.known)) return;
  shared.known = known;
  const isEmpty = known.models.length === 0 && known.earlier.length === 0 && known.providerID === FRONT_DOOR.providerID;
  void (isEmpty ? context.storage.remove(KEPT_KEY) : context.storage.set(KEPT_KEY, known)).catch(ignored);
}

function standInFor({ providerID, id }) {
  return {
    id,
    modelID: id,
    providerID,
    name: id,
    capabilities: { tools: true, input: ["text"], output: ["text"] },
    variants: [],
    time: { released: 0 },
    cost: [],
    status: "active",
    enabled: true,
    limit: { context: 0, output: 0 },
  };
}

function withThoseMissing(models, others) {
  return [...models, ...others.filter(({ id }) => !models.some((model) => model.id === id))];
}

/** What the front door offers now, through the transform it registered, or undefined while it is not set up. */
function offerOf(folder) {
  let offer;
  folder.transform?.({ add: (source) => (offer = source) });
  return offer;
}

/** The provider that stands for the front door's until that is set up. */
function standInProvider({ providerID, name }) {
  return { id: providerID, name, activation: "enabled", package: "@opencode/ai/providers/anthropic-compatible", settings: { baseURL: `https://${LOADER_ID}.invalid/v1`, apiKey: "none" } };
}

/** Whether OpenCode has a provider of another's in `record`: one with a client whose address is none this entry gave. */
function isAnothers(folder, record) {
  return Boolean(record?.provider.package) && !folder.addresses.has(record.provider.settings?.baseURL);
}

/**
 * Lists the front door's models, and beside them those kept until its providers had their time to bring them, so that a
 * model of this loader's a user chose never goes missing, which would make OpenCode answer with another vendor's.
 */
function listed(folder, editor) {
  const { offer } = folder;
  const info = offer?.info ?? standInProvider(folder.known);
  folder.addresses.add(info.settings?.baseURL);
  folder.builtIn = new Map(editor.list().filter(({ provider }) => provider.activation === "enabled").map(({ provider }) => [provider.id, JSON.stringify(provider.settings)]));
  const asked = folder.settled ? folder.asked : [...folder.asked, ...folder.recent];
  const add = (id, models) => {
    if (isAnothers(folder, editor.get(id))) folder.theirs.add(id);
    const all = withThoseMissing(models, asked.filter(({ providerID }) => providerID === id).map(standInFor));
    if (all.length > 0 && !folder.theirs.has(id)) editor.add({ info: { ...info, id }, models: all });
  };
  add(info.id, withThoseMissing(offer?.models ?? [], folder.known.models));
  new Set([...folder.known.earlier, ...asked.map(({ providerID }) => providerID)]).forEach((id) => id !== info.id && add(id, []));
}

/**
 * Finds out which of the providers `ids` are the user's own, under which nothing of this loader's is listed.
 *
 * @implNote OpenCode lays the configured providers over what plugins listed at their setup, so only a transform
 * registered later sees them.
 */
async function foundTheirs(folder, context, ids) {
  const reading = await context.provider.transform((editor) => {
    for (const id of ids) folder.theirs[isAnothers(folder, editor.get(id)) ? "add" : "delete"](id);
  });
  await reading.dispose();
}

function toldTheirs(providerID) {
  if (shared.toldTheirs.has(providerID)) return;
  shared.toldTheirs.add(providerID);
  process.stderr.write(`${LOADER_ID} lists no model: OpenCode has another provider ${providerID}, which stays the user's\nfix: set ${FRONT_DOOR.plugin}'s opencode.providerId to an id no other provider has\n`);
}

/**
 * Takes over what the front door offers now and keeps it, once it is known that its provider's id is not one of the
 * user's. What was listed under an earlier id stays, since OpenCode may just be about to ask for it.
 */
async function takenOver(folder, context, offer) {
  const { id: providerID, name } = offer.info;
  const { known } = folder;
  const isRenamed = known.providerID !== providerID;
  const earlier = [...new Set([...known.earlier, known.providerID])].filter((id) => id !== providerID);
  folder.addresses.add(offer.info.settings?.baseURL);
  await foundTheirs(folder, context, [providerID, ...earlier]);
  if (folder.unloaded) return;
  if (isRenamed) folder.asked.push(...known.models.map(({ id }) => ({ providerID: known.providerID, id })));
  const models = withThoseMissing(offer.models, folder.settled || isRenamed ? [] : known.models);
  folder.offer = offer;
  folder.known = { format: KEPT_FORMAT, providerID, name, earlier: earlier.filter((id) => !folder.theirs.has(id)), models };
  if (folder.theirs.has(providerID)) toldTheirs(providerID);
  kept(context, folder.theirs.has(providerID) ? { ...folder.known, models: [] } : folder.known);
  await hooked(folder, context, providerID);
}

/** Has the requests that wait for a model look again. */
function lookedAgain(folder) {
  folder.changed.splice(0).forEach((resolve) => resolve());
}

/**
 * Has OpenCode list what the front door offers now, and the requests that wait look again.
 *
 * @implNote Until every plugin is loaded, which a request waits for, OpenCode lists none and has read no provider the user
 * configured. It tells when they are, and this runs again.
 */
async function relisted(folder, context) {
  const offer = offerOf(folder);
  if (offer !== undefined && !folder.unloaded && (folder.isLoaded || (await context.plugin.list()).data.length > 0)) await takenOver(folder, context, offer);
  lookedAgain(folder);
  if (!folder.unloaded) await context.provider.reload();
}

/**
 * The context the front door is set up with: its provider, its answers and its look at the configured model go through this
 * entry's own registrations. One of a host that another replaced meanwhile registers nothing and takes nothing back that
 * is not its own.
 */
function frontDoorContext(folder, context) {
  const { held } = folder;
  const taken = (member, value) => {
    if (folder.held === held) folder[member] = value;
    return { dispose: async () => void (folder[member] === value && (folder[member] = undefined)) };
  };
  const reload = async () => void (folder.held === held && (await relisted(folder, context)));
  return {
    provider: {
      transform: async (transform) => {
        const registration = taken("transform", transform);
        await reload();
        return registration;
      },
      reload,
    },
    session: { hook: async (_name, answer) => taken("answer", answer), get: (question) => context.session.get(question) },
    event: context.event,
    model: {
      transform: async (look) => {
        const registration = taken("look", look);
        await followedConfigured(folder, context);
        looked(folder);
        return registration;
      },
    },
  };
}

/** `keeper` is what starts the providers beside OpenCode, whose own refusal is the reason of most others. */
function toldRefusal(error, keeper) {
  const detail = error?.detail ?? error?.message ?? String(error);
  const fix = error !== null && typeof error === "object" && "fix" in error ? error.fix : REINSTALL_FIX;
  const said = keeper === undefined || keeper.isReady ? [] : keeper.said.flat().filter((line) => line !== detail);
  const isFixed = fix === undefined || said.some((line) => line.startsWith("fix: "));
  const message = [`spisor did not start ${LOADER_ID}: ${detail}`, ...said, ...(isFixed ? [] : [`fix: ${fix}`])].join("\n");
  process.stderr.write(`${message}\n`);
  return message;
}

/** Sets the front door up for one project folder once the host is up, and keeps in `folder` what came of it. */
async function served(folder, context) {
  const { held } = folder;
  try {
    const host = await held.ready;
    if (folder.held !== held || (folder.unloaded && folder.asking.size === 0)) return;
    folder.setup = held.setup = frontDoorOf(host, held.logged);
    folder.frontDoor = folder.setup(frontDoorContext(folder, context));
    await withinBound(folder.frontDoor, START_BOUND_MILLISECONDS, late(`${FRONT_DOOR.plugin} did not set up`, START_BOUND_MILLISECONDS, REINSTALL_FIX));
    if (folder.held !== held) return;
    const settle = () => {
      folder.settled = true;
      void relisted(folder, context).catch(ignored);
    };
    folder.settling = setTimeout(settle, Math.max(0, held.upAt + SETTLE_MILLISECONDS - Date.now()));
  } catch (error) {
    if (folder.held !== held) return;
    folder.refused = { reason: toldRefusal(error, held.keeper), at: Date.now() };
    lookedAgain(folder);
  }
}

/** Serves the folder through the host `held`, from its start on. */
function serve(folder, held) {
  clearTimeout(folder.settling);
  Object.assign(folder, { held, frontDoor: undefined, transform: undefined, answer: undefined, look: undefined, refused: undefined, settled: false });
  folder.served = served(folder, folder.context);
}

/**
 * Has another host started for a folder whose own was refused a while ago.
 *
 * @implNote One that is up has to stop before the next starts. One that never was is let go of last, so that the keeper
 * and its providers stay for the next.
 */
function triedAgain(folder) {
  if (folder.refused === undefined || folder.unloaded || Date.now() - folder.refused.at < RETRY_AFTER_MILLISECONDS) return;
  const { held } = folder;
  if (held.upAt !== undefined) void released(folder);
  serve(folder, heldHost(folder));
  if (held.upAt === undefined) void released(folder, held);
}

/** Whether the host served and ended by itself, or was stopped. One refused at its start answers as one that ended. */
function hasEnded(held) {
  return held.setup !== undefined && held.isOver;
}

/** Has another host serve the folder whose own ended by itself. */
function servedAnew(folder) {
  void folder.frontDoor?.then((unload) => unload()).catch(ignored);
  folder.held.folders.delete(folder);
  serve(folder, heldHost(folder));
}

function offers(folder, id) {
  return offerOf(folder)?.models.some((model) => model.id === id) ?? false;
}

/**
 * Why this entry refuses a request for the model `id`, once the host is up and its providers had their time. Else
 * undefined: the front door answers it, with a reason that names the provider when it refuses, but for a session with no
 * provider, whose prompts it would send upstream.
 */
async function refusedFor(folder, context, id) {
  triedAgain(folder);
  await folder.served;
  while (folder.refused === undefined && !folder.settled && !offers(folder, id)) await new Promise((resolve) => folder.changed.push(resolve));
  if (folder.refused !== undefined) return folder.refused.reason;
  if (offers(folder, id) || !(await Promise.race([folder.setup.isBare(), folder.held.left]))) return undefined;
  const fix = `fix: install a provider or sign in to one in the interface, which ${LOADER_ID} opens, then open OpenCode again to use it`;
  return [`${LOADER_ID} runs, but none of its providers offers ${id}`, ...folder.held.logged, fix].join("\n");
}

/**
 * Answers a request for a model of this loader's, waiting for the host.
 *
 * @implNote OpenCode runs the hooks that stood when a request began, so the front door's own would miss one that waited.
 * It has no message a plugin of its server could show either, so a reason is told as the request's error. An
 * interruption is heard a moment after it is made, and the front door ends none made before it was asked, so the entry
 * hears what is due before it hands a request on. One whose host was swapped meanwhile waits for the next, though the
 * stopped one failed it. For one whose host ended by itself another is started, once.
 */
async function answered(folder, context, event) {
  const begunAt = Date.now();
  let held;
  let refused;
  let isAnew = false;
  do {
    if (hasEnded(folder.held)) {
      if (isAnew || folder.unloaded) {
        refused = [`spisor did not start ${LOADER_ID}: the host ended by itself`, ...folder.held.logged, `fix: ${REINSTALL_FIX}`].join("\n");
        break;
      }
      isAnew = true;
      servedAnew(folder);
    }
    held = folder.held;
    await held.gate?.opened;
    refused = await refusedFor(folder, context, event.model.id).catch((error) => {
      if (folder.held === held) throw error;
    });
    await new Promise((resolve) => setImmediate(resolve));
  } while (folder.held !== held || held.gate !== undefined || hasEnded(held));
  const ended = event.kind !== "title" && event.kind !== "generate" && shared.endedAt.get(event.sessionID) >= begunAt;
  const message = ended ? "OpenCode ended the request" : refused;
  if (message === undefined) return folder.answer(event);
  event.response = refusalOf(message);
}

function refusalOf(message) {
  return Response.json({ type: "error", error: { type: "invalid_request_error", message } }, { status: 400 });
}

/** Holds the front door for `asking` when the folder unloads meanwhile. */
function waitedFor(folder, asking) {
  const held = asking.finally(() => folder.asking.delete(held));
  folder.asking.add(held);
  return held;
}

/** Whether a request goes to an address this entry gave, not to a provider of the user's that has the same id. */
function isAddressedToUs(folder, url) {
  return [...folder.addresses].some((address) => URL.canParse(address) && url.startsWith(new URL(address).href));
}

async function hooked(folder, context, providerID) {
  if (folder.hooked.has(providerID)) return;
  folder.hooked.add(providerID);
  const asked = (event) => {
    if (!isAddressedToUs(folder, event.request.url)) return undefined;
    return waitedFor(folder, answered(folder, context, event));
  };
  folder.registrations.push(await context.session.hook("http.request", asked, { providerID }));
}

/** Tells the front door that serves the folder which model OpenCode is configured for. */
function looked(folder) {
  const { look, configured } = folder;
  look?.({ default: { get: () => configured && { providerID: configured.providerID, modelID: configured.id } } });
}

/**
 * Follows the model OpenCode is configured for, as long as the folder is loaded.
 *
 * @implNote OpenCode builds its whole model list anew for each transform registered or disposed, so one registered for
 * each question holds up its event loop. One that stays is run whenever that list is built, so also when the user
 * configures another model, before OpenCode takes another prompt.
 */
function followedConfigured(folder, context) {
  folder.configuring ??= context.model
    .transform((editor) => {
      const configured = editor.default.get();
      folder.configured = configured === undefined ? undefined : { providerID: configured.providerID, id: configured.modelID };
      looked(folder);
    })
    .then((registration) => (folder.unloaded ? registration.dispose() : void folder.registrations.push(registration)));
  return folder.configuring;
}

/** The model OpenCode is configured for, asked once every plugin is loaded. */
async function configuredModel(folder, context) {
  await followedConfigured(folder, context);
  return folder.configured;
}

/**
 * The model of the session last used, but for the one named. A model that OpenCode brings counts only where it answered,
 * as a session whose prompt was refused keeps the one nobody chose.
 */
async function lastUsedModel(folder, context, sessionID) {
  const { data } = await context.session.list({ parentID: null, archived: false, order: "desc", limit: 100 });
  const newestFirst = data.filter(({ id, model }) => id !== sessionID && model !== undefined).sort((one, other) => other.time.updated - one.time.updated);
  for (const { id, model } of newestFirst) {
    if (!folder.builtIn.has(model.providerID) || (await hasAnswered(context, id, model))) return model;
  }
  return undefined;
}

/** Whether a model of the provider of `model` ever answered in the session. */
async function hasAnswered(context, sessionID, model) {
  return answersOf(await context.session.context({ sessionID })).some(({ providerID }) => providerID === model.providerID);
}

/** The models that answered, the oldest first. What only failed answered nothing. */
function answersOf(messages) {
  return messages.filter(({ type, error }) => type === "assistant" && error === undefined).map(({ model }) => model);
}

/**
 * What the user last chose in OpenCode's terminal, the newest first, and when it was written.
 *
 * @implNote The terminal picks a prompt's model by itself, from these too, and keeps them in a file no plugin is told of.
 */
function recentChoices() {
  try {
    const file = join(process.env.XDG_STATE_HOME || join(homedir(), ".local", "state"), "opencode", "model.json");
    return { models: readJson(file).recent.map(({ providerID, modelID }) => ({ providerID, id: modelID })), at: statSync(file).mtimeMs };
  } catch {
    return { models: [], at: 0 };
  }
}

function isSame(one, other) {
  return one.providerID === other?.providerID && one.id === other?.id;
}

/**
 * Whether OpenCode's terminal sent the prompt: `unsure` where the desktop app sends the same.
 *
 * @implNote The terminal alone sends both lists though they are empty, and `skills` only when there is one. The app leaves
 * empty lists out or sends all three, and tells its model in `metadata` except for a command. `run` sends no `agents`.
 */
function senderOf({ prompt: { files, agents, skills } }) {
  if (files === undefined || agents === undefined || skills?.length === 0) return "user";
  return files.length > 0 && agents.length > 0 ? "unsure" : "terminal";
}

/**
 * Who names the model of a prompt, as `by` in `RULES` tells, `messages` being what the session holds.
 *
 * @implNote A switch that is heard only after its prompt is not known here, so a command with a model that OpenCode brings
 * may be refused once.
 */
function askerOf(folder, session, messages, event) {
  if (event.metadata?.model !== undefined) return messages.some(({ type }) => type === "assistant") ? "user" : "app";
  if (session.model === undefined) return "nobody";
  return isNamed(folder, session, messages) && !isMovedOff(folder, session.id, session.model) ? "user" : senderOf(event);
}

/**
 * Whether the session's model is one it ran on before, or was switched to by the user or a command.
 *
 * @implNote The terminal creates a session with the model it shows and switches later only for a pick, for the one a
 * prompt was moved off, and for another agent, for which it may take the first model listed. After a compaction OpenCode
 * tells no answer from before it.
 */
function isNamed(folder, { id, model, agent }, messages) {
  const judged = folder.judged.get(id);
  const last = answersOf(messages).at(-1);
  if (isSame(model, last) || isSame(model, judged?.model)) return true;
  const isSwitched = isSame(model, folder.switched.get(id));
  if (!folder.builtIn.has(model.providerID)) return isSwitched || last !== undefined;
  const before = judged === undefined ? messages.findLast(({ type }) => type === "assistant") : judged;
  return isSwitched && (before === undefined || before.agent === agent);
}

/**
 * Who names the model of a prompt in the session, and the models it may have been meant for, the first that OpenCode
 * lists winning.
 *
 * @implNote The app keeps what its user chose to itself, so the model last used in this folder stands for it.
 */
async function wantedModels(folder, context, session, agents, event) {
  const messages = await context.session.context({ sessionID: session.id });
  const by = askerOf(folder, session, messages, event);
  if (by === "user") return { by, wanted: [session.model].filter((model) => model !== undefined) };
  const chosen = agentOf(session, agents)?.model;
  const others = by === "terminal" || by === "unsure" ? recentChoices().models : [await lastUsedModel(folder, context, session.id)];
  return { by, wanted: [chosen, answersOf(messages).at(-1), await configuredModel(folder, context), ...others].filter((model) => model !== undefined) };
}

/** The session's agent, or the one OpenCode runs a session on that names none, which it lists first. */
function agentOf(session, agents) {
  if (session.agent !== undefined) return agents.find(({ id }) => id === session.agent);
  return agents.find(({ mode, hidden }) => mode !== "subagent" && hidden !== true);
}

function isOurs(folder, model) {
  return [folder.known.providerID, ...folder.known.earlier].includes(model?.providerID) && !folder.theirs.has(model.providerID);
}

function asksFor(folder, models) {
  folder.asked.push(...models.filter((model) => !folder.asked.some((asked) => isSame(asked, model))));
}

/**
 * Lists a model of this loader's that a prompt is about to run on and that was never kept, before OpenCode looks for it.
 * The request to it then waits, and no other vendor's model is taken instead.
 *
 * @implNote A session that names no agent runs on OpenCode's default one, which it does not tell, so the models of all
 * that could be it are listed.
 */
async function prompted(folder, context, event, isLatest) {
  folder.isLoaded = true;
  const { session, agents, known, by, wanted } = await withinBound(toldBy(folder, context, event), TELL_BOUND_MILLISECONDS, late("OpenCode did not tell who chose the model", TELL_BOUND_MILLISECONDS));
  const isKnown = (model) => known.some((each) => isSame(each, model));
  const isMissing = (model) => isOurs(folder, model) && !isKnown(model);
  const defaults = session.model === undefined && session.agent === undefined ? agents.filter(({ mode }) => mode !== "subagent").map(({ model }) => model) : [];
  const missing = [session.model, ...wanted, ...defaults].filter(isMissing);
  if (missing.length > 0) {
    await foundTheirs(folder, context, missing.map(({ providerID }) => providerID));
    const first = wanted.find((model) => isMissing(model) || isKnown(model));
    asksFor(folder, [session.model, first, ...defaults].filter(isMissing));
    await context.provider.reload();
  }
  const { model, reason, isOff } = by === "user" ? { model: session.model } : await ruled(folder, context, { by, session, wanted, known, isLatest });
  if (!isLatest()) return;
  folder.refusedChoices.delete(session.id);
  folder.judged.delete(session.id);
  if (reason !== undefined) heldBack(folder, session.id, () => reason);
  else if (model !== undefined || isOff) folder.judged.set(session.id, { model, agent: session.agent, isOff });
}

/**
 * Refuses the session's requests until its next prompt, with what `reasonFor` answers for a model.
 *
 * @implNote A switch heard before names its model no more, nor does one that is told only now, so that sending the prompt
 * again is no yes to it.
 */
function heldBack(folder, sessionID, reasonFor) {
  folder.refusedChoices.set(sessionID, reasonFor);
  folder.switched.delete(sessionID);
  folder.refusedAt.set(sessionID, Date.now());
}

/** Has a prompt checked within the bound. A check that is overtaken by the session's next prompt decides nothing more. */
async function checked(folder, context, event) {
  const check = {};
  folder.checks.set(event.sessionID, check);
  const isLatest = () => folder.checks.get(event.sessionID) === check;
  const checking = prompted(folder, context, event, isLatest);
  try {
    await withinBound(checking, CHECK_BOUND_MILLISECONDS, late("the check of a prompt did not end", CHECK_BOUND_MILLISECONDS));
  } catch (error) {
    if (isLatest()) unjudged(folder, context, event, error);
  }
}

/** What OpenCode tells of a prompt: its session, the agents and models there are, who names its model and for whom it may be meant. */
async function toldBy(folder, context, event) {
  const session = await context.session.get({ sessionID: event.sessionID });
  const agents = (await context.agent.list()).data;
  const known = (await context.model.list()).data;
  return { session, agents, known, ...(await wantedModels(folder, context, session, agents, event)) };
}

/**
 * What becomes of a prompt whose model the user may not have chosen: what the first row says whose every fact holds. One
 * the user picked is not replaced, held or refused, except where OpenCode does not tell the pick. With one of ours chosen
 * before, one picked in a terminal on another machine (`--server`), or a free one in a terminal left open while the
 * server restarted, is replaced. A free one picked in the app while one of ours is chosen is refused once.
 *
 * `by` is who names the model: OpenCode's `app`, which tells nobody whether its user picked it; its `terminal`, which may
 * have taken it by itself; `unsure` where it is one of the two; or `nobody`, so that OpenCode is about to.
 * `to` is whose the model is: `ours`, `theirs` of a vendor the user set up, or a `free` one that OpenCode brings, also
 * when it lists it no more.
 * `meant` is what the user chose: `this` model, one of `ours` that OpenCode did not list, `another`, or `nothing`.
 * `host` is `up`, `off` by the user's setting, or `down`, and a prompt that reaches a row with it waits for the start.
 */
const RULES = [
  { to: ["ours"], then: "leave" },
  { by: ["app", "unsure"], to: ["theirs"], then: "leave" },
  { meant: ["this"], then: "leave" },
  { by: ["terminal", "unsure", "nobody"], meant: ["ours"], then: "move" },
  { by: ["terminal", "unsure"], to: ["free"], meant: ["another"], then: "move" },
  { to: ["theirs"], then: "leave" },
  { by: ["app"], meant: ["another"], then: "leave" },
  { host: ["off"], then: "leave" },
  { by: ["app"], meant: ["nothing"], host: ["up"], then: "leave" },
  { then: "refuse" },
];

/** The `then` of the first of `RULES` that holds. Each of `facts` is asked for once, and only when a row needs it. */
async function ruleFor(facts) {
  const found = new Map();
  const holds = async ({ then, ...row }) => {
    for (const [name, values] of Object.entries(row)) {
      if (!found.has(name)) found.set(name, await facts[name]());
      if (!values.includes(found.get(name))) return false;
    }
    return true;
  };
  for (const row of RULES) if (await holds(row)) return row.then;
}

/**
 * Has a prompt go where `RULES` says, `known` being what OpenCode lists, and answers its `model`, the `reason` when it is
 * refused, or that the user has the front door switched off, so that OpenCode picks as it does alone.
 *
 * @implNote A session without a model gets the one judged here, as OpenCode would run it on that of the newest session,
 * which may be one that was refused.
 */
async function ruled(folder, context, { by, session, wanted, known, isLatest }) {
  const others = known.filter((model) => !isOurs(folder, model));
  const isListed = (model) => others.some((each) => isSame(each, model));
  const listed = wanted.findIndex(isListed);
  const taken = session.model ?? wanted[listed] ?? others[0];
  if (taken === undefined) return {};
  const isGone = by !== "app" && !isListed(taken);
  const to = isOurs(folder, taken) ? "ours" : !isGone && (await isOfTheUsers(folder, context, taken.providerID)) ? "theirs" : "free";
  let choice;
  let host;
  const then = await ruleFor({
    by: () => by,
    to: () => to,
    meant: async () => (choice = await choiceOf(folder, context, { by, to, taken, wanted, listed })).meant,
    host: async () => (host = await stateOfHost(folder, context)),
  });
  if (then === "refuse") return { reason: refusedChoice(folder, { by, taken, wanted, chosen: choice.model }) };
  if (host === "off") return { isOff: true };
  const model = then === "move" ? choice.model : taken;
  if (isLatest() && (then === "move" || by === "nobody")) await movedTo(folder, context, session, model);
  return { model };
}

function nameOf({ providerID, id }) {
  return `${providerID}/${id}`;
}

/** Whether the user configured the provider in OpenCode or connected an account to it, unlike one OpenCode brings itself. */
async function isOfTheUsers(folder, context, providerID) {
  if (!folder.builtIn.has(providerID)) return true;
  let settings;
  const reading = await context.provider.transform((editor) => {
    settings = JSON.stringify(editor.get(providerID)?.provider.settings);
  });
  await reading.dispose();
  if (folder.builtIn.get(providerID) !== settings) return true;
  return (await context.integration.connection.active(providerID)) !== undefined;
}

/** What the user chose, as `meant` in `RULES` tells, and the model where it is not the one taken. */
async function choiceOf(folder, context, { by, to, taken, wanted, listed }) {
  if ((by === "terminal" || by === "unsure") && isPicked(taken, to, wanted, listed)) return { meant: "this" };
  const model = await firstOfOurs(folder, context, listed < 0 ? wanted : wanted.slice(0, listed));
  if (model !== undefined) return { meant: "ours", model };
  if (listed >= 0) return isSame(wanted[listed], taken) ? { meant: "this" } : { meant: "another", model: wanted[listed] };
  return { meant: by === "app" && folder.wasUsed ? "ours" : "nothing" };
}

/**
 * Whether the user may have picked the model in OpenCode's terminal, which keeps every pick: since its server runs, for a
 * vendor of theirs ever, or as one of `wanted` that is not simply the first listed.
 *
 * @implNote Its file changes with a variant or a favourite too, so of the models it held before, only one that came to the
 * top counts. Going through the recent ones by key writes nothing: a free one found that way while one of ours is chosen
 * is taken for one the terminal took.
 */
function isPicked(model, to, wanted, listed) {
  const { models, at } = recentChoices();
  const place = models.findIndex((each) => isSame(each, model));
  const isNew = at >= performance.timeOrigin && (place === 0 || !shared.recentAtStart.some((each) => isSame(each, model)));
  if (place >= 0 && (to === "theirs" || isNew)) return true;
  return wanted.findIndex((each) => isSame(each, model)) > listed;
}

/** Of `models` the first of ours, waiting for the start where one is of no provider OpenCode knows, which may be ours. */
async function firstOfOurs(folder, context, models) {
  for (const model of models) {
    if (isOurs(folder, model) || ((await isUnknown(context, model)) && (await hasStarted(folder, context)) && isOurs(folder, model))) return model;
  }
  return undefined;
}

async function isUnknown(context, { providerID }) {
  let provider;
  const reading = await context.provider.transform((editor) => {
    provider = editor.get(providerID);
  });
  await reading.dispose();
  return provider === undefined;
}

/** Waits for the host and what it offers, and answers whether it came. */
async function hasStarted(folder, context) {
  triedAgain(folder);
  await folder.served;
  if (folder.offer === undefined) await relisted(folder, context);
  return folder.offer !== undefined;
}

/** What came of the start, as `host` in `RULES` tells. */
async function stateOfHost(folder, context) {
  if (await hasStarted(folder, context)) return "up";
  return folder.refused?.reason.includes(`plugins.${FRONT_DOOR.plugin}.enabled`) ? "off" : "down";
}

/** Has the session's prompt go to `model`, which is listed first when it is ours. */
async function movedTo(folder, context, session, model) {
  if (isOurs(folder, model)) {
    asksFor(folder, [model]);
    await hooked(folder, context, model.providerID);
    await context.provider.reload();
  }
  if (session.model !== undefined) folder.movedFrom.set(session.id, { taken: session.model, chosen: model, at: Date.now() });
  await switchedTo(context, session.id, model);
}

async function switchedTo(context, sessionID, { providerID, id }) {
  await context.session.switchModel({ sessionID, model: { providerID, id } });
}

/** Whether `model` is the one a prompt of the session was moved off, and the user did not pick it since. */
function isMovedOff(folder, sessionID, model) {
  const moved = folder.movedFrom.get(sessionID);
  if (!isSame(moved?.taken ?? {}, model)) return false;
  const { models, at } = recentChoices();
  return at < moved.at || !models.some((each) => isSame(each, model));
}

/**
 * Hears that a session's model was switched, and sets the chosen one again when the terminal set the one it took.
 *
 * @implNote It does so for an empty Enter, and before each prompt, for as long as it has not heard of the move. A model set
 * where there was none may be one it took.
 */
async function switched(folder, context, { sessionID, model, previous }, created) {
  if (isMovedOff(folder, sessionID, model)) await switchedTo(context, sessionID, folder.movedFrom.get(sessionID).chosen);
  else if (previous !== undefined && previous !== null && !(created <= folder.refusedAt.get(sessionID))) folder.switched.set(sessionID, model);
}

/** Why the session's requests are refused until its next prompt: OpenCode took their model by itself. */
function refusedChoice(folder, { by, taken, wanted, chosen }) {
  const choice = chosen ?? wanted[0];
  const why = choice === undefined ? ", and no model is chosen" : chosen === undefined ? `: ${nameOf(choice)}, which you chose, is not offered` : `, though ${nameOf(chosen)} is chosen`;
  return [`OpenCode took ${nameOf(taken)} by itself${why}`, folder.refused?.reason, by === "app" ? CHOOSE_IN_APP_FIX : CHOOSE_FIX].filter((line) => line !== undefined).join("\n");
}

/** Refuses a request to a vendor nobody chose with the reason, the one for the session's title too. */
async function toldChoice(folder, context, event) {
  const { sessionID, model } = event;
  const reasonFor = folder.refusedChoices.get(sessionID);
  const reason = reasonFor === undefined ? await uncovered(folder, context, event) : await reasonFor(model);
  if (reason !== undefined) event.response ??= refusalOf(reason);
}

/**
 * Why a request is refused whose vendor OpenCode brings and no prompt of the session was judged for, or undefined.
 *
 * @implNote The vendor counts, not the model, since OpenCode asks a smaller one of the same vendor for a title.
 */
async function uncovered(folder, context, { sessionID, agent, model }) {
  const judged = folder.judged.get(sessionID);
  if (judged?.isOff || judged?.model.providerID === model.providerID) return undefined;
  try {
    if (isOurs(folder, model) || (await isOfTheUsers(folder, context, model.providerID)) || (await isOfAgent(context, agent, model))) return undefined;
    if (judged === undefined && (await answeredBefore(context, sessionID, model))) return undefined;
  } catch (error) {
    return untoldReason(model, error);
  }
  return refusedChoice(folder, { taken: model, wanted: [], chosen: judged?.model });
}

async function isOfAgent(context, agent, { providerID }) {
  return (await context.agent.list()).data.find(({ id }) => id === agent)?.model?.providerID === providerID;
}

/** Whether the model's vendor answered in the session, or in the one that began it, before this server ran. */
async function answeredBefore(context, sessionID, model) {
  if (await hasAnswered(context, sessionID, model)) return true;
  const { parentID } = await context.session.get({ sessionID });
  return parentID !== undefined && parentID !== null && (await answeredBefore(context, parentID, model));
}

function untoldReason(model, error) {
  return `${LOADER_ID} cannot tell whether you chose ${nameOf(model)}: ${error?.message ?? error}\n${CHOOSE_FIX}`;
}

/** Lists the models of ours that OpenCode is configured for, so that a program that picks one by itself finds it. */
async function configuredListed(folder, context) {
  const agents = (await context.agent.list()).data;
  asksFor(folder, [await configuredModel(folder, context), ...agents.map(({ model }) => model)].filter((model) => isOurs(folder, model)));
}

/**
 * Has the session's requests to a vendor that OpenCode brings refused, as it is not known who chose its model. Those to
 * the user's own vendors and to this loader's models go on.
 */
function unjudged(folder, context, { sessionID }, error) {
  process.stderr.write(`${LOADER_ID} cannot tell which model a prompt is meant for, so none that OpenCode brings answers it: ${error?.message ?? error}\n`);
  heldBack(folder, sessionID, async (model) => {
    if (isOurs(folder, model) || (await isOfTheUsers(folder, context, model.providerID).catch(() => false))) return undefined;
    return untoldReason(model, error);
  });
}

/** Lists what is known once every plugin is loaded, which an event may tell before this file hears events. */
async function onceLoaded(folder, context) {
  while (!folder.unloaded && (await context.plugin.list()).data.length === 0) await new Promise((resolve) => setTimeout(resolve, POLL_MILLISECONDS));
  if (folder.unloaded) return;
  await configuredListed(folder, context).catch(ignored);
  await relisted(folder, context);
}

async function heardEvents(folder, context) {
  for await (const { type, created, data } of context.event.subscribe({ types: [...ENDINGS, PLUGINS_LOADED, MODEL_SELECTED], signal: folder.hearing.signal })) {
    if (type === PLUGINS_LOADED) void onceLoaded(folder, context).catch(ignored);
    else if (type === MODEL_SELECTED) void switched(folder, context, data, created).catch(ignored);
    else shared.endedAt.set(data.sessionID, created);
  }
}

/** Gives the front door and the host up once no request waits for them, and the host once none runs any more. */
async function retired(folder) {
  await Promise.allSettled([...folder.asking]);
  folder.hearing.abort();
  clearTimeout(folder.settling);
  const left = await folder.frontDoor?.then((unload) => unload()).catch(ignored);
  if (left?.finished === undefined) return released(folder);
  void left.finished.then(() => released(folder));
}

async function unloaded(folder) {
  folder.unloaded = true;
  for (const registration of folder.registrations) await registration.dispose();
  const retiring = retired(folder);
  if (folder.asking.size === 0) await withinBound(retiring, UNLOAD_BOUND_MILLISECONDS, late("the host did not stop", UNLOAD_BOUND_MILLISECONDS)).catch(ignored);
}

/**
 * The plugin OpenCode loads, whose server calls `setup` once per project folder and waits for it before any prompt. So
 * that no prompt to a provider of the user's waits for this loader, `setup` lists the models kept from the last start and
 * returns, the host starts beside it, shared by all folders, and only a request for one of those models waits for it.
 */
export default {
  id: LOADER_ID,
  async setup(context) {
    const folder = { context, known: await keptModels(context), recent: [], builtIn: new Map(), refusedChoices: new Map(), movedFrom: new Map(), switched: new Map(), refusedAt: new Map(), judged: new Map(), checks: new Map(), registrations: [], hooked: new Set(), asked: [], theirs: new Set(), addresses: new Set(), asking: new Set(), changed: [], settled: false, unloaded: false, hearing: new AbortController() };
    folder.wasUsed = folder.known.models.length > 0;
    folder.recent = recentChoices().models.filter((model) => isOurs(folder, model));
    folder.registrations.push(await context.provider.transform((editor) => listed(folder, editor)));
    for (const providerID of [folder.known.providerID, ...folder.known.earlier]) await hooked(folder, context, providerID);
    folder.registrations.push(await context.session.hook("prompt", (event) => waitedFor(folder, checked(folder, context, event))));
    folder.registrations.push(await context.session.hook("http.request", (event) => toldChoice(folder, context, event)));
    shared.recentAtStart ??= recentChoices().models;
    void heardEvents(folder, context).catch(ignored);
    void onceLoaded(folder, context).catch(ignored);
    serve(folder, heldHost(folder));
    return () => unloaded(folder);
  },
};
