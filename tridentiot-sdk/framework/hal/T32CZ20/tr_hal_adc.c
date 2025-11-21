/// ****************************************************************************
/// @file tr_hal_adc.c
///
/// @brief This contains the code for the Trident HAL ADC for T32CZ20
///
///
/// SPDX-License-Identifier: LicenseRef-TridentMSLA
/// SPDX-FileCopyrightText: 2025 Trident IoT, LLC <https://www.tridentiot.com>
/// ***************************************************************************

#include "tr_hal_adc.h"

// RAM for use with ADC for DMA
// 2 byte chunks, N of them
#define DMA_NUM_SAMPLES 2
static uint16_t g_adc_dma_memory[DMA_NUM_SAMPLES];

static tr_hal_adc_event_callback_t g_adc_event_handler = NULL;

// for doing adc-reading-to-millivolt conversion
bool     adc_millivolt_conversion_enabled = false;
uint32_t ADC_READING_LOW_VALUE;
uint32_t ADC_READING_HIGH_VALUE;
uint32_t MILLIVOLT_LOW;
uint32_t MILLIVOLT_HIGH;


/// ****************************************************************************
/// check_adc_settings_valid
/// helper for tr_hal_adc_init
/// ****************************************************************************
static tr_hal_status_t check_adc_settings_valid(tr_hal_adc_settings_t* adc_settings)
{
    // settings can't be NULL
    if (adc_settings == NULL)
    {
        return TR_HAL_ERROR_NULL_PARAMS;
    }

    // check pin in use
    uint32_t pin_num = adc_settings->adc_pin_p.pin;

    // pin P needs to be set
    if ( (pin_num != 21)
        && (pin_num != 22)
        && (pin_num != 23)
        && (pin_num != 28)
        && (pin_num != 29)
        && (pin_num != 30)
        && (pin_num != 31)
       )
    {
        return TR_HAL_ADC_INVALID_P_PIN;
    }

    pin_num = adc_settings->adc_pin_n.pin;
    // pin N needs to be set or set to invalid
    if ( (pin_num != TR_HAL_PIN_NOT_SET)
        && (pin_num != 21)
        && (pin_num != 22)
        && (pin_num != 23)
        && (pin_num != 28)
        && (pin_num != 29)
        && (pin_num != 30)
        && (pin_num != 31)
       )
    {
        return TR_HAL_ADC_INVALID_N_PIN;
    }

    // check gain value
    if (adc_settings->vga_gain_in_dB > ADC_CONFIG_REG_MAX_GAIN_SETTING)
    {
        return TR_HAL_ADC_GAIN_TOO_HIGH;
    }

    // check P pull mode
    if (adc_settings->pin_p_pull_mode > TR_HAL_ADC_PULL_NOT_USED)
    {
        return TR_HAL_ADC_INVALID_P_PULL_MODE;
    }

    // check N pull mode
    if (adc_settings->pin_n_pull_mode > TR_HAL_ADC_PULL_NOT_USED)
    {
        return TR_HAL_ADC_INVALID_N_PULL_MODE;
    }

    // check aquisition time
    if (adc_settings->aquisition_time > TR_HAL_ADC_TIME_16)
    {
        return TR_HAL_ADC_INVALID_AQUISITION_TIME;
    }

    // check end delay time
    if (adc_settings->end_delay_time > TR_HAL_ADC_TIME_16)
    {
        return TR_HAL_ADC_INVALID_END_TIME;
    }

    // check clock to use
    if (adc_settings->clock_to_use > TR_HAL_ADC_USE_SLOW_CLOCK)
    {
        return TR_HAL_ADC_INVALID_CLOCK_TO_USE;
    }

    // check clock divisor
    if ( (adc_settings->clock_divider > TR_HAL_ADC_MAX_CLOCK_DIVISOR)
        || (adc_settings->clock_divider < TR_HAL_ADC_MIN_CLOCK_DIVISOR))
    {
        return TR_HAL_ADC_INVALID_CLOCK_DIVISOR;
    }

    // check oversample
    tr_hal_adc_oversample_t oversample = adc_settings->oversample;
    if ( (oversample != TR_HAL_ADC_REG_SAMPLE_NO_OVERSAMPLE)
        && (oversample != TR_HAL_ADC_REG_SAMPLE_OVERSAMPLE_2)
        && (oversample != TR_HAL_ADC_REG_SAMPLE_OVERSAMPLE_4)
        && (oversample != TR_HAL_ADC_REG_SAMPLE_OVERSAMPLE_8)
        && (oversample != TR_HAL_ADC_REG_SAMPLE_OVERSAMPLE_16)
        && (oversample != TR_HAL_ADC_REG_SAMPLE_OVERSAMPLE_32)
        && (oversample != TR_HAL_ADC_REG_SAMPLE_OVERSAMPLE_64)
        && (oversample != TR_HAL_ADC_REG_SAMPLE_OVERSAMPLE_128)
        && (oversample != TR_HAL_ADC_REG_SAMPLE_OVERSAMPLE_256)
       )
    {
        return TR_HAL_ADC_INVALID_OVERSAMPLE;
    }

    // check threshholds
    if (adc_settings->threshhold_low > 0x3FFF)
    {
        return TR_HAL_ADC_INVALID_LOW_THRESHHOLD;
    }
    if (adc_settings->threshhold_high > 0x3FFF)
    {
        return TR_HAL_ADC_INVALID_HIGH_THRESHHOLD;
    }

    // everything is ok
    return TR_HAL_SUCCESS;
}


