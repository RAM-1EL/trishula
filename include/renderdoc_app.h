// RenderDoc's header knows Windows, Linux, Apple and Android only; on the Switch it is
// included for its types (nothing loads RenderDoc). Its calling convention is the Linux one.
#pragma once
#ifndef __linux__
#define __linux__ 1
#define AW360_UNDEF_LINUX
#endif
#include_next <renderdoc_app.h>
#ifdef AW360_UNDEF_LINUX
#undef __linux__
#undef AW360_UNDEF_LINUX
#endif
