#ifndef __PGP_BATTERY_H__
#define __PGP_BATTERY_H__

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void pgp_battery_init(void);
float pgp_battery_read_voltage(void);
uint8_t pgp_battery_voltage_to_percent(float voltage);

#ifdef __cplusplus
}
#endif

#endif /* __PGP_BATTERY_H__ */
