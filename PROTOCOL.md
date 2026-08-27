# Protocol

`mod-remote-control` listens on **TCP `127.0.0.1:51000`** (configurable) and speaks
**newline-delimited JSON**: one JSON object per line, UTF-8, `\n`-terminated, in both
directions. A trailing `\r` on incoming lines is tolerated, so `ncat`/telnet work for
poking at it by hand.

The listener is bound to loopback only. It is never reachable from another machine.

## Connecting

On connect the server sends an unsolicited greeting:

```json
{"event":"hello","protocol":1,"audacity":"3.7.8","module":"0.1.0"}
```

`protocol` is the version of *this document*. Bump it for any breaking change;
clients should refuse a `protocol` they do not understand.

## Requests

```json
{"id":1,"cmd":"start_recording"}
```

`id` is a client-chosen integer, echoed on the matching reply so replies can be
correlated. It is optional; omitting it makes replies come back with `"id":0`,
which is fine for fire-and-forget clients but useless if you have more than one
request in flight.

| `cmd` | Effect | Reply |
|---|---|---|
| `start_recording` | Starts recording in the focused project, exactly as the Record button does | `{"id":N,"ok":true}` |
| `stop` | Stops recording or playback. Harmless when nothing is running | `{"id":N,"ok":true}` |
| `get_status` | Reads the current transport state | `{"id":N,"ok":true,"recording":b,"playing":b,"paused":b}` |

Failures share one shape:

```json
{"id":1,"ok":false,"error":"already recording"}
```

Errors you can expect: `no active project`, `already recording`,
`unknown command: <verb>`, `malformed JSON`, `missing "cmd"`, `"cmd" must be a
string`, `"id" must be an integer`, `request line too long` (over 64 KiB without a
newline — the connection is then closed).

## Events

Unsolicited, no `id`:

```json
{"event":"transport","recording":true,"playing":false,"paused":false}
```

Emitted on **every** transport change, whatever caused it — a command from this
socket, the user clicking Record in Audacity's toolbar, a selection-limited
recording reaching its end, a device error, or the disk filling up.

**Clients should treat these events as the source of truth, not their own
command history.** That is the entire reason this module exists: Audacity's
`mod-script-pipe` cannot answer "are you recording?" without stopping the
recording, so any external integration that tracks state by remembering what it
asked for will silently desync the first time the user touches Audacity directly.

Events are only sent when the state actually changes; identical consecutive
snapshots are suppressed.

## Example session

```
← {"event":"hello","protocol":1,"audacity":"3.7.8","module":"0.1.0"}
→ {"id":1,"cmd":"get_status"}
← {"id":1,"ok":true,"recording":false,"playing":false,"paused":false}
→ {"id":2,"cmd":"start_recording"}
← {"event":"transport","recording":true,"playing":false,"paused":false}
← {"id":2,"ok":true}
→ {"id":3,"cmd":"stop"}
← {"event":"transport","recording":false,"playing":false,"paused":false}
← {"id":3,"ok":true}
```

### Events can arrive before the reply that caused them

Note the order above: the `transport` event precedes the `ok`. That is what
actually happens, on every transport command, and it is structural rather than a
race. The module runs the action synchronously on Audacity's GUI thread;
`AudioIO` publishes the transport change from inside `StartStream`/`StopStream`,
before those return, so the event is broadcast while the command is still
executing. The reply is written afterwards.

**Do not wait for a reply before subscribing to events**, and do not treat the
reply as the moment the state changed. A client that sends `start_recording`,
blocks until `ok`, and only then begins reading will miss the event every time.

Treat the two as independent streams: replies tell you a command was accepted,
events tell you what the transport is doing. Correlate replies by `id`, and let
events drive your state.

## Behaviours worth knowing

These are inherited from Audacity and are *not* bugs in the module — they are
what the Record button does too:

- **A selection region limits the recording.** If the project has a non-empty
  selection, Audacity records only for its duration and then stops on its own.
  You will get a `transport` event with `recording:false` that you did not ask
  for. Clear the selection first if you want an open-ended recording.
- **New track vs. append** follows the user's Audacity preference. The module
  always takes the user's first choice, the same as pressing Record.
- **Input monitoring is not recording.** Audacity reports monitoring as its own
  kind of stream; `recording` stays `false` while monitoring.

## Multiple clients

Several clients may connect at once. Every client receives every `transport`
event. Replies go only to the client that made the request.

## Configuration

| | |
|---|---|
| Port | `/RemoteControl/Port` in Audacity preferences, default `51000` |
| Override | `AUDACITY_REMOTE_CONTROL_PORT` environment variable, wins over the preference |

If the port cannot be bound, the module logs and stays silent — Audacity starts
normally with no listener rather than showing an error dialog.
