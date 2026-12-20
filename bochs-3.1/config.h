// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026, jianglijia
//
// Platform config dispatcher.
//
// The Windows build uses the checked-in config-win.h.  Linux and other
// autotools builds generate config-linux.h from config.h.in in the build
// directory.  Keeping the platform configs separate prevents the Windows
// file from shadowing the configure-generated header in out-of-tree builds.
//

#ifndef _BX_PLATFORM_CONFIG_H_
#define _BX_PLATFORM_CONFIG_H_

#if defined(_WIN32) || defined(WIN32) || defined(__CYGWIN__)
#include "config-win.h"
#else
#include "config-linux.h"
#endif

#endif  // _BX_PLATFORM_CONFIG_H_
