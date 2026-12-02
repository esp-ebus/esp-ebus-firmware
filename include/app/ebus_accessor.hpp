// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#if defined(EBUS_INTERNAL)

#if EBUS_SIMULATION
#include <esp_timer.h>
#endif

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <ebus.hpp>

ebus::EbusConfig& getEbusConfig();
ebus::Controller& getEbusController();

void configureEbus(const ebus::EbusConfig& cfg);

void startEbus();
void stopEbus();

#if EBUS_SIMULATION
esp_timer_handle_t simTimerHandle();
void startEbusSimulation();
#endif

#endif