/// ****************************************************************************
/// analog_init
///
/// this code is taken from the chip sample code
/// ****************************************************************************
static void tr_hal_adc_analog_init(void)
{
    ADC_REGISTERS->analog_settings0.bit.AUX_ADC_DEBUG = 0;
    ADC_REGISTERS->analog_settings0.bit.AUX_ADC_MODE = 0;
    ADC_REGISTERS->analog_settings0.bit.AUX_ADC_OUTPUTSTB = 0;
    ADC_REGISTERS->analog_settings0.bit.AUX_ADC_OSPN = 0;
    ADC_REGISTERS->analog_settings0.bit.AUX_ADC_CLK_SEL = 0;
    ADC_REGISTERS->analog_settings0.bit.AUX_ADC_MCAP = 3;
    ADC_REGISTERS->analog_settings0.bit.AUX_ADC_MDLY = 2;
    ADC_REGISTERS->analog_settings0.bit.AUX_ADC_SEL_DUTY = 2;
    ADC_REGISTERS->analog_settings0.bit.AUX_ADC_OS = 0;
    ADC_REGISTERS->analog_settings0.bit.AUX_ADC_BR = 15;
    ADC_REGISTERS->analog_settings0.bit.AUX_ADC_PW = 0;
    ADC_REGISTERS->analog_settings0.bit.AUX_ADC_STB_BIT = 0;
    ADC_REGISTERS->analog_settings0.bit.AUX_PW = 2;

    ADC_REGISTERS->analog_settings1.bit.AUX_VGA_CMSEL = 0;
    ADC_REGISTERS->analog_settings1.bit.AUX_VGA_COMP = 1;
    ADC_REGISTERS->analog_settings1.bit.AUX_VGA_SIN = 0;
    ADC_REGISTERS->analog_settings1.bit.AUX_VGA_LOUT = 0;
    ADC_REGISTERS->analog_settings1.bit.AUX_VGA_SW_VDD = 0;
    ADC_REGISTERS->analog_settings1.bit.AUX_VGA_VLDO = 2;
    ADC_REGISTERS->analog_settings1.bit.AUX_VGA_ACM = 15;
    ADC_REGISTERS->analog_settings1.bit.AUX_VGA_PW = 31;
    ADC_REGISTERS->analog_settings1.bit.AUX_DC_ADJ = 3;
    ADC_REGISTERS->analog_settings1.bit.AUX_TEST_MODE = 0;
    ADC_REGISTERS->analog_settings1.bit.CFG_EN_CLKAUX = 1;
    ADC_REGISTERS->analog_settings1.bit.AUX_VGA_TEST_AIO_EN = 0;
}

