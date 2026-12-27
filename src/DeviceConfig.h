#pragma once
#ifdef DLINK_BUILD_CHECK
#include "sample.secrets.h"
#else
#include "secrets.h"
static_assert(sizeof(WIFI_SSID) > 1 && sizeof(API_HOST) > 1 &&
              sizeof(KEY_CLIENT) > 1 && sizeof(KEY_RECIPIENT) > 1,
              "Configure src/secrets.h before building a device image");
#endif
