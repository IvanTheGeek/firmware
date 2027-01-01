# What this branch adds to RTLPlayground's main

The firmware is [RTLPlayground's](https://github.com/RTLPlayground/firmware). This branch, `main-itg`, is its `main`
(`f4344c5`) with the changes below. Each is on a branch of its own that starts from their `main`, so that any of them
can go there alone, or on top of the branch that its line names. The last column has the pull requests that are open
there. Once RTLPlayground takes one, it comes back with their `main`, and its line here goes.

**What the switch does**

| Change | What you notice | Branch | Pull request |
|---|---|---|---|
| An SFP port's receiver is checked again once a second. If it has a signal and no lock, it is reset, at first every second and in the end every 64 | the port no longer stays dead after the other end of a DAC went away and came back | `serdes-sfp-rx-check` | [1173](https://github.com/RTLPlayground/firmware/pull/1173) |
| Spanning tree: a port without a link stays in "discarding" when spanning tree is turned on | the web page no longer shows empty ports as forwarding | vlw's `pr1-stp-linkdown-discarding` | [1146](https://github.com/RTLPlayground/firmware/pull/1146) |
| Spanning tree: pulling the cable of a port that was blocked for a loop ends the block | the next device in that port waits 3 seconds, as on any port, not 30 | `stp-loop-hold-link-down` | |
| Spanning tree: when the network changes, a switch also forgets the addresses that it learned at a port which it shuts for that change | in a ring of switches, a computer that says nothing by itself is reached at once when a pulled cable is back. Before, what was for it could go to the shut port, for up to five minutes | `stp-clear-shut-ports` | |
| Spanning tree: a switch puts its other ports back to discarding each time the news about the root changes, before it agrees to it, and an agreement that was meant for older news opens no port | a ring of switches stays free of loops when its root is switched off or gets a worse priority. Before, there was a loop of 2 to 10 seconds in half of the cases, and now and then a longer one | `stp-root-loop` | |
| Spanning tree: when it starts on a link that is already up, a port sends its first message at once. Before, it waited for the hello time | with a hello time of 4 to 10 seconds, switches no longer take each other for computers at the start and make a loop until the first message | `stp-first-message` | |
| Spanning tree: when the root is gone, or the way to it gets longer, a switch doubts for half a second what others say of that root, unless they were nearer to it than itself, and then asks them again. And what a port has heard is void once the switch itself has better news | a ring that loses its root has no loop when some of its switches have an older firmware or are bridges of Open vSwitch, whose old news can go round. Before, with one switch of ours among such bridges, there was one of 6 seconds or more each time. Some changes can still bring one of a few seconds there, mostly a priority that is set by hand | `stp-old-news` | |
| Spanning tree: a port that was the way to the root a moment ago opens again as soon as the switch on the other side agrees. Before, it stayed shut for 15 seconds | after a second change soon after the first one, a switch in a ring is cut off for one or two seconds, not for up to 16. With an older firmware in the ring that can still happen | `stp-old-root-port`, on top of `stp-root-loop` and `stp-old-news` | |
| Spanning tree: when the root or the way to it changes, a switch tells the next one at once. Before, it waited for its next regular message, up to two seconds later, or ten with a hello time of ten | the news is with all switches of a ring in a moment, and none of them goes by the old news meanwhile | `stp-news-at-once` | |
| Spanning tree: what a port may not say yet, since it has sent as many messages as `stp txhold` allows in a second, it says in the next second. Before, that waited for its next regular message | with the change above, a ring of three switches that loses its root is whole again in about a second. Before, it took up to two | `stp-held-back` | |
| Spanning tree: a switch tells its neighbors of every change at once. Before, a second one within three seconds of the first waited for the next regular message, and that could come too late to tell of it | after two changes shortly after one another, nobody goes on sending to the old place, which could last up to five minutes | `stp-each-change`, on top of `stp-clear-shut-ports` and `stp-held-back` | |
| Spanning tree: when the root gets a worse priority, a switch goes by what that root says itself, not by the old news that others still pass on. And what a neighbor said is void once its port there says that this switch is the way to the root | with bridges of Open vSwitch in the net, 2 of 100 such changes make a loop, not 8. It has a price there: part of the net is cut off for more than five seconds after 3 of 100, not 1, until the old news has died out. With this firmware alone nothing changes, except with `stp txhold 1`: there part of the net was cut off for more than five seconds after 36 of 1,000 such changes, and now after 1 | `stp-own-word`, on top of `stp-old-news` | |
| Spanning tree: a switch sees at once that a cable was pulled or put in. Before, it looked once a second. It also sees that a cable was out for less than a second, and then its port starts anew | a ring of switches that loses a cable is whole again sooner. A real switch notices after 0.4 seconds that a 2.5G copper cable is gone, and a ring of three was whole again after 0.42 seconds, not 0.5 to 1.3. Beyond that time, in the net of the tests, three or four switches take 0.07 seconds, not 0.6, and five to seven take 0.6, not 1.1. A port doesn't stay open any more when its cable quickly moves to another switch | `stp-link-at-once` | |
| Each port sends its LLDP, LACP and spanning tree messages from an address of its own. Before, LLDP and LACP had the switch's own address as the sender, and with some addresses so did one port's spanning tree messages | with a spare cable that spanning tree has shut, a neighbor no longer looks for the switch at that cable. Before, a computer behind the neighbor could lose the switch and its web page for up to 20 seconds at a time | `port-own-address` | |
| On board versions 1.1 and 1.2, port 5 has no signal flag any more. The pin it was read from is one of the port's own lights | the port's details no longer say that the signal is lost while a 1G link works | `pcb43-v1-port5-los` | [1179](https://github.com/RTLPlayground/firmware/pull/1179) |
| The serial console holds 127 characters that come in while a command runs, where it held 16. A character that finds no room is dropped, where it was written over one that waited | a few commands pasted into the serial console at once are all run as they were typed. A whole config still needs a pause after each line | `serial-paste-ring` | |
| The `l2` command, the list of learned addresses, ends when it has been through the table once. Before, it waited for the first address of the list to come up again | the switch no longer stops answering, its web page too, when that address goes while the list is printed | `l2-list-end` | |
| A switch that is to forget the addresses of a port does so every time: after a change that spanning tree tells of, and with the command `l2 forget`. Before, the chip now and then cleared the ports of the last such request instead | after a cable or a switch went, what is for a computer that says nothing could go to the old place for up to five minutes. On a real switch one request in four to one in three was lost | `l2-forget-every-time` | |
| A module whose speed the firmware doesn't know, such as one for Fibre Channel, switches its own port off and nothing else. Before, it could switch the other SFP port off as well, until that port's module was plugged in again | the other port keeps its link. The odd module's own port still takes a speed set by hand, such as `sfp 5 10g` | `sfp-unknown-rate` | |
| Pin 10 of the chip is a plain pin when a board's file names it as a port's signal line. Before, it stayed the light of a port | on a board like that, 2G5F4-10G2 V1.01, the port's details tell of the signal, not of a light. Not tried on one | `gpio10-mux` | |
| The Ports page says what its MTU counts: the largest whole frame, so 9018 for an MTU of 9000 | who enters 9000 for jumbo frames no longer wonders why the traffic stops | `mtu-note` | |
| The Ports page sets the speed of an SFP port. Before, it sent the number of the slot, where the switch takes the port's | a speed that is chosen there for an SFP port is set. Before, nothing happened, and the page didn't say so | aalaei's `fix/web-sfp-speed-port` | [1188](https://github.com/RTLPlayground/firmware/pull/1188) |
| The web page shows why the switch refuses a command. Before, it showed nothing | who enters a hello time of 20 seconds for spanning tree, for one, now reads that it goes from 1 to 10 | DrDoof's `fix/gui-rejected-command-toast` | [1046](https://github.com/RTLPlayground/firmware/pull/1046) |
| The DHCP client reads an answer up to the end of its packet and no further. Before, it took what was missing from what an earlier packet had left in memory | an answer that is cut short no longer gives the switch an address that isn't in it | DrDoof's `fix/dhcp-options-bound` | [1008](https://github.com/RTLPlayground/firmware/pull/1008) |
| The help of the `sfp` command says `sfp`, and every speed that it takes. Before, it said `tsfp`, without `100m` and `auto` | who mistypes that command, at the console or on the web page, reads how it goes | `sfp-usage` | |
| `/counters.json`, which has the counters of a port for the web page and for tools, ends with that port's last one. Before, the first three of the next port came after it | a tool no longer takes another port's traffic for this one's | `counters-json` | |

**Its pages**

| Change | Branch | Pull request |
|---|---|---|
| The page about SFP ports has the right name for the switch with two 10G slots | `pcb43-v1-port5-los` | [1179](https://github.com/RTLPlayground/firmware/pull/1179) |
| The page for those who write a tool, `doc/api.md`, numbers the counters as `/counters.json` sends them, from 38 on, too. The good frames out and in are 46 and 47, not 54 and 55 | `counters-json` | |

**Its tests**

| Change | What it is for | Branch | Pull request |
|---|---|---|---|
| A net of up to seven switches that all run the firmware's spanning tree, on the PC. Cables, switches and settings change, and the test says whether a frame can go round, whom nobody reaches any more, and which switch they take for the root | spanning tree had a test with one switch only, and many faults take two or three | `stp-net` | |
| `tools/check_device_docs.py`, which compares the pages about boards with the boards' files, runs again. It had stopped at its start since the file went that it read the boards with | whoever adds a board can check its page. Of the 9 errors that it finds today, two are links that lead nowhere | `board-docs-check` | |

**On this branch alone**

- That test has fifteen more nets here, and 200 that are drawn at random. The fifteen all fail with RTLPlayground's
  `main`: they need the changes to spanning tree above. When one of those goes there, a net that needs it can go along.
- The version says `itg`, such as `v0.1.0-itg-1a2b3c4`, so that nobody takes a build of this branch for one of
  RTLPlayground's own.