/// ****************************************************************************
/// INTERNAL FUNCTION tr_hal_analog_pin_enable
///
/// on CM11: GPIO 24 to 31 have ADC ability:
/// we don't have GPIO 24 to 27, just 28 to 31
///    GPIO28 = AIO4
///    GPIO29 = AIO5
///    GPIO30 = AIO6
///    GPIO31 = AIO7
///    not used = ADC_CONFIG_REG_x_CHANNEL_NONE
///
/// ****************************************************************************
static uint32_t tr_hal_analog_pin_enable(tr_hal_gpio_pin_t pin_struct,
                                         bool              is_p_pin)
{
    uint32_t pin_num = pin_struct.pin;

    switch (pin_num)
    {
        // pin 21 = AIO 0
        case 21:
        {
            SYS_CTRL_CHIP_REGISTERS->aio_control |= 0x01;
            if (is_p_pin)
            {
                return ADC_CONFIG_REG_P_CHANNEL_AIN_0;
            }
            else
            {
                return ADC_CONFIG_REG_N_CHANNEL_AIN_0;
            }
        }

        // pin 22 = AIO 1
        case 22:
        {
            SYS_CTRL_CHIP_REGISTERS->aio_control |= 0x02;
            if (is_p_pin)
            {
                return ADC_CONFIG_REG_P_CHANNEL_AIN_1;
            }
            else
            {
                return ADC_CONFIG_REG_N_CHANNEL_AIN_1;
            }
        }

        // pin 23 = AIO 2
        case 23:
        {
            SYS_CTRL_CHIP_REGISTERS->aio_control |= 0x04;
            if (is_p_pin)
            {
                return ADC_CONFIG_REG_P_CHANNEL_AIN_2;
            }
            else
            {
                return ADC_CONFIG_REG_N_CHANNEL_AIN_2;
            }
        }

        // pin 28 = AIO 4
        case 28:
        {
            SYS_CTRL_CHIP_REGISTERS->aio_control |= 0x10;
            if (is_p_pin)
            {
                return ADC_CONFIG_REG_P_CHANNEL_AIN_4;
            }
            else
            {
                return ADC_CONFIG_REG_N_CHANNEL_AIN_4;
            }
        }

        // pin 29 = AIO 5
        case 29:
        {
            SYS_CTRL_CHIP_REGISTERS->aio_control |= 0x20;
            if (is_p_pin)
            {
                return ADC_CONFIG_REG_P_CHANNEL_AIN_5;
            }
            else
            {
                return ADC_CONFIG_REG_N_CHANNEL_AIN_5;
            }
        }

        // pin 30 = AIO 6
        case 30:
        {
            SYS_CTRL_CHIP_REGISTERS->aio_control |= 0x40;
            if (is_p_pin)
            {
                return ADC_CONFIG_REG_P_CHANNEL_AIN_6;
            }
            else
            {
                return ADC_CONFIG_REG_N_CHANNEL_AIN_6;
            }
        }

        // pin 31 = AIO 7
        case 31:
        {
            SYS_CTRL_CHIP_REGISTERS->aio_control |= 0x80;
            if (is_p_pin)
            {
                return ADC_CONFIG_REG_P_CHANNEL_AIN_7;
            }
            else
            {
                return ADC_CONFIG_REG_N_CHANNEL_AIN_7;
            }
        }
    }

    if (is_p_pin)
    {
        return ADC_CONFIG_REG_P_CHANNEL_NONE;
    }
    // else
    return ADC_CONFIG_REG_N_CHANNEL_NONE;
}


// /// ****************************************************************************
// /// INTERNAL FUNCTION tr_hal_get_gain_reg_setting_from_value
// /// return the gain register setting based on the gain value
// /// ****************************************************************************
// uint32_t tr_hal_get_gain_reg_setting_from_value(uint32_t gain_value)
// {
    // // the VGA gain setting is 6 bits of an int32, bits 8 to 13
    // //
    // // upper 2 bits get multiplied by 6 dB
    // //     max value of 3 -> 3 x 6 = 18
    // //
    // // lower 4 bits get multiplied by 3 dB
    // //     max value of 15 -> 15 x 3 = 45
    // //
    // // so max value is 45 + 18 = 63
    // //
    // if (gain_value > ADC_CONFIG_REG_MAX_GAIN_SETTING)
    // {
        // // this should NOT happen because the gain setting is
        // // checked prior to calling this. In case something
        // // went terribly wrong, provide a default, which will
        // // be the max value, which is 0b111111 starting at bit 8
        // return 0x3F00;
    // }

    // // determine how many 6s are in the setting, max of 3
    // uint32_t num_sixes = gain_value / 6;
    // if (num_sixes > 3) { num_sixes = 3; }
    // gain_value = gain_value - (num_sixes * 6);

    // // we ignore any extra and so always round down if the user
    // // passes it a number that is not a multiple of 3
    // uint32_t num_threes = gain_value / 3;

    // uint32_t value = (num_sixes << 12) + (num_threes << 8);

    // return value;
