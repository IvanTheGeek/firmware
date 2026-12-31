/* A net of switches that all run the firmware's spanning tree, on the build host.
 *
 * stp_sim.c has one switch, and messages that somebody wrote for it. Some faults need several switches that answer
 * each other. So here up to SWITCHES of them are cabled together, each one a copy of build/switch-a.so with variables
 * of its own. Time is only counted: each switch gets its ticks, and a BPDU takes 1 to 25 ms to the other end of its
 * cable.
 *
 * Only this file knows the cables, so after each step it can tell
 *  - whether a frame could go round: there is a ring of cables with every port on it forwarding;
 *  - what is lost: each switch has a computer that says something now and then, and what another one sends to it does
 *    not arrive, though there are cables to it. A port on the way is shut, or a switch still has it at another port.
 * And once the net is at rest, whether all messages name the right root.
 *
 * The nets are those of the list below, and some that are drawn at random.
 *
 *	./build/stp_net					all nets of this file
 *	./build/stp_net 'ab bc ca' '40 a stp prio 15' 7	one net with the seed 7, and all that happens in it
 */
#include <dlfcn.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "rtl837x_common.h"
#include "rtl837x_stp.h"
#include "stp_net.h"

#define SWITCHES 7
#define PORTS 9
#define CABLES 16
#define ON_THE_WAY 256 /* BPDUs */
#define BPDU_MAX 400
#define SEC 1000000LL /* time is in microseconds */
#define NEVER INT64_MAX

#define SLOWEST (SEC / 40) /* a BPDU */
#define LOOP_MAX SLOWEST /* two BPDUs can cross on their way */
#define LOST_MAX (5 * SEC) /* less than the three hellos after which a switch forgets a neighbour */
#define REST_MAX (40 * SEC) /* after the last event no port changes any more */
#define END (50 * SEC) /* after the last event the net is over */

#define RANDOM 200 /* nets */

/* A net has cables, each named by the switches at its ends, and events, each with its second:
 *	-ab, +ab	a cable from a to b is pulled, or put back
 *	-a, +a		switch a loses its power, or gets it back
 *	a stp prio 15	a command at switch a, or at all with *. Before they have power it goes into their config
 * All get their power within the first three seconds. The priority is 1 for a, 2 for b and so on: a is the root.
 * With a number at the end, nothing may be lost for more than that many seconds from the first event on. */
static const struct net {
	const char *what, *cables, *events;
	double most;
} nets[] = {
	{ "a line of four, whose cable in the middle goes and comes back", "ab bc cd", "40 -bc; 60 +bc", 0 },
	{ "a line of four, where one in the middle loses its power", "ab bc cd", "40 -b; 60 +b", 0 },
	{ "a star, whose root goes and comes back, and then the one in the middle becomes the root", "ab bc bd de",
		"40 -a; 60 +a; 80 b stp prio 0", 0 },
	{ "two switches with three cables, of which two go and come back", "ab ab ab",
		"40 -ab; 60 -ab; 80 +ab; 100 +ab", 0 },
	{ "a cable that has both ends in the same switch", "ab bb", "40 -bb; 60 +bb", 0 },
	{ "a ring of three, whose spare cable goes and comes back", "ab bc ca", "40 -bc; 60 +bc", 0 },
	{ "a ring of three, whose cables at the root go and come back", "ab bc ca",
		"40 -ab; 60 +ab; 80 -ca; 100 +ca", 0 },
	{ "a ring of four, whose cable at the root goes and comes back", "ab bc cd da", "40 -ab; 60 +ab", 0 },
	{ "a ring of three, where one cable goes shortly after another one came back", "ab bc ca",
		"40 -ca; 43 +ca; 46 -ab", 0 },
	{ "a ring of three, whose root gets a worse priority, and its old one back", "ab bc ca",
		"40 a stp prio 15; 60 a stp prio 1", 0 },
	{ "a ring of three, and next to it the root, which goes and comes back", "ab bc cd db", "40 -a; 60 +a", 0 },
	{ "four, each cabled to each, and next to them the root, which goes and comes back", "ab bc bd be cd ce de",
		"40 -a; 60 +a", 0 },
	{ "two rings with a common cable, and next to it the root, which goes and comes back", "ab bc bd cd be ce",
		"40 -a; 60 +a", 0 },
	{ "a ring of four with 8 seconds between messages, where one cable goes shortly after another one came back",
		"ab bc cd da", "0 * stp hello 8; 40 -bc; 48.5 +bc; 51 -da", 0 },
	{ "a ring of three with one message a second at most, whose root gets a worse priority when a cable is back",
		"ab bc ca", "0 * stp txhold 1; 40 -ab; 60 +ab; 60.1 a stp prio 5", 0 },
	{ "a ring of three with 9 seconds between messages, where one starts its spanning tree anew", "ab bc ca",
		"20 * stp hello 9; 40 c stp on", 0 },
	{ "a ring of three with 9 seconds between messages, whose cable at the root goes and comes back", "ab bc ca",
		"20 * stp hello 9; 40 -ab; 60 +ab", 0 },
	{ "the same, with one message a second at most", "ab bc ca",
		"20 * stp hello 9; 20 * stp txhold 1; 40 -ab; 60 +ab", 0 },
	{ "a ring of four, whose cable at the root goes: a quarter of a second is lost at most", "ab bc cd da",
		"40 -ab", 0.25 },
	{ "the same when the root loses its power", "ab bc cd da", "40 -a", 0.25 },
	{ "a ring of six, whose cable at the root goes: it takes the half second in which old news is in doubt",
		"ab bc cd de ef fa", "40 -ab", 0.9 },
};

