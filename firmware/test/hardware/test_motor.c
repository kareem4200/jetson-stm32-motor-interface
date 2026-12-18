
#include <stdbool.h>
#include <stdint.h>

#include "stm32f401xc.h"
#include "clock.h"
#include "motor.h"
#include "utils.h"

/* =========================================================
 * TEST CONFIGURATION
 * =========================================================
 *
 * Stage 1: PWM configuration, motor power OFF
 * Stage 2: PWM duty registers, motor power OFF
 * Stage 3: Individual motors, motor power ON
 * Stage 4: Four-motor integration, motor power ON
 *
 * Stage 3 motor selection:
 *   0 = front left
 *   1 = front right
 *   2 = rear left
 *   3 = rear right
 *   4 = all four, one after another
 */

#define TEST_STAGE          4
#define TEST_MOTOR_SELECTION 4

#define TEST_DURATION_MS    1500U
#define TEST_SETTLE_MS       500U
#define TEST_FULL_DUTY_MS    500U
#define TEST_PWM_HZ        10000U

#if TEST_STAGE < 1 || TEST_STAGE > 4
#error "TEST_STAGE must be 1, 2, 3 or 4"
#endif

#if TEST_MOTOR_SELECTION > 4
#error "Invalid TEST_MOTOR_SELECTION"
#endif

#define TEST_MAX_RECORDS 96U

/* =========================================================
 * DEBUGGER-VISIBLE RESULTS
 * ========================================================= */

typedef struct {
    uint32_t step;
    uint32_t motor_index;

    int8_t fl;
    int8_t fr;
    int8_t rl;
    int8_t rr;

    uint32_t ccr_fl;
    uint32_t ccr_fr;
    uint32_t ccr_rl;
    uint32_t ccr_rr;
} test_record_t;

typedef struct {
    uint32_t psc;
    uint32_t arr;
    uint32_t cr1;
    uint32_t ccer;
    uint32_t ccmr1;
    uint32_t ccmr2;
    uint32_t bdtr;
    uint32_t calculated_pwm_hz;
} test_timer_t;

volatile test_record_t test_records[TEST_MAX_RECORDS];
volatile uint32_t test_record_count = 0U;

volatile test_timer_t test_tim1;
volatile test_timer_t test_tim2;
volatile test_timer_t test_tim3;

volatile uint32_t test_phase = 0U;
volatile uint32_t test_step = 0U;
volatile uint32_t test_motor_index = 0U;

volatile uint32_t test_complete = 0U;
volatile uint32_t test_api_passed = 0U;
volatile uint32_t test_config_passed = 0U;
volatile uint32_t test_failed_step = 0U;
volatile int32_t test_error_code = 0;

static bool test_motors_initialized = false;

/* =========================================================
 * GENERAL HELPERS
 * ========================================================= */

static void test_delay_ms(uint32_t ms)
{
    for (uint32_t i = 0U; i < ms; i++) {
        delay_us(1000U);
    }
}

static void test_fail(int32_t error)
{
    test_failed_step = test_step;
    test_error_code = error;
    test_complete = 1U;
    test_api_passed = 0U;

    if (test_motors_initialized) {
        motors_stop_all();
    }

    while (1) {
        __NOP();
    }
}

static uint32_t test_pwm_frequency(uint32_t timer_hz,
                                   TIM_TypeDef *timer)
{
    uint64_t divider =
        ((uint64_t)timer->PSC + 1U) *
        ((uint64_t)timer->ARR + 1U);

    if (divider == 0U) {
        return 0U;
    }

    return (uint32_t)(timer_hz / divider);
}

static void test_capture_timer(volatile test_timer_t *result,
                               TIM_TypeDef *timer,
                               uint32_t timer_hz)
{
    result->psc = timer->PSC;
    result->arr = timer->ARR;
    result->cr1 = timer->CR1;
    result->ccer = timer->CCER;
    result->ccmr1 = timer->CCMR1;
    result->ccmr2 = timer->CCMR2;
    result->bdtr = timer->BDTR;

    result->calculated_pwm_hz =
        test_pwm_frequency(timer_hz, timer);
}