// }

/// ****************************************************************************
/// INTERNAL FUNCTION tr_hal_get_pull_reg_setting_from_enum
/// return the pull mode for both pins based on the enum values
/// ****************************************************************************
static uint32_t tr_hal_get_pull_reg_setting_from_enum(tr_hal_adc_pull_mode_t pin_p_pull_mode,
                                                      tr_hal_adc_pull_mode_t pin_n_pull_mode)
{
    uint32_t result = 0;

    // handle pin P pull mode
    switch (pin_p_pull_mode)
    {
        case TR_HAL_ADC_PULL_LOW:      result |= ADC_CONFIG_REG_P_CHAN_PULL_LOW; break;
        case TR_HAL_ADC_PULL_HIGH:     result |= ADC_CONFIG_REG_P_CHAN_PULL_HIGH; break;
        case TR_HAL_ADC_PULL_TO_VCC:   result |= ADC_CONFIG_REG_P_CHAN_TO_VDD; break;
        case TR_HAL_ADC_PULL_TO_GND:   result |= ADC_CONFIG_REG_P_CHAN_TO_GND; break;
        case TR_HAL_ADC_PULL_NOT_USED: result |= ADC_CONFIG_REG_P_CHAN_PULL_NONE; break;
        default:                       result |= ADC_CONFIG_REG_P_CHAN_PULL_NONE;
    }

    // handle pin N pull mode
    switch (pin_n_pull_mode)
    {
        case TR_HAL_ADC_PULL_LOW:      result |= ADC_CONFIG_REG_N_CHAN_PULL_LOW; break;
        case TR_HAL_ADC_PULL_HIGH:     result |= ADC_CONFIG_REG_N_CHAN_PULL_HIGH; break;
        case TR_HAL_ADC_PULL_TO_VCC:   result |= ADC_CONFIG_REG_N_CHAN_TO_VDD; break;
        case TR_HAL_ADC_PULL_TO_GND:   result |= ADC_CONFIG_REG_N_CHAN_TO_GND; break;
        case TR_HAL_ADC_PULL_NOT_USED: result |= ADC_CONFIG_REG_N_CHAN_PULL_NONE; break;
        default:                       result |= ADC_CONFIG_REG_N_CHAN_PULL_NONE;
    }

    return result;
}

/// ****************************************************************************
/// INTERNAL FUNCTION tr_hal_get_aquisition_reg_setting_from_enum
/// return the aquisition time register setting based on the enum value
/// ****************************************************************************
static uint32_t tr_hal_get_aquisition_reg_setting_from_enum(tr_hal_time_t aqu_time_enum)
{
    switch (aqu_time_enum)
    {
        case TR_HAL_ADC_TIME_HALF: return ADC_CONFIG_REG_AQUISITION_TIME_0p3_uS;
        case TR_HAL_ADC_TIME_1:    return ADC_CONFIG_REG_AQUISITION_TIME_1_uS;
        case TR_HAL_ADC_TIME_2:    return ADC_CONFIG_REG_AQUISITION_TIME_2_uS;
        case TR_HAL_ADC_TIME_3:    return ADC_CONFIG_REG_AQUISITION_TIME_3_uS;
        case TR_HAL_ADC_TIME_4:    return ADC_CONFIG_REG_AQUISITION_TIME_4_uS;
        case TR_HAL_ADC_TIME_8:    return ADC_CONFIG_REG_AQUISITION_TIME_8_uS;
        case TR_HAL_ADC_TIME_12:   return ADC_CONFIG_REG_AQUISITION_TIME_12_uS;
        case TR_HAL_ADC_TIME_16:   return ADC_CONFIG_REG_AQUISITION_TIME_16_uS;
        default:                   return ADC_CONFIG_REG_AQUISITION_TIME_16_uS;
    }
    return ADC_CONFIG_REG_AQUISITION_TIME_16_uS;
}