static struct {
	void *lib; /* NULL = no power */
	const struct net_switch *is;
	char config[128]; /* commands, each with a ; after it */
	int prio, ports;
	int cable[PORTS], end[PORTS]; /* what is in each port */
	uint8_t state[PORTS];
	int learned[SWITCHES]; /* the port to the computer of each switch, from 1 on, 0 = not known */
	int64_t next, tick; /* when its next tick is due, or its power, and how long one is: no two clocks are alike */
	int64_t speaks; /* when its computer says something */
} sw[SWITCHES];

static struct {
	int sw[2], port[2]; /* its ends */
	bool in;
	int64_t last[2]; /* no BPDU overtakes the one before it */
} cable[CABLES];

static struct {
	int64_t at;
	int cable, to, len;
	uint8_t bpdu[BPDU_MAX];
} way[ON_THE_WAY];

/* Since when something is wrong, or -1, and the longest time that it was */
struct wrong {
	int64_t since, from, to;
};

static int switches, cables, on_the_way, failures;
static struct wrong loop, lost[SWITCHES][SWITCHES];
static int64_t now, last_event, last_change;
static int64_t lost_max = LOST_MAX;
static bool verbose, resting;
static uint64_t dice;

static int64_t between(int64_t least, int64_t most)
{
	dice ^= dice << 13;
	dice ^= dice >> 7;
	dice ^= dice << 17;
	return least + (int64_t)(dice % (uint64_t)(most - least + 1));
}

static double sec(int64_t t)
{
	return (double)t / SEC;
}

__attribute__((format(printf, 1, 2)))
static void tell(const char *format, ...)
{
	va_list args;

	if (!verbose)
		return;
	va_start(args, format);
	printf("%9.3f  ", sec(now));
	vprintf(format, args);
	va_end(args);
}

__attribute__((noreturn))
static void stop(const char *why, const char *what)
{
	fprintf(stderr, "%s: \"%s\"\n", why, what);
	exit(2);
}

static bool works(int c)
{
	return cable[c].in && sw[cable[c].sw[0]].lib && sw[cable[c].sw[1]].lib;
}

static uint8_t state_at(int c, int end)
{
	return works(c) ? sw[cable[c].sw[end]].state[cable[c].port[end]] : STP_DISABLED;
}

static int top(const int *with, int a)
{
	while (with[a] != a)
		a = with[a];
	return a;
}

/* Which switches are together, through all cables that work or through those that are open? Is there a ring? */
static bool join(int *with, bool open)
{
	bool ring = false;

	for (int a = 0; a < switches; a++)
		with[a] = a;
	for (int c = 0; c < cables; c++) {
		int a = top(with, cable[c].sw[0]), b = top(with, cable[c].sw[1]);
		if (!works(c) || (open && (state_at(c, 0) != STP_FORWARDING || state_at(c, 1) != STP_FORWARDING)))
			continue;
		ring |= a == b;
		with[a] = b;
	}
	return ring;
}

