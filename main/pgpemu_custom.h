#ifndef __PGPEMU_CUSTOM_H__
#define __PGPEMU_CUSTOM_H__

#include <stdint.h>

/*
 * Optional custom splash screen override when CONFIG_PGPEMU_CUSTOM is enabled.
 * Define PGPEMU_SPLASH and PGPEMU_SPLASH_LEN here if you provide a custom image.
 */
extern uint8_t pgpemu_jpg[];
extern unsigned int pgpemu_jpg_len;

#ifndef PGPEMU_SPLASH
#define PGPEMU_SPLASH     pgpemu_jpg
#define PGPEMU_SPLASH_LEN pgpemu_jpg_len
#endif

#endif /* __PGPEMU_CUSTOM_H__ */