/// ****************************************************************************
/// INTERNAL FUNCTION tr_hal_get_end_delay_reg_setting_from_enum
/// return the end delay time register setting based on the enum value
/// ****************************************************************************
static uint32_t tr_hal_get_end_delay_reg_setting_from_enum(tr_hal_time_t end_time_enum)
{
    switch (end_time_enum)
    {
        case TR_HAL_ADC_TIME_HALF: return ADC_CONFIG_REG_END_DELAY_TIME_0p3_uS;
        case TR_HAL_ADC_TIME_1:    return ADC_CONFIG_REG_END_DELAY_TIME_1_uS;
        case TR_HAL_ADC_TIME_2:    return ADC_CONFIG_REG_END_DELAY_TIME_2_uS;
        case TR_HAL_ADC_TIME_3:    return ADC_CONFIG_REG_END_DELAY_TIME_3_uS;
        case TR_HAL_ADC_TIME_4:    return ADC_CONFIG_REG_END_DELAY_TIME_4_uS;
        case TR_HAL_ADC_TIME_8:    return ADC_CONFIG_REG_END_DELAY_TIME_8_uS;
        case TR_HAL_ADC_TIME_12:   return ADC_CONFIG_REG_END_DELAY_TIME_12_uS;
        case TR_HAL_ADC_TIME_16:   return ADC_CONFIG_REG_END_DELAY_TIME_16_uS;
        default:                   return ADC_CONFIG_REG_END_DELAY_TIME_16_uS;
    }
    return ADC_CONFIG_REG_END_DELAY_TIME_16_uS;
}


/// ****************************************************************************
/// INTERNAL FUNCTION tr_hal_get_clock_to_use_reg_setting_from_enum
/// return the clock to use register setting based on the enum value
/// ****************************************************************************
static uint32_t tr_hal_get_clock_to_use_reg_setting_from_enum(tr_hal_adc_clock_t clock)
{
    switch (clock)
    {
        case TR_HAL_ADC_USE_SYSTEM_CLOCK: return ADC_REG_TIMER_USE_SYSTEM_CLOCK;
        case TR_HAL_ADC_USE_SLOW_CLOCK:   return ADC_REG_TIMER_USE_SLOW_CLOCK;
        default:                          return ADC_REG_TIMER_USE_SLOW_CLOCK;
    }
    return ADC_REG_TIMER_USE_SLOW_CLOCK;
}