/* The computer at switch a sends a frame to the one at switch b, or to all if b is negative. Does it arrive? A switch
 * sends it to the port where it has learned b, or else to all. What is for all shows each switch where a is. */
static bool arrives(int a, int b)
{
	int at[SWITCHES] = { a }, by[SWITCHES] = { -1 }, n = 1;
	bool seen[SWITCHES] = { false };

	seen[a] = true;
	for (int i = 0; i < n; i++) {
		int x = at[i];
		if (x == b)
			return true;
		for (int p = 0; p < sw[x].ports; p++) {
			int c = sw[x].cable[p], end = sw[x].end[p], y = cable[c].sw[!end];
			if (c == by[i] || seen[y] || state_at(c, end) != STP_FORWARDING
				|| state_at(c, !end) < STP_LEARNING)
				continue;
			if (b < 0)
				sw[y].learned[a] = cable[c].port[!end] + 1;
			else if (sw[x].learned[b] && sw[x].learned[b] != p + 1)
				continue;
			if (state_at(c, !end) != STP_FORWARDING)
				continue;
			seen[y] = true;
			by[n] = c;
			at[n++] = y;
		}
	}
	return false;
}

static void judge(struct wrong *w, bool bad)
{
	if (bad && w->since < 0)
		w->since = now;
	if (w->since >= 0 && now - w->since >= w->to - w->from) {
		w->from = w->since;
		w->to = now;
	}
	if (!bad)
		w->since = -1;
}

static void look(void)
{
	int with[SWITCHES];
	bool ring = join(with, true);

	if (ring != (loop.since >= 0))
		tell("=== %s\n", ring ? "A LOOP" : "no loop any more");
	judge(&loop, ring);
	join(with, false);
	for (int a = 0; a < switches; a++)
		for (int b = 0; b < switches; b++)
			judge(&lost[a][b], top(with, a) == top(with, b) && !arrives(a, b));
}

static void look_at(int a)
{
	static const char *const name[] = { "off", "discarding", "learning", "forwarding" };
	bool any = false;

	for (int p = 0; p < sw[a].ports; p++) {
		uint8_t state = sw[a].lib ? sw[a].is->state(p) : STP_DISABLED;
		if (state == sw[a].state[p])
			continue;
		tell("%c: port %d, to %c, is %s\n", 'a' + a, p + 1, 'a' + cable[sw[a].cable[p]].sw[!sw[a].end[p]],
			name[state]);
		sw[a].state[p] = state;
		any = true;
		if (works(sw[a].cable[p])) /* what an empty port does is no matter */
			last_change = now;
	}
	if (any)
		look();
}

static void forgets(int a, int port)
{
	for (int b = 0; b < switches; b++)
		if (sw[a].learned[b] == port + 1)
			sw[a].learned[b] = 0;
	look();
}

static void check_root(int a, int says)
{
	int with[SWITCHES], root = -1;

	join(with, false);
	for (int b = 0; b < switches; b++)
		if (top(with, a) == top(with, b) && (root < 0 || sw[b].prio < sw[root].prio))
			root = b;
	if (says == root)
		return;
	printf("  FAIL: at %.2f s %c still says that %c is the root\n", sec(now), 'a' + a, 'a' + says);
	failures++;
	resting = false;
}

/* The BPDU: two bytes of length, three of LLC, two of protocol, version, type, flags, eight of the root, whose last one
 * is its number here, four of cost, eight of the bridge, two of the port, and the age. */
static void sends(int a, int port, const uint8_t *bpdu, int len)
{
	int c = port < sw[a].ports ? sw[a].cable[port] : -1, end = c < 0 ? 0 : sw[a].end[port];

	if (c < 0 || !works(c))
		return;
	if (bpdu[8] == 0x80) {
		tell("%c > %c: topology change\n", 'a' + a, 'a' + cable[c].sw[!end]);
	} else {
		tell("%c > %c: root %c with %u, cost %u, age %u, flags %02x\n", 'a' + a, 'a' + cable[c].sw[!end],
			'a' + bpdu[17], bpdu[10] >> 4,
			(unsigned)bpdu[18] << 24 | bpdu[19] << 16 | bpdu[20] << 8 | bpdu[21], bpdu[32], bpdu[9]);
		if (resting)
			check_root(a, bpdu[17]);
	}
	if (on_the_way == ON_THE_WAY || len > BPDU_MAX)
		stop("too much on the way", "");
	int64_t at = now + between(SEC / 1000, SLOWEST);
	if (at <= cable[c].last[end])
		at = cable[c].last[end] + 1;
	cable[c].last[end] = at;
	way[on_the_way].at = at;
	way[on_the_way].cable = c;
	way[on_the_way].to = !end;
	way[on_the_way].len = len;
	memcpy(way[on_the_way++].bpdu, bpdu, len);
}

