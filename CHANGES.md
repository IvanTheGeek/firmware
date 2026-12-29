# What this branch adds to RTLPlayground's main

The firmware is [RTLPlayground's](https://github.com/RTLPlayground/firmware). This branch, `main-itg`, is its `main`
(`6485cee`) with the changes below. Each is on a branch of its own that starts from that `main`, so that any of them can
go there alone. The last column has the pull requests that are open there. Once RTLPlayground takes one, it comes back
with their `main`, and its line here goes.

**What the switch does**

| Change | What you notice | Branch | Pull request |
|---|---|---|---|
| An SFP port's receiver is checked again once a second. If it has a signal and no lock, it is reset, at first every second and in the end every 64 | the port no longer stays dead after the other end of a DAC went away and came back | `serdes-sfp-rx-check` | [1173](https://github.com/RTLPlayground/firmware/pull/1173) |
| Spanning tree: a blocked port is blocked again when the loop returns while the port is learning | it no longer stays in "learning" for as long as the loop lasts, which lost frames for devices on other ports | DrDoof's `fix/stp-loop-hold-learning` | [1010](https://github.com/RTLPlayground/firmware/pull/1010) |
| Spanning tree: a port without a link stays in "discarding" when spanning tree is turned on | the web page no longer shows empty ports as forwarding | vlw's `pr1-stp-linkdown-discarding` | [1146](https://github.com/RTLPlayground/firmware/pull/1146) |
| Spanning tree: pulling the cable of a port that was blocked for a loop ends the block | the next device in that port waits 3 seconds, as on any port, not 30 | `stp-loop-hold-link-down` | |
| On board versions 1.1 and 1.2, port 5 has no signal flag any more. The pin it was read from is one of the port's own lights | the port's details no longer say that the signal is lost while a 1G link works | `pcb43-v1-port5-los` | [1179](https://github.com/RTLPlayground/firmware/pull/1179) |
| The serial console holds 127 characters that come in while a command runs, where it held 16. A character that finds no room is dropped, where it was written over one that waited | a few commands pasted into the serial console at once are all run as they were typed. A whole config still needs a pause after each line | `serial-paste-ring` | |

**Its pages**

| Change | Branch | Pull request |
|---|---|---|
| Three board pages name the machine as the build knows it | `docs-board-page-names` | [1171](https://github.com/RTLPlayground/firmware/pull/1171) |
| The page about SFP ports has the right name for the switch with two 10G slots | `pcb43-v1-port5-los` | [1179](https://github.com/RTLPlayground/firmware/pull/1179) |

**On this branch alone**

- The version says `itg`, such as `v0.1.0-itg-1a2b3c4`, so that nobody takes a build of this branch for one of
  RTLPlayground's own.
