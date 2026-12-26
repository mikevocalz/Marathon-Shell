// dhcpcd -c hook. Never copy DHCP text into shell commands or resolver directives.
#include <sys/socket.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../src/devices/qnx/link-state.h"

#ifdef R1_LEASE_TEST
#define CONFIG "resolv.conf"
#else
#define CONFIG "/netstate/marathon-resolv.conf"
#endif

static int parse_list(const char *s, char *out, size_t space) {
    if (!s || !*s || strlen(s)>512) return -1;
    unsigned accepted=0;
    size_t total=0;
    while (*s) {
        s+=strspn(s," \t");
        if (!*s) break;
        const size_t length=strcspn(s," \t");
        char ip[INET_ADDRSTRLEN];
        if (!length || length>=sizeof ip) return -1;
        memcpy(ip,s,length);
        ip[length]=0;
        struct in_addr v;
        if (inet_pton(AF_INET,ip,&v)!=1 || !usable_ipv4(ntohl(v.s_addr))) return -1;
        s+=length;
        if (accepted>=3) continue;
        int n=snprintf(out+total,space-total,"nameserver %s\n",ip);
        if (n<0 || (size_t)n>=space-total) return -1;
        total+=(size_t)n;
        accepted++;
    }
    return accepted?(int)total:-1;
}

#ifdef R1_SERVICE_POLICY_ID
#include "../service-policy.h"
#endif

int main(void) {
#ifdef R1_SERVICE_POLICY_ID
    if (!r1_enter_service_policy("marathon_dns_t"))
        return 77;
#endif
    const char *iface=getenv("interface"), *why=getenv("reason");
    if (!iface || !why) return 1;
#if defined(R1_LEASE_TEST) || defined(R1_LEASE_VM)
    if (strcmp(iface,"vtnet0") && strcmp(iface,"wlan0")) return 1;
#else
    if (strcmp(iface,"wlan0")) return 1;
#endif
    if (!strcmp(why,"PREINIT") || !strcmp(why,"EXPIRE") || !strcmp(why,"RELEASE") || !strcmp(why,"NOCARRIER")
        || !strcmp(why,"STOP") || !strcmp(why,"DEPARTED") || !strcmp(why,"FAIL")) {
        unlink(CONFIG);
        return 0;
    }
    if (strcmp(why,"BOUND") && strcmp(why,"RENEW") && strcmp(why,"REBIND")
        && strcmp(why,"REBOOT")) return 0;
    char config[128];
    int len=parse_list(getenv("new_domain_name_servers"),config,sizeof config);
    if (len<0) {
        unlink(CONFIG);
        return 1;
    }
    // Publish complete renewals atomically on the private RAM filesystem.
    char temporary[]=CONFIG ".XXXXXX";
    int fd=mkstemp(temporary);
    if (fd<0) return 1;
    int ok=write(fd,config,(size_t)len)==len;
    if (close(fd) || !ok || rename(temporary,CONFIG)) {
        unlink(temporary);
        return 1;
    }
    return 0;
}