static void links(void)
{
	for (int a = 0; a < switches; a++) {
		uint16_t up = 0;
		for (int p = 0; p < sw[a].ports; p++)
			up |= works(sw[a].cable[p]) << p;
		if (sw[a].lib)
			sw[a].is->links(up);
	}
	for (int i = 0; i < on_the_way; i++)
		if (!works(way[i].cable))
			way[i--] = way[--on_the_way];
	look();
}

static void speak(int a)
{
	sw[a].speaks = NEVER;
	if (sw[a].lib)
		arrives(a, -1);
	look();
}

static void command(int a, const char *line)
{
	if (!sw[a].lib) {
		if (strlen(sw[a].config) + strlen(line) + 2 > sizeof(sw[a].config))
			stop("too long for a config", line);
		strcat(strcat(sw[a].config, line), ";");
		return;
	}
	sscanf(line, "stp prio %d", &sw[a].prio);
	sw[a].is->command(line);
	look_at(a);
}

static void power(int a, bool on)
{
	static const struct net_calls calls = { sends, forgets };
	char path[] = "./build/switch-a.so", config[sizeof(sw[a].config)];

	if (on) {
		path[sizeof(path) - 5] = (char)('a' + a);
		sw[a].lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
		sw[a].is = sw[a].lib ? dlsym(sw[a].lib, "net_switch") : NULL;
		if (!sw[a].is)
			stop("no switch", dlerror());
		sw[a].is->power_on(a, &calls);
		sw[a].next = now + sw[a].tick;
		links();
		strcpy(config, sw[a].config);
		for (char *line = strtok(config, ";"); line; line = strtok(NULL, ";"))
			command(a, line);
		command(a, "stp on");
	} else {
		dlclose(sw[a].lib); /* it forgets everything */
		sw[a].lib = NULL;
		sw[a].next = NEVER;
		memset(sw[a].learned, 0, sizeof(sw[a].learned));
		look_at(a);
		links();
	}
}

/* Before anything happens, every computer says something. Half of them are silent afterwards, and the others say one
 * more thing within three seconds. So what a switch has learned can be from before the event, or from the middle of
 * it. */
static void happens(const char *what)
{
	int a = what[0] - 'a', b = what[1] - 'a', c = 0;
	bool in = what[0] == '+';

	tell("### %s\n", what);
	last_event = last_change = now;
	for (int x = 0; x < switches; x++) {
		speak(x);
		if (between(0, 1))
			sw[x].speaks = now + between(0, 3 * SEC);
	}
	if (what[0] == '*' && what[1] == ' ') {
		for (a = 0; a < switches; a++)
			command(a, what + 2);
	} else if (a >= 0 && a < switches && what[1] == ' ') {
		command(a, what + 2);
	} else if (in || what[0] == '-') {
		if (b >= 0 && b < switches && !what[2] && in != !!sw[b].lib) {
			power(b, in);
			return;
		}
		while (c < cables && (cable[c].in == in || 'a' + cable[c].sw[0] != what[1]
			|| 'a' + cable[c].sw[1] != what[2]))
			c++;
		if (c == cables)
			stop("nothing there to pull or to put in", what);
		cable[c].in = in;
		links();
	} else {
		stop("not an event", what);
	}
}

static void run(int64_t until)
{
	for (;;) {
		int a = 0, x = 0, m = 0;
		for (int b = 1; b < switches; b++) {
			a = sw[b].next < sw[a].next ? b : a;
			x = sw[b].speaks < sw[x].speaks ? b : x;
		}
		for (int i = 1; i < on_the_way; i++)
			m = way[i].at < way[m].at ? i : m;
		int64_t tick = sw[a].next, word = sw[x].speaks, bpdu = on_the_way ? way[m].at : NEVER;
		if (tick >= until && word >= until && bpdu >= until) {
			now = until;
			return;
		}
		if (bpdu < tick && bpdu < word) {
			uint8_t body[BPDU_MAX];
			int c = way[m].cable, to = way[m].to, len = way[m].len;
			now = bpdu;
			memcpy(body, way[m].bpdu, len);
			way[m] = way[--on_the_way];
			sw[cable[c].sw[to]].is->receive(cable[c].port[to], body, len);
			look_at(cable[c].sw[to]);
		} else if (word < tick) {
			now = word;
			speak(x);
		} else if (!sw[a].lib) {
			now = tick;
			power(a, true);
		} else {
			now = tick;
			sw[a].next += sw[a].tick;
			sw[a].is->tick();
			look_at(a);
		}
	}
}

