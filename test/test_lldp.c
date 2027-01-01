/*
 * test_lldp.c - the frames of rtl837x_lldp.c, one for each port.
 *
 * What the switch sends is read like a neighbour reads it: the addresses, and
 * the TLVs one after the other. The module is compiled unmodified, and so is
 * rtl837x_port.c, which it asks about the ports.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "rtl837x_common.h"
#include "rtl837x_sfr.h"
#include "rtl837x_regs.h"
#include "rtl837x_lldp.h"
#include "machine.h"
#include "uip.h"
#include "phy.h"
#include <test/support.h>
#include <test/hw_mock.h>

#define PORTS 9
#define ALL 0x1ff

/* Port 4's number on the case is 5, and so on; ports 3 and 8 are the SFP slots. */
const struct machine machine = {
	.machine_name = "A Switch",
	.log_to_phys_port = { 6, 2, 3, 1, 5, 4, 7, 8, 9 },
	.sds_settings = { { .usage = SDS_SFP }, { .usage = SDS_SFP } },
};
struct machine_runtime machine_detected = { .isRTL8373 = 1 };
struct uip_eth_addr uip_ethaddr;
uip_ipaddr_t uip_hostaddr;
uint8_t uip_buf[UIP_CONF_BUFFER_ALLOC_SIZE];
uint16_t uip_len;
bool lldp_enabled;
char hostname[24] = "host";
char port_names[9][PORT_NAME_SIZE];
volatile uint32_t ticks;

/* A frame as the chip gets it: a description, the addresses, the tag for the chip, and LLDP. */
struct frame {
	uint8_t dst[6], src[6];
	struct rtl_tag tag;
	uint16_t type;
	uint8_t tlv[256];
};
static struct frame sent[PORTS];
static uint16_t len[PORTS];
static int frames[PORTS];

void tcpip_output(void)
{
	struct frame *f = (struct frame *)&uip_buf[RTL_FRAME_DESC_SIZE];

	for (int p = 0; p < PORTS; p++)
		if (f->tag.pmask == HTONS(1 << p)) {
			sent[p] = *f;
			len[p] = uip_len;
			frames[p]++;
		}
}

/* A PHY that has 1G in full duplex and offers all it can. */
void phy_read(uint8_t phy_id, uint8_t dev_id, uint16_t reg)
{
	(void)phy_id;
	(void)dev_id;
	SFR_DATA_U16 = reg == PHY_ANEG_CTRL ? 0x1000 : reg == PHY_ANEG_ADV ? 0x01e1 : reg == PHY_MMD31_GBCR ? 0x0200 : 0x0028;
}

void memcpyc(uint8_t *dst, const uint8_t *src, uint16_t n) { memcpy(dst, src, n); }
uint16_t strlen_x(const char *s) { return strlen(s); }

static void start(const uint8_t *mac)
{
	hw_reset();
	memset(sent, 0, sizeof(sent));
	memset(frames, 0, sizeof(frames));
	memset(port_names, 0, sizeof(port_names));
	memcpy(uip_ethaddr.addr, mac, 6);
	uip_ipaddr(&uip_hostaddr, 192, 168, 2, 2);
	lldp_logical_port_status = ALL;
}

/* The n-th TLV of this type that the port's frame has, its length in *l; of 127, the one that starts with these four bytes. */
static const uint8_t *tlv(int port, uint8_t type, const char *org, uint16_t *l)
{
	const uint8_t *p = sent[port].tlv, *end = (const uint8_t *)&sent[port] + len[port];

	while (p + 2 <= end && (p[0] || p[1])) {
		*l = (p[0] & 1) << 8 | p[1];
		if (p[0] >> 1 == type && (!org || !memcmp(p + 2, org, 4)))
			return p + 2;
		p += 2 + *l;
	}
	return NULL;
}

static bool is(int port, uint8_t type, const char *org, const void *value, uint16_t n)
{
	uint16_t l;
	const uint8_t *v = tlv(port, type, org, &l);

	return v && l == n && !memcmp(v, value, n);
}

static const uint8_t factory[6] = { 0x1c, 0x2a, 0xa3, 0x1a, 0x72, 0x45 };
/* as the firmware makes one from the chip's serial number, here with a port's number at the end */
static const uint8_t made[6] = { 0x06, 0x22, 0xee, 0x55, 0x66, 0x05 };