/// ****************************************************************************
/// tr_hal_adc_init
/// ****************************************************************************
tr_hal_status_t tr_hal_adc_init(tr_hal_adc_settings_t* adc_settings)
{
    tr_hal_status_t status;

    status = check_adc_settings_valid(adc_settings);
    if (status != TR_HAL_SUCCESS)
    {
        return status;
    }

    // don't need this, maybe later if we want to calibrate
    //MpCalAdcInit();

    // start by disable and reset ADC
    ADC_REGISTERS->control_enable = ADC_REG_ENABLE_ADC_DISABLE;
    ADC_REGISTERS->control_reset = ADC_REG_RESET_ADC
                                    | ADC_REG_RESET_FIFO;

    // setup analog settings
    tr_hal_adc_analog_init();

    // set the pin desired to ANALOG mode and get the value
    // that should be passed to the ch_x_config
    uint32_t p_pin_setting = tr_hal_analog_pin_enable(adc_settings->adc_pin_p,
                                                      true);
    uint32_t n_pin_setting = tr_hal_analog_pin_enable(adc_settings->adc_pin_n,
                                                      false);

    // read values from settings struct for clock settings
    uint32_t clock_divider = ((adc_settings->clock_divider) - 1);
    clock_divider = clock_divider << ADC_REG_TIMER_CLOCK_DIV_SHIFT;
    uint32_t clock_to_use_register = tr_hal_get_clock_to_use_reg_setting_from_enum(adc_settings->clock_to_use);

    // clock settings for analog test - run by SW and not timer
    ADC_REGISTERS->clock_settings = ADC_REG_TIMER_RATE_DEPENDS_ON_SOFTWARE
                                  | clock_to_use_register
                                  | ADC_REG_TIMER_RISING_EDGE
                                  | clock_divider;

    // enable VGA, LDO, and free clock
    // these are needed for ADC to function
    ADC_REGISTERS->control_enable = ADC_REG_ENABLE_VGA_ENABLE
                                  | ADC_REG_ENABLE_LDO_ENABLE
                                  | ADC_REG_ENABLE_CLK_FREE;

    // need to enable MANUAL_MODE1 and MANUAL_MODE2 for 1-shot
    // without these enabled, it does not work
    ADC_REGISTERS->oversample_settings = ADC_REG_SAMPLE_ENABLE_MANUAL_MODE1
                                       | ADC_REG_SAMPLE_ENABLE_MANUAL_MODE2
                                       | adc_settings->oversample
                                       | adc_settings->resolution;

    // figure out the gain register setting from the gain value passed in
    //uint32_t gain_setting = tr_hal_get_gain_reg_setting_from_value(adc_settings->vga_gain_in_dB);
    // this setting works much better
    // the cfg_sadc_gain_chx bits are listed as TBD in the documentation
    // on CM11 the 4 nibble was x6 db and the 3rd nibble was x3 db
    // meaning 0x1000 and 0x0200 would be the same. however, 0x0200 works MUCH
    // better than 0x1000 so maybe the meaning is different on CZ20
    uint32_t gain_setting = 0x200;

    // One shot mode enables only one channel of SADC_PNSEL_CH0~CH9. Configure register SADC_SET0.[0]
    // sets the trigger source is from the control register. The MCU enables the controller
    // via SADC_CTL0 and triggers the mode controller via SADC_CTRL2 by single shot. It sends a start
    // request to the digital controller. Whenever the digital controller receives start request, it begins
    // sampling the SADC result according to the channel configurations.

    // we only support one-shot mode for now
    if (adc_settings->mode != TR_HAL_ADC_MODE_ONE_SHOT)
    {
        return TR_HAL_ADC_UNSUPPORTED_MODE;
    }

    // no pull on pin P
    tr_hal_gpio_pin_t aio_pin_p = { adc_settings->adc_pin_p.pin };
    tr_hal_gpio_set_pull_mode(aio_pin_p, TR_HAL_PULLOPT_PULL_NONE);

    // no pull on pin N
    if (adc_settings->adc_pin_n.pin != 255)
    {
        tr_hal_gpio_pin_t aio_pin_n = { adc_settings->adc_pin_n.pin };
        tr_hal_gpio_set_pull_mode(aio_pin_n, TR_HAL_PULLOPT_PULL_NONE);
    }

    uint32_t pull_mode_register = tr_hal_get_pull_reg_setting_from_enum(adc_settings->pin_p_pull_mode, adc_settings->pin_n_pull_mode);
    uint32_t aquisition_time_register = tr_hal_get_aquisition_reg_setting_from_enum(adc_settings->aquisition_time);
    uint32_t end_delay_time_register = tr_hal_get_end_delay_reg_setting_from_enum(adc_settings->end_delay_time);
    uint32_t burst_mode_register = ADC_BURST_REG_DISABLE_BURST;
    if (adc_settings->enable_burst_mode)
    {
        burst_mode_register = ADC_BURST_REG_ENABLE_BURST;
    }

    // setup one shot mode
    ADC_REGISTERS->ch_x_setting[0].ch_x_config = (p_pin_setting
                                                  | n_pin_setting
                                                  | gain_setting
                                                  | ADC_CONFIG_REG_SELECT_REF_IN
                                                  | pull_mode_register
                                                  | aquisition_time_register
                                                  | end_delay_time_register
                                                  );

    ADC_REGISTERS->ch_x_setting[0].ch_x_burst = burst_mode_register;
    ADC_REGISTERS->ch_x_setting[0].ch_x_threshholds = (adc_settings->threshhold_high << 16)
                                                       | adc_settings->threshhold_low;

    // setup DMA
    ADC_REGISTERS->dma_buffer_addr = (uint32_t) g_adc_dma_memory;
    uint16_t block_size = 2;
    uint16_t segment_size = 2;
    ADC_REGISTERS->dma_buffer_size = ( (block_size << 16) | segment_size);

    // enable/start DMA
    ADC_REGISTERS->enable_dma = ADC_ENDMA_REG_ENABLE_DMA;
    ADC_REGISTERS->reset_dma = ADC_ENDMA_REG_RESET_DMA;

    // enable ADC
    ADC_REGISTERS->control_enable |= ADC_REG_ENABLE_ADC_ENABLE;

    // reset ADC
    ADC_REGISTERS->control_reset = ADC_REG_RESET_ADC
                                    | ADC_REG_RESET_FIFO;

    // **********************************
    // handle interrupts
    // **********************************
    if (adc_settings->interrupt_enabled)
    {
        // if we enable interrupts then the event handler needs to be defined
        if (adc_settings->event_handler_fx == NULL)
        {
            return TR_ADC_ERROR_NEED_EVENT_HANDLER;
        }

        // interrupt priority needs to be valid
        status = tr_hal_check_interrupt_priority(adc_settings->interrupt_priority);
        if (status != TR_HAL_SUCCESS)
        {
            return status;
        }

        // set the event handler
        g_adc_event_handler = adc_settings->event_handler_fx;

        // set the interrupt priority
        NVIC_SetPriority(Sadc_IRQn, adc_settings->interrupt_priority);
        NVIC_EnableIRQ(Sadc_IRQn);

        // enable the specific interrupts
        // note that this register is opposite of most interrupt_enable registers:
        // 0 means enable and 1 means disable
        ADC_REGISTERS->interrupt_enable = (uint32_t)(~TR_HAL_ADC_INTERRUPT_BASE);
    }

    // are we enabling conversion of an ADC reading to mV?
    // if so, the values could be pulled from NV from cal values
    // or set constant if there isn't enough flux and put in settings
    adc_millivolt_conversion_enabled = false;
    if (adc_settings->enable_millivolt_conversion)
    {
        adc_millivolt_conversion_enabled = true;
        ADC_READING_LOW_VALUE =  adc_settings->min_expected_adc_reading;
        ADC_READING_HIGH_VALUE = adc_settings->max_expected_adc_reading;
        MILLIVOLT_LOW = adc_settings->min_millivolt_value;
        MILLIVOLT_HIGH = adc_settings->max_millivolt_value;
    }

    // if the caller set the start now flag then start the ADC
    if (adc_settings->start_now)
    {
        // software start ADC
        ADC_REGISTERS->control_start = ADC_REG_START_ADC;
    }

    return TR_HAL_SUCCESS;
}