static void test_capture_all_timers(void)
{
    uint32_t apb1 =
        clock_get_timerclk_hz(CLOCK_BUS_APB1);

    uint32_t apb2 =
        clock_get_timerclk_hz(CLOCK_BUS_APB2);

    test_capture_timer(&test_tim1, TIM1, apb2);
    test_capture_timer(&test_tim2, TIM2, apb1);
    test_capture_timer(&test_tim3, TIM3, apb1);
}

static void test_log(uint32_t step,
                     uint32_t motor_index,
                     int8_t fl,
                     int8_t fr,
                     int8_t rl,
                     int8_t rr)
{
    test_step = step;
    test_motor_index = motor_index;

    if (test_record_count >= TEST_MAX_RECORDS) {
        test_fail(-2);
    }

    uint32_t i = test_record_count;

    test_records[i].step = step;
    test_records[i].motor_index = motor_index;

    test_records[i].fl = fl;
    test_records[i].fr = fr;
    test_records[i].rl = rl;
    test_records[i].rr = rr;

    test_records[i].ccr_fl = TIM3->CCR1;
    test_records[i].ccr_fr = TIM2->CCR2;
    test_records[i].ccr_rl = TIM1->CCR1;
    test_records[i].ccr_rr = TIM1->CCR3;

    test_record_count++;
}

/* =========================================================
 * MOTOR COMMAND HELPERS
 * ========================================================= */

/*
 * Assign one command to the selected motor.
 * All other commands are set to zero.
 */
static void test_apply_one(uint32_t motor_index,
                           int8_t duty,
                           uint32_t step,
                           uint32_t duration_ms)
{
    int8_t fl = 0;
    int8_t fr = 0;
    int8_t rl = 0;
    int8_t rr = 0;

    motor_status_t status;

    switch (motor_index) {
        case 0U: fl = duty; break;
        case 1U: fr = duty; break;
        case 2U: rl = duty; break;
        case 3U: rr = duty; break;
        default: test_fail(-3);
    }

    test_step = step;
    test_motor_index = motor_index;

    status = motor_set_duty_cycle(MOTOR_FRONT_LEFT, fl);
    if (status != MOTOR_STATUS_OK) {
        test_fail((int32_t)status);
    }

    status = motor_set_duty_cycle(MOTOR_FRONT_RIGHT, fr);
    if (status != MOTOR_STATUS_OK) {
        test_fail((int32_t)status);
    }

    status = motor_set_duty_cycle(MOTOR_REAR_LEFT, rl);
    if (status != MOTOR_STATUS_OK) {
        test_fail((int32_t)status);
    }

    status = motor_set_duty_cycle(MOTOR_REAR_RIGHT, rr);
    if (status != MOTOR_STATUS_OK) {
        test_fail((int32_t)status);
    }

    status = motor_all_update();
    if (status != MOTOR_STATUS_OK) {
        test_fail((int32_t)status);
    }

    test_log(step, motor_index, fl, fr, rl, rr);
    test_delay_ms(duration_ms);
}

static void test_apply_four(int8_t fl,
                            int8_t fr,
                            int8_t rl,
                            int8_t rr,
                            uint32_t step,
                            uint32_t duration_ms)
{
    motor_status_t status;

    test_step = step;

    status = motor_set_duty_cycle(MOTOR_FRONT_LEFT, fl);
    if (status != MOTOR_STATUS_OK) {
        test_fail((int32_t)status);
    }

    status = motor_set_duty_cycle(MOTOR_FRONT_RIGHT, fr);
    if (status != MOTOR_STATUS_OK) {
        test_fail((int32_t)status);
    }

    status = motor_set_duty_cycle(MOTOR_REAR_LEFT, rl);
    if (status != MOTOR_STATUS_OK) {
        test_fail((int32_t)status);
    }

    status = motor_set_duty_cycle(MOTOR_REAR_RIGHT, rr);
    if (status != MOTOR_STATUS_OK) {
        test_fail((int32_t)status);
    }

    status = motor_all_update();
    if (status != MOTOR_STATUS_OK) {
        test_fail((int32_t)status);
    }

    test_log(step, 4U, fl, fr, rl, rr);
    test_delay_ms(duration_ms);
}