static void build(const char *names)
{
	memset(sw, 0, sizeof(sw));
	memset(cable, 0, sizeof(cable));
	switches = cables = on_the_way = 0;
	for (const char *c = names; *c; c += c[2] ? 3 : 2, cables++) {
		for (int end = 0; end < 2; end++) {
			int a = c[end] - 'a', p;
			if (a < 0 || a >= SWITCHES || (c[2] && c[2] != ' ') || cables == CABLES
				|| (p = sw[a].ports++) == PORTS)
				stop("not a cable, or one too many", c);
			sw[a].cable[p] = cables;
			sw[a].end[p] = end;
			cable[cables].sw[end] = a;
			cable[cables].port[end] = p;
			switches = a < switches ? switches : a + 1;
		}
		cable[cables].in = true;
	}
	for (int a = 0; a < switches; a++) {
		snprintf(sw[a].config, sizeof(sw[a].config), "stp prio %d;", a + 1);
		sw[a].tick = SEC / STP_HZ + between(-4, 4);
		sw[a].next = between(0, 3 * SEC);
		sw[a].speaks = NEVER;
	}
}

/* The worst of what went wrong */
static void sum_up(void)
{
	struct wrong *w = &lost[0][0];

	for (int i = 0; i < SWITCHES * SWITCHES; i++)
		if (lost[i / SWITCHES][i % SWITCHES].to - lost[i / SWITCHES][i % SWITCHES].from > w->to - w->from)
			w = &lost[i / SWITCHES][i % SWITCHES];
	if (loop.to - loop.from > LOOP_MAX) {
		printf("  FAIL: a loop from %.2f to %.2f s\n", sec(loop.from), sec(loop.to));
		failures++;
	}
	if (w->to - w->from > lost_max) {
		int i = (int)(w - &lost[0][0]);
		printf("  FAIL: what %c sends to %c is lost from %.2f to %.2f s\n", 'a' + i / SWITCHES,
			'a' + i % SWITCHES, sec(w->from), sec(w->to));
		failures++;
	}
	if (last_change - last_event > REST_MAX) {
		printf("  FAIL: %.2f s after the last event a port still changes\n", sec(last_change - last_event));
		failures++;
	}
}

static void nothing_lost_so_far(void)
{
	for (int i = 0; i < SWITCHES * SWITCHES; i++)
		lost[i / SWITCHES][i % SWITCHES] = (struct wrong){ .since = -1 };
	look();
}

static void play(const char *names, const char *events, unsigned seed)
{
	char text[512], *next;
	int before = failures;

	dice = 88172645463325252ULL ^ seed * 0x9e3779b97f4a7c15ULL;
	for (int i = 0; i < 8; i++)
		between(0, 1);
	now = last_event = last_change = 0;
	resting = false;
	loop = (struct wrong){ .since = -1 };
	for (int i = 0; i < SWITCHES * SWITCHES; i++)
		lost[i / SWITCHES][i % SWITCHES] = loop;
	build(names);
	if (strlen(events) >= sizeof(text))
		stop("too many events", events);
	strcpy(text, events);
	for (char *event = text; event; event = next) {
		double at;
		int skip;
		if ((next = strchr(event, ';')))
			*next++ = 0;
		if (sscanf(event, "%lf %n", &at, &skip) != 1 || at * SEC < now)
			stop("not an event, or too early", event);
		run((int64_t)(at * SEC));
		if (event == text && lost_max < LOST_MAX)
			nothing_lost_so_far();
		happens(event + skip);
	}
	run(last_event + REST_MAX);
	if (strstr(events, "version stp")) /* the old protocol takes its time, so only the end counts */
		nothing_lost_so_far();
	resting = true;
	run(last_event + END);
	look();
	sum_up();
	if (failures > before && !verbose)
		printf("    ./build/stp_net '%s' '%s' %u\n", names, events, seed);
	for (int a = 0; a < switches; a++)
		if (sw[a].lib)
			dlclose(sw[a].lib);
}