/// ****************************************************************************
/// tr_hal_adc_uninit
/// ****************************************************************************
tr_hal_status_t tr_hal_adc_uninit(void)
{
    // turn off interrupts
    // no harm in doing this if they were on or off
    NVIC_ClearPendingIRQ(Sadc_IRQn);
    NVIC_DisableIRQ(Sadc_IRQn);
    ADC_REGISTERS->interrupt_enable = 0;

    // turn OFF ADC
    ADC_REGISTERS->control_enable = ADC_REG_ENABLE_ADC_DISABLE;

    // disable ALL the analog inputs
    SYS_CTRL_CHIP_REGISTERS->aio_control = 0;

    // clear global state
    g_adc_event_handler = NULL;

    return TR_HAL_SUCCESS;
}


/// ****************************************************************************
/// tr_hal_adc_start
/// ****************************************************************************
tr_hal_status_t tr_hal_adc_start(void)
{
    // software start ADC
    ADC_REGISTERS->control_start = ADC_REG_START_ADC;

    return TR_HAL_SUCCESS;
}


/// ***************************************************************************
/// convert_ADC_reading_to_voltage
/// ***************************************************************************
static uint32_t convert_ADC_reading_to_voltage(uint32_t adc_reading)
{
    // we expect a min of ADC_READING_LOW_VALUE
    if (adc_reading <= ADC_READING_LOW_VALUE)
    {
        return MILLIVOLT_LOW;
    }

    // we expect a max of ADC_READING_HIGH_VALUE
    if (adc_reading >= ADC_READING_HIGH_VALUE)
    {
        return MILLIVOLT_HIGH;
    }

    // at this point we are between ADC_READING_LOW_MV and ADC_READING_HIGH_MV
    adc_reading = adc_reading - ADC_READING_LOW_VALUE;

    // round to nearest 100
    adc_reading = (adc_reading / 100) * 100;

    // mV range
    uint32_t mv_range = MILLIVOLT_HIGH - MILLIVOLT_LOW;

    // adc reading range
    uint32_t adc_reading_range = ADC_READING_HIGH_VALUE - ADC_READING_LOW_VALUE;

    // what percent of range is the reading
    uint32_t percent = adc_reading / (adc_reading_range / 100);

    // multiply mV range by percent
    uint32_t result = (mv_range * percent) / 100;

    // we have mV
    return result;
}


