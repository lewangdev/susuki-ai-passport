#pragma once
#include "su_internal.h"
bool host_open(const char *pack);
void host_tilt(uint32_t ms, int x, int y);       // holds the device leaned by -100..100, through the real sensor path
int host_window(int scene, uint32_t seed);      // window_mac.m
extern const char *host_saves;                  // folder for saves; NULL keeps them in memory
