#ifndef DEVICES_MOTOR_H_
#define DEVICES_MOTOR_H_

#include <stdint.h>

#include "board.h"

typedef enum {
    MOTOR_STATUS_ERROR,
    MOTOR_STATUS_OK
} motor_status_t;


motor_status_t motors_init(void);
motor_status_t motor_set_duty_cycle(motor_id_t motor_id, int8_t duty);
motor_status_t motor_all_update(void);
motor_status_t motor_stop(motor_id_t motor_id);
void motors_stop_all(void);

#endif // DEVICES_MOTOR_H_