/// ****************************************************************************
/// tr_hal_adc_read_voltage
/// ****************************************************************************
tr_hal_status_t tr_hal_adc_read_voltage(uint32_t* mV)
{
    // result location can't be NULL
    if (mV == NULL)
    {
        return TR_HAL_ERROR_NULL_PARAMS;
    }

    // if conversion is NOT enabled (meaning we don't have any info on how to
    // convert) then just return zero
    if (adc_millivolt_conversion_enabled == false)
    {
        (*mV) = 0;
        return TR_HAL_ADC_CONV_DISABLED;
    }

    // convert and return the value
    uint32_t raw_result = ADC_REGISTERS->result_oversample & TR_HAL_ADC_R0_RESULT_MASK;

    (*mV) = convert_ADC_reading_to_voltage(raw_result);
    return TR_HAL_SUCCESS;
}


/// ****************************************************************************
/// tr_hal_adc_read
/// ****************************************************************************
tr_hal_status_t tr_hal_adc_read(uint32_t* result)
{
    if (result == NULL)
    {
        return TR_HAL_ERROR_NULL_PARAMS;
    }

    (*result) = ADC_REGISTERS->result_oversample & TR_HAL_ADC_R0_RESULT_MASK;

    return TR_HAL_SUCCESS;
}


/// ****************************************************************************
/// INTERRUPT HANDLER
/// ****************************************************************************
void Sadc_Handler(void)
{
    // bitmask to send to event_handler_fx
    uint32_t event_bitmask = 0;

    // figure out what interrupts have occurred in the INT STATUS register
    uint32_t int_status = ADC_REGISTERS->interrupt_status;

    // clear interrupts
    ADC_REGISTERS->interrupt_clear = TR_HAL_ADC_INTERRUPT_ALL;

    // ****************************************
    // interrupt: DMA
    // ****************************************
    if (int_status & TR_HAL_ADC_INTERRUPT_DMA)
    {
        event_bitmask |= TR_HAL_ADC_EVENT_DMA;
    }

    // ****************************************
    // interrupt: done
    // ****************************************
    if (int_status & TR_HAL_ADC_INTERRUPT_DONE)
    {
        event_bitmask |= TR_HAL_ADC_EVENT_DONE;
    }

    // ****************************************
    // interrupt: valid
    // ****************************************
    if (int_status & TR_HAL_ADC_INTERRUPT_VALID)
    {
        event_bitmask |= TR_HAL_ADC_EVENT_VALID;
    }

    // ****************************************
    // interrupt: mode done
    // ****************************************
    if (int_status & TR_HAL_ADC_INTERRUPT_MODE_DONE)
    {
        event_bitmask |= TR_HAL_ADC_EVENT_MODE_DONE;
    }

    // get the result
    uint32_t raw_result = ADC_REGISTERS->result_oversample & TR_HAL_ADC_R0_RESULT_MASK;
    uint32_t converted_result = convert_ADC_reading_to_voltage(raw_result);

    // ****************************************
    // call the user event function, passing the event bitmask and result
    // ****************************************
    if (g_adc_event_handler != NULL)
    {
        g_adc_event_handler(raw_result,
                            converted_result,
                            event_bitmask);
    }

}



