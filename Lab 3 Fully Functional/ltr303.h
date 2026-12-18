#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <sys/ioctl.h>
#include <i2c/smbus.h>  
#include <stdint.h>

#ifndef LTR303_H
#define LTR303_H


int32_t init(int adapter_nr);

int32_t set_active(void);

int32_t has_new_data(void);

uint16_t sample_data_ch1(void);
uint16_t sample_data_ch0(void);

int32_t set_als_gain(int gain);
int als_gain_read(void);

int32_t data_valid(void);

float luxConv(uint16_t ch0, uint16_t ch1);

#endif
