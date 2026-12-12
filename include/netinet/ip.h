// libounce has netinet/in.h but no netinet/ip.h; ReXGlue only needs the IP option names.
#pragma once
#include <netinet/in.h>
#ifndef IPTOS_LOWDELAY
#define IPTOS_LOWDELAY 0x10
#endif