static void test_stop_one(uint32_t motor_index,
                          uint32_t step)
{
    test_step = step;
    test_motor_index = motor_index;

    /*
     * Check motor_stop() signature against motor.h.
     * Here it is assumed to accept a motor identifier.
     */
    switch (motor_index) {
        case 0U: motor_stop(MOTOR_FRONT_LEFT); break;
        case 1U: motor_stop(MOTOR_FRONT_RIGHT); break;
        case 2U: motor_stop(MOTOR_REAR_LEFT); break;
        case 3U: motor_stop(MOTOR_REAR_RIGHT); break;
        default: test_fail(-3);
    }

    test_log(step, motor_index, 0, 0, 0, 0);
    test_delay_ms(TEST_DURATION_MS);
}

/* =========================================================
 * STAGE A: PWM CONFIGURATION (NO MOTOR POWER)
 * ========================================================= */

static void test_stage_a(void)
{
    test_phase = 1U;
    test_step = 1U;

    test_capture_all_timers();

    /*
     * Basic checks for intended 10 kHz timer setup.
     * Inspect CCMR registers separately for PWM mode.
     */
    bool frequencies_ok =
        (test_tim1.calculated_pwm_hz == TEST_PWM_HZ) &&
        (test_tim2.calculated_pwm_hz == TEST_PWM_HZ) &&
        (test_tim3.calculated_pwm_hz == TEST_PWM_HZ);

    bool counters_enabled =
        ((TIM1->CR1 & TIM_CR1_CEN) != 0U) &&
        ((TIM2->CR1 & TIM_CR1_CEN) != 0U) &&
        ((TIM3->CR1 & TIM_CR1_CEN) != 0U);

    bool channels_enabled =
        ((TIM1->CCER & TIM_CCER_CC1E) != 0U) &&
        ((TIM1->CCER & TIM_CCER_CC3E) != 0U) &&
        ((TIM2->CCER & TIM_CCER_CC2E) != 0U) &&
        ((TIM3->CCER & TIM_CCER_CC1E) != 0U);

    bool tim1_output_enabled =
        (TIM1->BDTR & TIM_BDTR_MOE) != 0U;

    test_config_passed =
        frequencies_ok &&
        counters_enabled &&
        channels_enabled &&
        tim1_output_enabled;

    test_log(1U, 4U, 0, 0, 0, 0);
}

/* =========================================================
 * STAGE B: PWM DUTY COMMANDS (NO MOTOR POWER)
 * ========================================================= */

static void test_stage_b(void)
{
    test_phase = 2U;

    /*
     * Test all four compare registers together.
     * Results are stored in test_records[].
     */
    test_apply_four(0, 0, 0, 0, 201U, 50U);
    test_apply_four(25, 25, 25, 25, 202U, 50U);
    test_apply_four(50, 50, 50, 50, 203U, 50U);
    test_apply_four(75, 75, 75, 75, 204U, 50U);
    test_apply_four(100, 100, 100, 100, 205U, 50U);

    /* Confirm duty can decrease and return to zero */
    test_apply_four(25, 25, 25, 25, 206U, 50U);
    test_apply_four(0, 0, 0, 0, 207U, 50U);
}

/* =========================================================
 * STAGE C: INDIVIDUAL MOTOR TESTS (POWERED)
 * ========================================================= */

