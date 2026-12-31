/* What stp_net.c and each of its switches, net_switch.c, know of each other. */
#ifndef STP_NET_H
#define STP_NET_H

#include <stdint.h>

/* What a switch does by itself: it sends a BPDU, which goes from its length field on, or it forgets the addresses that
 * it has learned at a port. */
struct net_calls {
	void (*send)(int number, int port, const uint8_t *bpdu, int len);
	void (*forget)(int number, int port);
};

struct net_switch {
	void (*power_on)(int number, const struct net_calls *calls); /* the number is the end of its address */
	void (*command)(const char *line);
	void (*links)(uint16_t ports); /* the ports that have a link from now on */
	void (*tick)(void); /* STP_HZ times a second */
	void (*receive)(int port, const uint8_t *bpdu, int len);
	uint8_t (*state)(int port); /* STP_DISABLED to STP_FORWARDING */
};

#endif
