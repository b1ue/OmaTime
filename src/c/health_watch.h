#pragma once
#include <pebble.h>
#include "render.h"
void health_read(HealthStats *out, time_t now);
void health_forget(HealthStats *out);

void complication_health_read(ComplicationHealth *out, uint8_t mask, time_t now);
void complication_health_forget(ComplicationHealth *out);
