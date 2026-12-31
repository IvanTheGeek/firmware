/* One switch of stp_net.c: the firmware's spanning tree, in the surroundings that stp_sim.c has for it. This is built
 * as a library, and the net loads it once for each switch, so that each has variables of its own. */
#define main stp_sim_main
#define tcpip_output stp_sim_output
#define port_l2_forget_port stp_sim_forget_port
#include "stp_sim.c"
#undef tcpip_output
#undef port_l2_forget_port

#include "stp_net.h"

static int net_number;
static const struct net_calls *net;

void tcpip_output(void)
{
	const uint8_t *f = &uip_buf[RTL_FRAME_DESC_SIZE];
	uint16_t ports = HTONS(((const struct sim_pkt_out *)f)->rtl_tag.pmask);
	int head = offsetof(struct sim_pkt_out, msg_len), len = uip_len - head;

	for (int p = 0; p < NPORTS; p++)
		if (ports >> p & 1)
			net->send(net_number, p, f + head, len);
	uip_len = 0;
}

void port_l2_forget_port(uint8_t port)
{
	net->forget(net_number, port);
}

static void power_on(int number, const struct net_calls *calls)
{
	if (net) {
		fprintf(stderr, "dlclose() has kept the library, and with it what the switch knew before\n");
		exit(2);
	}
	net_number = number;
	net = calls;
	uip_ethaddr.addr[5] = (uint8_t)number;
	for (int p = 0; p < NPORTS; p++)
		sim_speed[p] = 2;
	stp_defaults();
}

static void command(const char *line)
{
	sim_cmd(line);
	if (err_status != ERR_OK) {
		fprintf(stderr, "the firmware refuses \"%s\"\n", line);
		exit(2);
	}
}

static void receive(int port, const uint8_t *bpdu, int len)
{
	struct sim_pkt_in *f = (struct sim_pkt_in *)uip_buf;
	int head = offsetof(struct sim_pkt_in, msg_len);

	memset(uip_buf, 0, sizeof(uip_buf));
	memcpy(f->stp_addr, "\x01\x80\xc2\x00\x00\x00", 6);
	f->rtl_tag.pmask = HTONS(port);
	f->vlan_tag.svlan = HTONS(0x8100);
	memcpy(&uip_buf[head], bpdu, len);
	uip_len = head + len;
	stp_in();
	if (uip_len) /* an answer, which the main loop sends */
		tcpip_output();
}

/* The switch reports each change of links, and the main loop hands that on */
static void links(uint16_t up)
{
	uint16_t changed = sim_links ^ up;

	links_set(up);
	if (changed && stp_enabled)
		stp_link_change(changed);
}

static uint8_t state(int port)
{
	return port_state((uint8_t)port);
}

__attribute__((visibility("default")))
const struct net_switch net_switch = { power_on, command, links, stp_timers, receive, state };