/* A net of two to seven switches with one cable or more to spare, and six events. Two switches can have more than one
 * cable to each other, and a switch one to itself. In every fourth net some speak the old protocol. Most events meet
 * the root, and most come before the net has come to rest after the one before. */
static void draw(unsigned seed, char *names, char *events)
{
	static const double wait[] = { 0.3, 1, 3, 8, 20 };
	int order[SWITCHES], ports[SWITCHES] = { 0 }, prio[SWITCHES], ends[CABLES][2], n, spare, on = 0, count = 0;
	bool in[CABLES], power[SWITCHES];
	double at = 40;

	dice = 0x2545f4914f6cdd1dULL ^ seed * 0x9e3779b97f4a7c15ULL;
	for (int i = 0; i < 8; i++)
		between(0, 1);
	n = between(2, SWITCHES);
	for (int a = 0; a < n; a++) {
		int i = between(0, a);
		order[a] = order[i];
		order[i] = a;
		prio[a] = a + 1;
		power[a] = true;
		on++;
		if (seed % 4 == 0 && between(0, 2) == 0)
			events += sprintf(events, "0 %c stp version stp; ", 'a' + a);
	}
	spare = between(1, n);
	for (int i = 1; i < n + spare; i++) {
		int a = order[i < n ? i : between(0, n - 1)], b = order[between(0, i < n ? i - 1 : n - 1)];
		if (ports[a] > PORTS - 2 || ports[b] > PORTS - 2)
			continue;
		ports[a]++;
		ports[b]++;
		in[count] = true;
		ends[count][0] = a;
		ends[count++][1] = b;
		names += sprintf(names, "%s%c%c", count > 1 ? " " : "", 'a' + a, 'a' + b);
	}
	for (int i = 0; i < 6; i++, at += wait[between(0, 4)]) {
		int root = 0, a, c = between(0, count - 1), what = between(0, 9);
		for (int b = 0; b < n; b++)
			if (power[b] && (!power[root] || prio[b] < prio[root]))
				root = b;
		a = between(0, 9) < 7 ? root : (int)between(0, n - 1);
		events += sprintf(events, "%s%.1f ", i ? "; " : "", at);
		if (what < 3 && power[a]) {
			for (bool taken = true; taken;) {
				taken = false;
				prio[a] = between(0, 15);
				for (int b = 0; b < n; b++)
					taken |= b != a && prio[b] == prio[a];
			}
			events += sprintf(events, "%c stp prio %d", 'a' + a, prio[a]);
		} else if (what < 6 && (!power[a] || on > 2)) {
			power[a] = !power[a];
			on += power[a] ? 1 : -1;
			prio[a] = a + 1;
			events += sprintf(events, "%c%c", power[a] ? '+' : '-', 'a' + a);
		} else {
			in[c] = !in[c];
			events += sprintf(events, "%c%c%c", in[c] ? '+' : '-', 'a' + ends[c][0], 'a' + ends[c][1]);
		}
	}
}

int main(int argc, char **argv)
{
	char names[3 * CABLES], events[512];

	alarm(300); /* the firmware may hang */
	if (argc == 4) {
		verbose = true;
		play(argv[1], argv[2], (unsigned)atoi(argv[3]));
		return failures != 0;
	}
	if (argc != 1)
		stop("this needs cables, events and a seed, or nothing", argv[1]);
	for (size_t i = 0; i < sizeof(nets) / sizeof(nets[0]); i++) {
		printf("%zu. %s\n", i + 1, nets[i].what);
		lost_max = nets[i].most ? (int64_t)(nets[i].most * SEC) : LOST_MAX;
		for (unsigned seed = 1; seed <= 10; seed++)
			play(nets[i].cables, nets[i].events, seed);
	}
	printf("%zu. %d nets at random\n", sizeof(nets) / sizeof(nets[0]) + 1, RANDOM);
	lost_max = LOST_MAX;
	for (unsigned seed = 1; seed <= RANDOM; seed++) {
		draw(seed, names, events);
		play(names, events, seed);
	}
	if (failures) {
		printf("\n%d check(s) failed\n", failures);
		return 1;
	}
	printf("\nall nets passed\n");
	return 0;
}
