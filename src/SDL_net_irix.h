/*
  SDL_net: A simple networking library for use with SDL
  Copyright (C) 1997-2026 Sam Lantinga <slouken@libsdl.org>

  This software is provided 'as-is', without any express or implied
  warranty.  In no event will the authors be held liable for any damages
  arising from the use of this software.

  Permission is granted to anyone to use this software for any purpose,
  including commercial applications, and to alter it and redistribute it
  freely, subject to the following restrictions:

  1. The origin of this software must not be misrepresented; you must not
     claim that you wrote the original software. If you use this software
     in a product, an acknowledgment in the product documentation would be
     appreciated but is not required.
  2. Altered source versions must be plainly marked as such, and must not be
     misrepresented as being the original software.
  3. This notice may not be removed or altered from any source distribution.
*/

/* What IRIX 6.5 does differently. Included by SDL_net.c only. */

#include <sys/ioctl.h>
#include <net/soioctl.h>

/* getaddrinfo() returns IPv6 addresses ("localhost" is ::1) even when the kernel
   has no IPv6, and then socket() fails. AF_UNSPEC with IPv6, AF_INET without. */
static int irix_address_family = AF_INET;

static void FindIrixAddressFamily(void)
{
    const int sock = socket(AF_INET6, SOCK_DGRAM, 0);
    if (sock < 0) {
        irix_address_family = AF_INET;
    } else {
        irix_address_family = AF_UNSPEC;
        close(sock);
    }
}

/* getifaddrs(), which IRIX does not have: the IPv4 addresses of the interfaces
   that are up. */

struct ifaddrs
{
    struct ifaddrs *ifa_next;
    char *ifa_name;
    unsigned int ifa_flags;
    struct sockaddr *ifa_addr;
    struct sockaddr *ifa_broadaddr;

    // what the pointers above point to
    char name[IFNAMSIZ + 1];
    struct sockaddr addr;
    struct sockaddr broadaddr;
};

static void freeifaddrs(struct ifaddrs *list)
{
    while (list) {
        struct ifaddrs *next = list->ifa_next;
        SDL_free(list);
        list = next;
    }
}

static int getifaddrs(struct ifaddrs **list)
{
    struct ifaddrs *first = NULL, **last = &first;
    struct ifreq *reqs = NULL;
    struct ifconf conf;
    int numreqs = 16;
    int rc = -1;

    *list = NULL;

    const int sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock < 0) {
        return -1;
    }

    // The kernel cuts the list off at the end of the buffer and does not say so.
    while (true) {
        struct ifreq *ptr = (struct ifreq *) SDL_realloc(reqs, numreqs * sizeof (*reqs));
        if (!ptr) {
            goto done;
        }
        reqs = ptr;
        SDL_zero(conf);
        conf.ifc_len = numreqs * sizeof (*reqs);
        conf.ifc_req = reqs;
        if (ioctl(sock, SIOCGIFCONF, &conf) == -1) {
            goto done;
        } else if (conf.ifc_len < (int) (numreqs * sizeof (*reqs))) {
            break;
        }
        numreqs *= 2;
    }

    numreqs = conf.ifc_len / sizeof (*reqs);
    for (int i = 0; i < numreqs; i++) {
        struct ifreq req;

        if (reqs[i].ifr_addr.sa_family != AF_INET) {
            continue;
        }

        SDL_zero(req);
        SDL_memcpy(req.ifr_name, reqs[i].ifr_name, sizeof (req.ifr_name));
        if ((ioctl(sock, SIOCGIFFLAGS, &req) == -1) || !(req.ifr_flags & IFF_UP)) {
            continue;
        }

        struct ifaddrs *item = (struct ifaddrs *) SDL_calloc(1, sizeof (*item));
        if (!item) {
            goto done;
        }
        *last = item;
        last = &item->ifa_next;

        SDL_memcpy(item->name, reqs[i].ifr_name, IFNAMSIZ);  // calloc() has put the terminator there
        item->ifa_name = item->name;
        item->ifa_flags = (unsigned int) req.ifr_flags;
        item->addr = reqs[i].ifr_addr;
        item->ifa_addr = &item->addr;
        if (item->ifa_flags & IFF_BROADCAST) {
            if (ioctl(sock, SIOCGIFBRDADDR, &req) == -1) {
                item->ifa_flags &= ~IFF_BROADCAST;
            } else {
                item->broadaddr = req.ifr_broadaddr;
                item->ifa_broadaddr = &item->broadaddr;
            }
        }
    }

    *list = first;
    first = NULL;
    rc = 0;

done:
    freeifaddrs(first);
    SDL_free(reqs);
    close(sock);
    return rc;
}