static void test_stage_c_motor(uint32_t motor_index)
{
    test_phase = 3U;

    motors_stop_all();
    test_delay_ms(TEST_SETTLE_MS);

    /* Each motor receives the same 19-step sequence. */
    test_apply_one(motor_index,   0, 301U, TEST_DURATION_MS);
    test_apply_one(motor_index,  25, 302U, TEST_DURATION_MS);
    test_apply_one(motor_index,  50, 303U, TEST_DURATION_MS);
    test_apply_one(motor_index,  75, 304U, TEST_DURATION_MS);
    test_apply_one(motor_index, 100, 305U, TEST_FULL_DUTY_MS);

    test_apply_one(motor_index,  75, 306U, TEST_DURATION_MS);
    test_apply_one(motor_index,   0, 307U, TEST_DURATION_MS);

    /* Explicit transitions */
    test_apply_one(motor_index,  75, 308U, TEST_DURATION_MS);
    test_apply_one(motor_index,   0, 309U, TEST_DURATION_MS);
    test_apply_one(motor_index,  75, 310U, TEST_DURATION_MS);
    test_apply_one(motor_index,  100, 311U, TEST_DURATION_MS);
    test_apply_one(motor_index,  0, 312U, TEST_DURATION_MS);

    /* Direct reversals */
    test_apply_one(motor_index,  80, 313U, TEST_DURATION_MS);
    test_apply_one(motor_index, -80, 314U, TEST_DURATION_MS);
    test_apply_one(motor_index,  80, 315U, TEST_DURATION_MS);

    /* Reverse duty and zero */
    test_apply_one(motor_index, -80, 316U, TEST_DURATION_MS);
    test_apply_one(motor_index,   0, 317U, TEST_DURATION_MS);

    /* Explicit individual stop */
    test_apply_one(motor_index,  100, 318U, TEST_DURATION_MS);
    test_stop_one(motor_index, 319U);

    motors_stop_all();
    test_delay_ms(TEST_SETTLE_MS);
}

static void test_stage_c(void)
{
    if (TEST_MOTOR_SELECTION == 4) {
        for (uint32_t i = 0U; i < 4U; i++) {
            test_stage_c_motor(i);
        }
    } else {
        test_stage_c_motor(TEST_MOTOR_SELECTION);
    }
}

/* =========================================================
 * STAGE D: FOUR-MOTOR INTEGRATION (POWERED)
 * ========================================================= */

static void test_stage_d(void)
{
    test_phase = 4U;

    motors_stop_all();
    test_delay_ms(TEST_SETTLE_MS);

    /* All forward */
    test_apply_four(80, 80, 80, 80,
                    401U, TEST_DURATION_MS);

    /* All reverse */
    test_apply_four(-80, -80, -80, -80,
                    402U, TEST_DURATION_MS);

    /* Stop */
    test_apply_four(80, 80, 80, 80,
                    403U, TEST_SETTLE_MS);

    /* Left motors only */
    test_apply_four(80, 0, 80, 0,
                    404U, TEST_DURATION_MS);

    test_apply_four(0, 0, 0, 0,
                    405U, TEST_SETTLE_MS);

    /* Right motors only */
    test_apply_four(0, 80, 0, 80,
                    406U, TEST_DURATION_MS);

    test_apply_four(0, 0, 0, 0,
                    407U, TEST_SETTLE_MS);

    /* Mixed duty values */
    test_apply_four(80, 70, 90, 100,
                    408U, TEST_FULL_DUTY_MS);

    /* Individual motor selectivity */
    test_apply_four(80, 0, 0, 0,
                    409U, TEST_DURATION_MS);

    test_apply_four(0, 80, 0, 0,
                    410U, TEST_DURATION_MS);

    test_apply_four(0, 0, 80, 0,
                    411U, TEST_DURATION_MS);

    test_apply_four(0, 0, 0, 80,
                    412U, TEST_DURATION_MS);

    /* Stop all */
    test_step = 413U;
    motors_stop_all();
    test_log(413U, 4U, 0, 0, 0, 0);
}

/* =========================================================
 * MAIN
 * ========================================================= */

int main(void)
{
    if (clock_init(PLL_CLOCK, HSI_CLOCK) != CLOCK_OK) {
        test_fail(-10);
    }

    delay_init();

    if (motors_init() != MOTOR_STATUS_OK) {
        test_fail(-11);
    }

    test_motors_initialized = true;
    motors_stop_all();

#if TEST_STAGE == 1
    test_stage_a();

#elif TEST_STAGE == 2
    test_stage_b();

#elif TEST_STAGE == 3
    test_stage_c();

#elif TEST_STAGE == 4
    test_stage_d();
#endif

    motors_stop_all();

    /*
     * Stage A also checks configuration.
     * Other stages report API completion only.
     */
#if TEST_STAGE == 1
    test_api_passed = test_config_passed;
#else
    test_api_passed = 1U;
#endif

    test_complete = 1U;

    while (1) {
        __NOP();
    }
}
