#ifndef CH32V203_RAINBOW_PWM_PA3_H
#define CH32V203_RAINBOW_PWM_PA3_H

#include <stdint.h>

void pwm_pa3_init(void);

/* duty is 0..1000 (0 = always low, 500 = 50%, 1000 = always high) */
void pwm_pa3_set_duty(uint16_t duty);

#endif