static void t_addresses(const uint8_t *mac, const char *whose)
{
	int ok = 1, apart = 1, same = 1;

	printf("[test] the addresses, with %s\n", whose);
	start(mac);
	lldp_send();
	for (int p = 0; p < PORTS; p++) {
		ok &= frames[p] == 1 && !memcmp(sent[p].dst, "\x01\x80\xc2\x00\x00\x0e", 6) && sent[p].type == HTONS(0x88cc)
		      && sent[p].tag.tag == HTONS(0x8899);
		apart &= (sent[p].src[0] & 3) == 2 && memcmp(sent[p].src, mac, 6);
		for (int q = 0; q < p; q++)
			apart &= !!memcmp(sent[p].src, sent[q].src, 6);
		same &= tlv(p, 1, NULL, &(uint16_t){ 0 }) == sent[p].tlv + 2 && sent[p].tlv[2] == 4 && !memcmp(sent[p].tlv + 3, mac, 6);
	}
	CHECK(ok, "each port gets one frame, to the nearest bridge");
	CHECK(apart, "from an address of its own, which isn't the switch's");
	CHECK(same, "and the chassis ID is the switch's address in all of them");
}

static void t_tlvs(void)
{
	static const uint8_t type[] = { 1, 2, 3, 5, 6, 7, 8 };
	int order = 1, number = 1;
	uint16_t l;

	printf("[test] what the frames say\n");
	start(factory);
	strcpy(port_names[4], "uplink");
	hw_reg_set(RTL8373_REG_MAC_L2_PORT_MAX_LEN + (4 << 8), 0x05f4);
	lldp_send();
	for (int p = 0; p < PORTS; p++) {
		const uint8_t *t = sent[p].tlv;
		char name[7] = "\5Port ?";

		for (unsigned i = 0; i < sizeof(type); i++, t += 2 + t[1])
			order &= t[0] == type[i] << 1;
		name[6] = '0' + machine.log_to_phys_port[p];
		number &= is(p, 2, NULL, name, 7);
	}
	CHECK(order, "chassis, port and TTL come first, and the rest in order");
	CHECK(number, "the port's ID has its number on the case");
	CHECK(is(0, 3, NULL, "\0\x78", 2), "a neighbour keeps it for 120 seconds");
	CHECK(is(0, 5, NULL, "host", 4) && is(0, 6, NULL, "A Switch host-test", 18), "the names are the switch's and its version's");
	CHECK(is(0, 8, NULL, "\5\1\xc0\xa8\2\2\1\0\0\0\0\0", 12), "and the address is its IP address");
	CHECK(is(4, 4, NULL, "uplink", 6) && !tlv(3, 4, NULL, &l) && !tlv(5, 4, NULL, &l), "a port's name is in that port's frame only");
	CHECK(is(4, 127, "\x00\x12\x0f\4", "\x00\x12\x0f\4\x05\xf4", 6), "and so is its longest frame");
	CHECK(is(4, 127, "\x00\x12\x0f\1", "\x00\x12\x0f\1\x03\x6c\x01\x00\x1e", 9), "a copper port tells of its PHY");
	CHECK(is(3, 127, "\x00\x12\x0f\1", "\x00\x12\x0f\1\0\0\0\0\0", 9), "an SFP port has none");
	lldp_shutdown(1 << 5);
	CHECK(is(5, 3, NULL, "\0\0", 2) && frames[5] == 2 && frames[4] == 1, "a port that is shut says so with a TTL of 0");
}

static void t_time(void)
{
	int at[40], n = 0;

	printf("[test] when it sends\n");
	start(factory);
	lldp_logical_port_status = ALL & ~(1 << 6);
	lldp_init();
	lldp_enabled = true;
	for (int s = 1, last = 0; s <= 100; s++) {
		ticks += SYS_TICK_HZ;
		if (s == 70)
			hw_reg_set(RTL837X_REG_LINKS_STS, 1 << 18);	/* port 2 gets a link */
		lldp_tick();
		if (frames[0] != last && n < 40)
			at[n++] = s;
		last = frames[0];
	}
	CHECK(n >= 4 && at[0] == 1 && at[1] == 2 && at[2] == 3 && at[3] == 4, "four frames in the first four seconds");
	CHECK(n >= 6 && at[4] == 34 && at[5] == 64, "then one every 30 seconds");
	CHECK(n == 10 && at[6] == 70 && at[9] == 73, "and four more when a port gets a link");
	CHECK(!frames[6], "none to a port where it is off");
}

int main(void)
{
	printf("== rtl837x_lldp.c tests ==\n");
	t_addresses(factory, "an address from the factory");
	t_addresses(made, "one made from the serial number, which ends in a port's number");
	t_tlvs();
	t_time();
	printf("\n%d checks, %d failed\n", tests_run, tests_failed);
	return tests_failed ? 1 : 0;
}
