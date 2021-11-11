#include "../src/sender.h"
#include <sys/types.h>
#include <arpa/inet.h>
#include <time.h>
#include "../src/timespec.h"
#include <libnet.h>
#include "../src/log.h"
#include <inttypes.h>

static uint16_t confirm_data_pack(uint8_t ttl, uint8_t flowid)
{
	uint16_t retval = (ttl << 8) + flowid;
	return retval;
}

int main()
{
    log_init(LOG_EXTRA, "single.log.txt", 1, 1024*1024*128);
    uint32_t dst;
    inet_pton(AF_INET, "8.8.8.8", &dst);
    uint8_t flowid = 1;
    uint8_t ttl = 3;
    uint16_t checksum = 1;
    struct sender *sender = sender_create("eno1");
    if(!sender) printf("not sender\n");

    uint16_t data = confirm_data_pack(ttl, flowid);

    if(!sender_send_icmp(sender, dst, ttl, checksum, 0, data));

}
